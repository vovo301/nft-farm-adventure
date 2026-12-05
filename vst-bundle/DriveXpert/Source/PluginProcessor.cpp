#include "PluginProcessor.h"
#include "PluginEditor.h"

DriveXpertAudioProcessor::DriveXpertAudioProcessor()
    : MultibandProcessorBase (createParameterLayout(), dx::factoryPresets())
{
    for (int b = 0; b < numBands; ++b)
    {
        auto& p = bandParams[(size_t) b];
        p.type   = raw (xpert::bandId (dx::id::type, b));
        p.drive  = raw (xpert::bandId (dx::id::drive, b));
        p.gate   = raw (xpert::bandId (dx::id::gate, b));
        p.width  = raw (xpert::bandId (dx::id::width, b));
        p.pan    = raw (xpert::bandId (dx::id::pan, b));
        p.mix    = raw (xpert::bandId (dx::id::bmix, b));
        p.gain   = raw (xpert::bandId (dx::id::gain, b));
        p.solo   = raw (xpert::bandId ("solo", b));
        p.mute   = raw (xpert::bandId ("mute", b));
        p.bypass = raw (xpert::bandId ("bypass", b));
    }
    for (int i = 0; i < 3; ++i)
        crossoverParams[(size_t) i] = raw ("xover" + juce::String (i + 1));
    osParam       = raw (dx::id::oversampling);
    autoGainParam = raw (dx::id::autoGain);
    mixParam      = raw (dx::id::mix);
    outputParam   = raw (dx::id::output);
}

juce::AudioProcessorValueTreeState::ParameterLayout DriveXpertAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    const float defaults[] { 120.0f, 1000.0f, 6000.0f };
    for (int i = 0; i < 3; ++i)
        layout.add (xpert::crossoverParam (i, defaults[i]));

    const auto gateText = [] (float v, int) { return v <= dx::gateOffDb + 0.05f ? String ("OFF") : String (roundToInt (v)) + " dB"; };
    const auto gateFrom = [] (const String& t) { return t.containsIgnoreCase ("off") ? dx::gateOffDb : xpert::numberFromText (t); };
    const auto panText  = [] (float v, int) { const int k = roundToInt (v); return k == 0 ? String ("C") : (k < 0 ? "L" : "R") + String (std::abs (k)); };
    const auto panFrom  = [] (const String& t) { const float v = std::abs (xpert::numberFromText (t)); return t.containsIgnoreCase ("l") ? -v : v; };

    for (int b = 0; b < numBands; ++b)
    {
        const auto n = " " + String (b + 1);
        auto group = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1), "Band" + n, "|");
        group->addChild (std::make_unique<AudioParameterChoice> (ParameterID { xpert::bandId (dx::id::type, b), 1 }, "Type" + n, dx::typeNames(), 0));
        group->addChild (xpert::floatParam (xpert::bandId (dx::id::drive, b), "Drive" + n, NormalisableRange<float> (0.0f, dx::maxDriveDb, 0.1f), 0.0f, xpert::dbText));
        group->addChild (xpert::floatParam (xpert::bandId (dx::id::gate, b), "Gate" + n, NormalisableRange<float> (dx::gateOffDb, 0.0f, 0.5f), dx::gateOffDb, gateText, gateFrom));
        group->addChild (xpert::floatParam (xpert::bandId (dx::id::width, b), "Width" + n, NormalisableRange<float> (0.0f, 200.0f, 1.0f), 100.0f, xpert::pctText));
        group->addChild (xpert::floatParam (xpert::bandId (dx::id::pan, b), "Pan" + n, NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, panText, panFrom));
        group->addChild (xpert::floatParam (xpert::bandId (dx::id::bmix, b), "Mix" + n, NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, xpert::pctText));
        group->addChild (xpert::floatParam (xpert::bandId (dx::id::gain, b), "Output" + n, NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, xpert::dbText));
        group->addChild (xpert::boolParam (xpert::bandId ("solo", b), "Solo" + n));
        group->addChild (xpert::boolParam (xpert::bandId ("mute", b), "Mute" + n));
        group->addChild (xpert::boolParam (xpert::bandId ("bypass", b), "Bypass" + n));
        layout.add (std::move (group));
    }

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { dx::id::oversampling, 1 }, "Oversampling", StringArray { "OFF", "2X", "4X" }, 1));
    layout.add (xpert::boolParam (dx::id::autoGain, "Auto Gain", true));
    layout.add (xpert::floatParam (dx::id::mix, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, xpert::pctText));
    layout.add (xpert::floatParam (dx::id::output, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, xpert::dbText));
    return layout;
}

void DriveXpertAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseRate = sampleRate;
    maxBlock = juce::jmax (16, samplesPerBlock);
    prepareBase (sampleRate, maxBlock);
    crossover.prepare (sampleRate, maxBlock, 2);
    for (auto& b : bandBuffers)
        b.setSize (2, maxBlock);

    for (int o = 0; o < 2; ++o)
        for (auto& os : oversamplers[(size_t) o])
        {
            if (os == nullptr)
                os = std::make_unique<juce::dsp::Oversampling<float>> (2, (size_t) (o + 1),
                        juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
            os->initProcessing ((size_t) maxBlock);
        }

    for (int b = 0; b < numBands; ++b)
    {
        const auto& p = bandParams[(size_t) b];
        lastWidth[(size_t) b] = p.width->load() * 0.01f;
        lastPan[(size_t) b] = p.pan->load() * 0.01f;
        lastGain[(size_t) b] = juce::Decibels::decibelsToGain (p.gain->load());
    }
    lastOutput = juce::Decibels::decibelsToGain (outputParam->load());

    osIndex = -1;
    setOversampling ((int) osParam->load());
}

void DriveXpertAudioProcessor::setOversampling (int index)
{
    if (index == osIndex) return;
    osIndex = juce::jlimit (0, 2, index);
    const int factor = 1 << osIndex;
    for (int b = 0; b < numBands; ++b)
    {
        auto& st = states[(size_t) b];
        st.prepare (baseRate * factor);
        st.lastDrive = juce::Decibels::decibelsToGain (bandParams[(size_t) b].drive->load());
        st.lastMix = bandParams[(size_t) b].mix->load() * 0.01f * mixParam->load() * 0.01f;
        if (osIndex > 0)
            oversamplers[(size_t) osIndex - 1][(size_t) b]->reset();
    }
    setLatencySamples (osIndex > 0 ? juce::roundToInt (oversamplers[(size_t) osIndex - 1][0]->getLatencyInSamples()) : 0);
}

void DriveXpertAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numChannels = juce::jmin (2, getTotalNumInputChannels());
    const int numSamples = buffer.getNumSamples();
    for (int ch = numChannels; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (numChannels == 0 || numSamples == 0)
        return;

    measureInput (buffer, numChannels);
    setOversampling ((int) osParam->load());
    crossover.setFrequencies ({ crossoverParams[0]->load(), crossoverParams[1]->load(), crossoverParams[2]->load() });

    for (int start = 0; start < numSamples; start += maxBlock)
        processChunk (buffer, start, juce::jmin (maxBlock, numSamples - start), numChannels);

    measureOutput (buffer, numChannels);
}

void DriveXpertAudioProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int n, int numChannels)
{
    // Split.
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto* in = buffer.getReadPointer (ch, start);
        float* dest[numBands];
        for (int b = 0; b < numBands; ++b) dest[b] = bandBuffers[(size_t) b].getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            float bands[numBands];
            crossover.split (ch, in[i], bands);
            for (int b = 0; b < numBands; ++b) dest[b][i] = bands[b];
        }
    }

    bool anySolo = false;
    for (auto& p : bandParams) anySolo = anySolo || p.solo->load() > 0.5f;
    const float globalMix = mixParam->load() * 0.01f;
    const bool autoGain = autoGainParam->load() > 0.5f;

    for (int ch = 0; ch < numChannels; ++ch)
        buffer.clear (ch, start, n);

    for (int b = 0; b < numBands; ++b)
    {
        const auto& p = bandParams[(size_t) b];
        auto block = juce::dsp::AudioBlock<float> (bandBuffers[(size_t) b]).getSubBlock (0, (size_t) n).getSubsetChannelBlock (0, (size_t) numChannels);

        float inPeak = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            inPeak = juce::jmax (inPeak, bandBuffers[(size_t) b].getMagnitude (ch, 0, n));
        storeMax (bandInPeak[(size_t) b], inPeak);

        const bool bypass = p.bypass->load() > 0.5f;
        if (osIndex > 0)
        {
            auto& os = *oversamplers[(size_t) osIndex - 1][(size_t) b];
            auto up = os.processSamplesUp (block);
            if (! bypass) saturate (b, up, 1 << osIndex, globalMix, autoGain);
            os.processSamplesDown (block);
        }
        else if (! bypass)
            saturate (b, block, 1, globalMix, autoGain);

        // Width, pan and level at the base rate (linear, no aliasing), ramped per chunk.
        const float w1 = bypass ? 1.0f : p.width->load() * 0.01f, pan1 = bypass ? 0.0f : p.pan->load() * 0.01f;
        const float g1 = bypass ? 1.0f : juce::Decibels::decibelsToGain (p.gain->load());
        float w = lastWidth[(size_t) b], pan = lastPan[(size_t) b], g = lastGain[(size_t) b];
        const float dw = (w1 - w) / (float) n, dp = (pan1 - pan) / (float) n, dg = (g1 - g) / (float) n;
        auto* l = bandBuffers[(size_t) b].getWritePointer (0);
        auto* r = numChannels > 1 ? bandBuffers[(size_t) b].getWritePointer (1) : nullptr;
        float outPeak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            w += dw; pan += dp; g += dg;
            if (r != nullptr)
            {
                const float m = 0.5f * (l[i] + r[i]), s = 0.5f * (l[i] - r[i]) * w;
                l[i] = (m + s) * g * (pan > 0.0f ? 1.0f - pan : 1.0f);
                r[i] = (m - s) * g * (pan < 0.0f ? 1.0f + pan : 1.0f);
                outPeak = juce::jmax (outPeak, std::abs (l[i]), std::abs (r[i]));
            }
            else
            {
                l[i] *= g;
                outPeak = juce::jmax (outPeak, std::abs (l[i]));
            }
        }
        lastWidth[(size_t) b] = w1; lastPan[(size_t) b] = pan1; lastGain[(size_t) b] = g1;
        storeMax (bandOutPeak[(size_t) b], outPeak);

        const bool audible = p.mute->load() < 0.5f && (! anySolo || p.solo->load() > 0.5f);
        if (audible)
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.addFrom (ch, start, bandBuffers[(size_t) b], ch, 0, n);
    }

    const float out1 = juce::Decibels::decibelsToGain (outputParam->load());
    for (int ch = 0; ch < numChannels; ++ch)
        buffer.applyGainRamp (ch, start, n, lastOutput, out1);
    lastOutput = out1;
}

