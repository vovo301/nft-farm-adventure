#include "PluginProcessor.h"
#include "PluginEditor.h"

ShapeXpertAudioProcessor::ShapeXpertAudioProcessor()
    : MultibandProcessorBase (createParameterLayout(), sx::factoryPresets())
{
    for (int b = 0; b < numBands; ++b)
    {
        auto& p = bandParams[(size_t) b];
        p.attack  = raw (xpert::bandId (sx::id::attack, b));
        p.length  = raw (xpert::bandId (sx::id::length, b));
        p.release = raw (xpert::bandId (sx::id::release, b));
        p.sens    = raw (xpert::bandId (sx::id::sens, b));
        p.gain    = raw (xpert::bandId (sx::id::gain, b));
        p.solo    = raw (xpert::bandId ("solo", b));
        p.mute    = raw (xpert::bandId ("mute", b));
        p.bypass  = raw (xpert::bandId ("bypass", b));
    }
    for (int i = 0; i < 3; ++i)
        crossoverParams[(size_t) i] = raw ("xover" + juce::String (i + 1));
    liveParam   = raw (sx::id::live);
    mixParam    = raw (sx::id::mix);
    outputParam = raw (sx::id::output);
}

juce::AudioProcessorValueTreeState::ParameterLayout ShapeXpertAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    const float defaults[] { 150.0f, 1500.0f, 6000.0f };
    for (int i = 0; i < 3; ++i)
        layout.add (xpert::crossoverParam (i, defaults[i]));

    for (int b = 0; b < numBands; ++b)
    {
        const auto n = " " + String (b + 1);
        auto group = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1), "Band" + n, "|");
        group->addChild (xpert::floatParam (xpert::bandId (sx::id::attack, b), "Attack" + n,
                                            NormalisableRange<float> (-20.0f, 20.0f, 0.1f), 0.0f, xpert::dbText));
        group->addChild (xpert::floatParam (xpert::bandId (sx::id::length, b), "Length" + n,
                                            NormalisableRange<float> (5.0f, 200.0f, 1.0f, 0.5f), 60.0f, xpert::msText));
        group->addChild (xpert::floatParam (xpert::bandId (sx::id::release, b), "Release" + n,
                                            NormalisableRange<float> (-20.0f, 20.0f, 0.1f), 0.0f, xpert::dbText));
        group->addChild (xpert::floatParam (xpert::bandId (sx::id::sens, b), "Sensitivity" + n,
                                            NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -36.0f, xpert::dbText));
        group->addChild (xpert::floatParam (xpert::bandId (sx::id::gain, b), "Output" + n,
                                            NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, xpert::dbText));
        group->addChild (xpert::boolParam (xpert::bandId ("solo", b), "Solo" + n));
        group->addChild (xpert::boolParam (xpert::bandId ("mute", b), "Mute" + n));
        group->addChild (xpert::boolParam (xpert::bandId ("bypass", b), "Bypass" + n));
        layout.add (std::move (group));
    }

    layout.add (xpert::boolParam (sx::id::live, "Live (no lookahead)"));
    layout.add (xpert::floatParam (sx::id::mix, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, xpert::pctText));
    layout.add (xpert::floatParam (sx::id::output, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, xpert::dbText));
    return layout;
}

void ShapeXpertAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    prepareBase (sampleRate, samplesPerBlock);
    crossover.prepare (sampleRate, samplesPerBlock, 2);
    for (auto& s : shapers)
        s.prepare (sampleRate);

    maxLookahead = juce::jmax (1, juce::roundToInt (sx::lookaheadMs * 0.001 * sampleRate));
    delaySize = maxLookahead + 1;
    for (auto& band : delayLines)
        for (auto& line : band)
            line.assign ((size_t) delaySize, 0.0f);
    delayWrite = 0;

    mixSmooth.reset (sampleRate, 0.03);
    outputSmooth.reset (sampleRate, 0.03);
    mixSmooth.setCurrentAndTargetValue (mixParam->load() * 0.01f);
    outputSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
    for (int b = 0; b < numBands; ++b)
    {
        bandGainSmooth[(size_t) b].reset (sampleRate, 0.03);
        bandGainSmooth[(size_t) b].setCurrentAndTargetValue (juce::Decibels::decibelsToGain (bandParams[(size_t) b].gain->load()));
    }

    latencyKnown = false;
    updateLatency (liveParam->load() > 0.5f);
}

void ShapeXpertAudioProcessor::updateLatency (bool live)
{
    if (latencyKnown && live == lastLive)
        return;
    lastLive = live;
    latencyKnown = true;
    lookahead = live ? 0 : maxLookahead;
    for (auto& band : delayLines)
        for (auto& line : band)
            std::fill (line.begin(), line.end(), 0.0f);
    setLatencySamples (lookahead);
}

void ShapeXpertAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numChannels = juce::jmin (2, getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();
    for (int ch = numChannels; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (numChannels == 0 || numSamples == 0)
        return;

    measureInput (buffer, numChannels);

    const bool live = liveParam->load() > 0.5f;
    updateLatency (live);

    crossover.setFrequencies ({ crossoverParams[0]->load(), crossoverParams[1]->load(), crossoverParams[2]->load() });

    bool anySolo = false;
    for (auto& p : bandParams)
        anySolo = anySolo || p.solo->load() > 0.5f;

    std::array<bool, numBands> audible {}, bypassed {};
    for (int b = 0; b < numBands; ++b)
    {
        const auto& p = bandParams[(size_t) b];
        shapers[(size_t) b].setParameters (p.attack->load(), p.length->load(), p.release->load(), p.sens->load(), live);
        audible[(size_t) b] = p.mute->load() < 0.5f && (! anySolo || p.solo->load() > 0.5f);
        bypassed[(size_t) b] = p.bypass->load() > 0.5f;
        bandGainSmooth[(size_t) b].setTargetValue (juce::Decibels::decibelsToGain (p.gain->load()));
    }
    mixSmooth.setTargetValue (mixParam->load() * 0.01f);
    outputSmooth.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

    std::array<float, numBands> peaks {};
    auto* left = buffer.getWritePointer (0);
    auto* right = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        float bandsL[numBands], bandsR[numBands];
        crossover.split (0, left[i], bandsL);
        if (right != nullptr) crossover.split (1, right[i], bandsR);

        const int readPos = (delayWrite + 1) % delaySize;
        float wetL = 0.0f, wetR = 0.0f, dryL = 0.0f, dryR = 0.0f;

        for (int b = 0; b < numBands; ++b)
        {
            const float det = right != nullptr ? juce::jmax (std::abs (bandsL[b]), std::abs (bandsR[b])) : std::abs (bandsL[b]);
            peaks[(size_t) b] = juce::jmax (peaks[(size_t) b], det);
            const float shape = shapers[(size_t) b].process (det);
            const float outGain = bandGainSmooth[(size_t) b].getNextValue();

            // Delay the audible band by the lookahead (detection above runs ahead of it).
            float l = bandsL[b], r = right != nullptr ? bandsR[b] : 0.0f;
            if (lookahead > 0)
            {
                auto& lines = delayLines[(size_t) b];
                lines[0][(size_t) delayWrite] = l;
                l = lines[0][(size_t) readPos];
                if (right != nullptr)
                {
                    lines[1][(size_t) delayWrite] = r;
                    r = lines[1][(size_t) readPos];
                }
            }

            if (! audible[(size_t) b])
                continue;
            const float g = bypassed[(size_t) b] ? 1.0f : shape * outGain;
            dryL += l;  dryR += r;
            wetL += l * g;  wetR += r * g;
        }
        if (lookahead > 0)
            delayWrite = (delayWrite + 1) % delaySize;

        const float mix = mixSmooth.getNextValue();
        const float out = outputSmooth.getNextValue();
        left[i] = (dryL + (wetL - dryL) * mix) * out;
        if (right != nullptr)
            right[i] = (dryR + (wetR - dryR) * mix) * out;
    }

    for (int b = 0; b < numBands; ++b)
    {
        storeMax (bandPeak[(size_t) b], peaks[(size_t) b]);
        bandGainDb[(size_t) b].store (juce::Decibels::gainToDecibels (shapers[(size_t) b].getGain(), -60.0f));
        bandTriggers[(size_t) b].store (shapers[(size_t) b].getTriggerCount());
    }

    measureOutput (buffer, numChannels);
}

juce::AudioProcessorEditor* ShapeXpertAudioProcessor::createEditor()
{
    return new ShapeXpertAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ShapeXpertAudioProcessor();
}