void DriveXpertAudioProcessor::saturate (int band, juce::dsp::AudioBlock<float>& block, int osFactor, float globalMix, bool autoGain)
{
    const auto& p = bandParams[(size_t) band];
    auto& st = states[(size_t) band];
    const int type = (int) p.type->load();
    const float driveDb = p.drive->load();
    const float dn = driveDb / dx::maxDriveDb;
    const float gateDb = p.gate->load();
    const bool gateOn = gateDb > dx::gateOffDb + 0.05f;
    const float threshold = juce::Decibels::decibelsToGain (gateDb);

    const int numCh = (int) block.getNumChannels(), n = (int) block.getNumSamples();
    float* ch[2] { block.getChannelPointer (0), numCh > 1 ? block.getChannelPointer (1) : nullptr };

    const float driveTarget = juce::Decibels::decibelsToGain (driveDb);
    const float mixTarget = p.mix->load() * 0.01f * globalMix;
    float drive = st.lastDrive, mix = st.lastMix;
    const float dDrive = (driveTarget - drive) / (float) n, dMix = (mixTarget - mix) / (float) n;

    const float fc = (float) juce::jmin (20000.0 - 11000.0 * dn, st.fs * 0.45);
    const float tapeA = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * fc / (float) st.fs);
    const float bits = dx::decBits (dn);
    const int holdLen = (1 + juce::roundToInt (dn * dn * 24.0f)) * osFactor;

    for (int i = 0; i < n; ++i)
    {
        drive += dDrive; mix += dMix;

        if (gateOn)
        {
            float det = std::abs (ch[0][i]);
            if (ch[1] != nullptr) det = juce::jmax (det, std::abs (ch[1][i]));
            st.gateEnv = det > st.gateEnv ? st.gateAtt * st.gateEnv + (1.0f - st.gateAtt) * det
                                          : st.gateRel * st.gateEnv + (1.0f - st.gateRel) * det;
            if (st.gateOpen && st.gateEnv < threshold * 0.5f) st.gateOpen = false;
            else if (! st.gateOpen && st.gateEnv > threshold) st.gateOpen = true;
            const float target = st.gateOpen ? 1.0f : 0.0f;
            const float c = target > st.gateGain ? st.gateOpenC : st.gateCloseC;
            st.gateGain = c * st.gateGain + (1.0f - c) * target;
        }
        else
            st.gateGain = 1.0f;

        bool latch = false;
        if (type == dx::dec && --st.holdCount <= 0) { st.holdCount = holdLen; latch = true; }

        float sumIn = 0.0f, sumOut = 0.0f;
        for (int c = 0; c < numCh; ++c)
        {
            const float x = ch[c][i] * st.gateGain;
            float y;
            if (type == dx::dec)
            {
                if (latch) st.hold[c] = dx::quantise (x, bits);
                y = st.hold[c];
            }
            else
            {
                y = dx::shape (type, x * drive);
                if (type == dx::tape)
                {
                    st.tapeZ[c] += tapeA * (y - st.tapeZ[c]);
                    y += (st.tapeZ[c] - y) * 0.7f * dn;
                }
                else if (type == dx::tube || type == dx::amp)
                {
                    const float yy = y - st.dcX[c] + st.dcR * st.dcY[c];
                    st.dcX[c] = y; st.dcY[c] = yy; y = yy;
                }
            }
            sumIn += x * x; sumOut += y * y;
            ch[c][i] = x + (y * st.agc - x) * mix;
        }

        if (autoGain)
        {
            st.rmsIn = st.rmsC * st.rmsIn + (1.0f - st.rmsC) * sumIn;
            st.rmsOut = st.rmsC * st.rmsOut + (1.0f - st.rmsC) * sumOut;
            const float target = st.rmsIn > 1.0e-9f ? juce::jlimit (0.0316f, 2.0f, std::sqrt (st.rmsIn / (st.rmsOut + 1.0e-12f))) : st.agc;
            st.agc = st.agcC * st.agc + (1.0f - st.agcC) * target;
        }
        else
            st.agc = 1.0f;
    }
    st.lastDrive = driveTarget;
    st.lastMix = mixTarget;
}

juce::AudioProcessorEditor* DriveXpertAudioProcessor::createEditor()
{
    return new DriveXpertAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DriveXpertAudioProcessor();
}
