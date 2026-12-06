#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double lookaheadSeconds   = 0.080;   // reported latency: analysis (64 ms) + crossfade finish before the kick
    constexpr double analysisSeconds    = 0.064;   // kick/bass analysis window: >= 2 cycles of a 30 Hz note before deciding
    constexpr double maxAlignSeconds    = 0.035;   // alignment range: one full cycle down to ~30 Hz
    constexpr double tapFadeSeconds     = 0.012;   // crossfade between delay taps, completed before the kick plays
    constexpr double adaptiveDeadbandMs = 0.15;    // ignore differences smaller than this
    constexpr double adaptiveAgreeMs    = 0.30;    // same note: two kicks must agree within this to move
    constexpr int maxStereoDelay        = 512;

    juce::String percentText (float v, int)  { return juce::String (v * 100.0f, 1) + " %"; }
    juce::String msText (float v, int)       { return juce::String (v, 2) + " ms"; }
    juce::String dbText (float v, int)       { return juce::String (v, 1) + " dB"; }

    float dbToGain (float db) noexcept       { return std::pow (10.0f, db / 20.0f); }
    float gainToDb (float g) noexcept        { return 20.0f * std::log10 (juce::jmax (1.0e-6f, g)); }
}

//==============================================================================
PhaseXpertAudioProcessor::PhaseXpertAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    divisionParam    = parameters.getRawParameterValue (px::id::division);
    linearParam      = parameters.getRawParameterValue (px::id::linear);
    mixParam         = parameters.getRawParameterValue (px::id::mix);
    delayParam       = parameters.getRawParameterValue (px::id::delay);
    invertParam      = parameters.getRawParameterValue (px::id::invert);
    adaptiveParam    = parameters.getRawParameterValue (px::id::adaptive);
    thresholdParam   = parameters.getRawParameterValue (px::id::threshold);
    stereoAlignParam = parameters.getRawParameterValue (px::id::stereoAlign);
    smoothParam      = parameters.getRawParameterValue (px::id::smooth);
    balanceParam     = parameters.getRawParameterValue (px::id::balance);
    symmetryParam    = parameters.getRawParameterValue (px::id::symmetry);
    cycleLockParam   = parameters.getRawParameterValue (px::id::cycleLock);
    autoPolarityParam = parameters.getRawParameterValue (px::id::autoPolarity);
    cycleLockAmountParam = parameters.getRawParameterValue (px::id::cycleLockAmount);

    shape = px::makePreset (0);
    audioShape = shape;
    rebuildShapeLut();
}

juce::AudioProcessorValueTreeState::ParameterLayout PhaseXpertAudioProcessor::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { px::id::division, 1 }, "Cycle Length",
                                                        px::divisionNames(), 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { px::id::grid, 1 }, "Envelope Grid",
                                                        px::gridNames(), 2));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { px::id::snap, 1 }, "Snap To Grid", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { px::id::linear, 1 }, "Straight Segments", false));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { px::id::mix, 1 }, "Sidechain Mix",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction (percentText)
                                       .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue() / 100.0f; })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { px::id::delay, 1 }, "Alignment Delay",
        NormalisableRange<float> (0.0f, 35.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (msText)));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { px::id::invert, 1 }, "Phase Invert", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { px::id::adaptive, 1 }, "Adaptive Alignment", false));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { px::id::threshold, 1 }, "Kick Detect",
        NormalisableRange<float> (-60.0f, -6.0f, 0.1f), -40.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { px::id::stereoAlign, 1 }, "Stereo L/R Align", false));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { px::id::balance, 1 }, "Balance L/R", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { px::id::symmetry, 1 }, "Waveform Symmetry", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { px::id::cycleLock, 1 }, "Cycle Lock", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { px::id::autoPolarity, 1 }, "Auto Polarity", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { px::id::cycleLockAmount, 1 }, "Cycle Lock Amount",
                                                       NormalisableRange<float> (0.0f, 1.0f), 1.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (percentText)));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { px::id::smooth, 1 }, "Duck Smoothing",
        NormalisableRange<float> (0.1f, 10.0f, 0.01f, 0.5f), 1.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (msText)));
    return layout;
}

//==============================================================================
void PhaseXpertAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    latencySamples = (int) std::ceil (sampleRate * lookaheadSeconds);
    setLatencySamples (latencySamples);

    const auto maxAlign = (int) std::ceil (sampleRate * maxAlignSeconds);
    const auto needed = latencySamples + maxAlign + maxStereoDelay + 8;
    const auto ringSize = juce::nextPowerOfTwo (needed);
    ringMask = ringSize - 1;
    delayBuffer.setSize (2, ringSize, false, true, true);
    delayBuffer.clear();
    kickVisualRing.assign ((size_t) ringSize, 0.0f);
    writePosition = 0;

    aligner.prepare (sampleRate, maxAlign, (int) (sampleRate * analysisSeconds));
    symmetry.prepare (sampleRate, ringSize);
    cycleLock.prepare (sampleRate, ringSize);


    const auto manual = delayParam->load() * 0.001f * (float) sampleRate;
    tapCurrent = tapNext = adaptiveTarget = manual;
    signCurrent = signNext = adaptiveSign = proposedSign = 1.0f;
    tapFading = false;
    tapFadePos = 1.0f;
    tapFadeIncrement = (float) (1.0 / (sampleRate * tapFadeSeconds));
    dcCoefficient = (float) std::exp (-juce::MathConstants<double>::twoPi * 2.0 / sampleRate);
    dcX1 = {}; dcY1 = {};
    duckGainSmoothed = 1.0f;
    adaptiveWasOn = adaptiveParam->load() > 0.5f;

    scopeBin = -1;
    for (auto& v : scopeKick) v.store (0.0f);
    for (auto& v : scopeBass) v.store (0.0f);
    for (auto& v : scopeDucked) v.store (0.0f);

    stereoGainSmoothed = { 1.0f, 1.0f };
    stereoOffsetSmoothed = { 0.0f, 0.0f };
    stereoDelaySmoothed = { (float) stereoDelayTarget[0].load(), (float) stereoDelayTarget[1].load() };
    stereoInvertRightSmoothed = stereoInvertRightTarget.load() ? 1.0f : 0.0f;
    stereoRmsLeftSquared = stereoRmsRightSquared = 0.0f;
    balanceMeanSquare = { 0.0f, 0.0f };
    balanceOutMeanSquare = { 0.0f, 0.0f };
    balanceGainTarget = { 1.0f, 1.0f };
    balanceGain = { 1.0f, 1.0f };
}

bool PhaseXpertAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (in != out)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void PhaseXpertAudioProcessor::rebuildShapeLut() noexcept
{
    lutMinimum = 1.0f;
    for (int i = 0; i <= lutSize; ++i)
    {
        shapeLut[(size_t) i] = px::evaluateShape (audioShape, (float) i / (float) lutSize, audioShapeLinear);
        lutMinimum = juce::jmin (lutMinimum, shapeLut[(size_t) i]);
    }
}

//==============================================================================
void PhaseXpertAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto mainIn = getBusBuffer (buffer, true, 0);
    auto sidechain = getBusBuffer (buffer, true, 1);
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, mainIn.getNumChannels());
    const int numSideChannels = sidechain.getNumChannels();
    sidechainChannels.store (numSideChannels);
    if (numChannels == 0 || numSamples == 0)
        return;

    // ---------------------------------------------------------- transport ----
    double bpm = lastBpm, hostPpq = 0.0;
    bool hasPpq = false, playing = false;
    if (auto* hostPlayHead = getPlayHead())
        if (auto position = hostPlayHead->getPosition())
        {
            if (auto b = position->getBpm()) bpm = *b;
            if (auto p = position->getPpqPosition()) { hostPpq = *p; hasPpq = true; }
            playing = position->getIsPlaying();
        }

    bpm = juce::jlimit (20.0, 400.0, bpm);
    lastBpm = bpm;
    currentBpm.store ((float) bpm);

    // Host transport drives the grid while playing; when stopped the envelope
    // keeps free-running at the host tempo so it can still be auditioned.
    const bool synced = playing && hasPpq;
    hostSynced.store (synced);
    const double samplesPerBeat = currentSampleRate * 60.0 / bpm;
    const double blockPpq = synced ? hostPpq : freeRunPpq;
    freeRunPpq = blockPpq + (double) numSamples / samplesPerBeat;

    // ------------------------------------------------------- parameters -----
    const auto cycleBeats = (double) px::divisionBeats ((int) divisionParam->load());
    const bool linear = linearParam->load() > 0.5f;
    const float mix = mixParam->load();
    const float lockAmount = cycleLockParam->load() > 0.5f ? cycleLockAmountParam->load() : 0.0f;
    const float lockMaxDelay = (float) (currentSampleRate * maxAlignSeconds);
    const float manualDelay = delayParam->load() * 0.001f * (float) currentSampleRate;
    const bool invert = invertParam->load() > 0.5f;
    const bool adaptive = adaptiveParam->load() > 0.5f;
    const float threshold = dbToGain (thresholdParam->load());
    const bool stereoAlign = stereoAlignParam->load() > 0.5f;
    const float polarity = invert ? -1.0f : 1.0f;
    const auto smoothMs = juce::jlimit (0.1f, 10.0f, smoothParam->load());
    duckSmoothCoefficient = 1.0f - std::exp (-1.0f / ((float) currentSampleRate * smoothMs * 0.001f));
    const float maxDelay = (float) (currentSampleRate * maxAlignSeconds);
    const bool autoPolarity = adaptive && autoPolarityParam->load() > 0.5f;
    if (! autoPolarity)
        adaptiveSign = proposedSign = 1.0f;

    if (adaptive && ! adaptiveWasOn)
    {
        adaptiveTarget = manualDelay;   // start from where the user was
        adaptiveLocked = false;
        hasProposal = false;
        havePending = false;
        lastBassPeriod = 0.0f;
    }
    adaptiveWasOn = adaptive;

    if (resetRequested.exchange (false))
    {
        adaptiveTarget = 0.0f;
        adaptiveSign = proposedSign = 1.0f;
        adaptiveLocked = false;
        hasProposal = false;
        havePending = false;
        lastBassPeriod = 0.0f;
        matchConfidence.store (0.0f);
    }

    if (learnRequested.exchange (false))
    {
        learnCollected = 0;
        learnProgress.store (0);
        learnState.store (1);
    }

    // ----------------------------------------------- shape (lock-free path) --
    const auto version = shapeVersion.load (std::memory_order_acquire);
    if (version != audioShapeVersion || linear != audioShapeLinear)
    {
        const juce::SpinLock::ScopedTryLockType lock (shapeLock);
        if (lock.isLocked())
        {
            audioShape = shape;
            audioShapeVersion = version;
            audioShapeLinear = linear;
            rebuildShapeLut();
        }
    }

    const bool stereoCorrection = numChannels >= 2;
    const bool symmetryOn = symmetryParam->load() > 0.5f;
    const bool balanceOn = balanceParam->load() > 0.5f && numChannels >= 2;

    // Balance targets from the running loudness of each side (400 ms window).
    // Power preserving: the louder side comes down and the quieter side comes up
    // by the same amount, so the total bass level stays where it was.
    if (balanceOn)
    {
        const float mean = 0.5f * (balanceMeanSquare[0] + balanceMeanSquare[1]);
        const bool audible = mean > 1.0e-6f;                       // gate at -60 dBFS: hold in silence
        if (audible)
            for (size_t ch = 0; ch < 2; ++ch)
            {
                const float ratio = mean / juce::jmax (1.0e-12f, balanceMeanSquare[ch]);
                balanceGainTarget[ch] = juce::jlimit (0.355f, 2.818f, std::sqrt (ratio));   // +-9 dB
            }
    }
    else
    {
        balanceGainTarget = { 1.0f, 1.0f };
    }
    const auto balanceMeasure = 1.0f - std::exp (-1.0f / (float) (currentSampleRate * 0.400));
    const auto balanceGlide   = 1.0f - std::exp (-1.0f / (float) (currentSampleRate * 0.150));
    const auto stereoSmooth = 1.0f - std::exp (-1.0f / (float) (currentSampleRate * 0.020));
    const auto rmsCoefficient = 1.0f - std::exp (-1.0f / (float) (currentSampleRate * 0.075));
    const auto latencyF = (float) latencySamples;

    float blockKickPeak = 0.0f, blockOutPeak = 0.0f;

    for (int s = 0; s < numSamples; ++s)
    {
        // ---- inputs
        float kick = 0.0f;
        for (int ch = 0; ch < numSideChannels; ++ch)
            kick += sidechain.getReadPointer (ch)[s];
        if (numSideChannels > 0)
            kick /= (float) numSideChannels;

        const auto dcBlock = [this] (size_t i, float x) noexcept
        {
            const float y = x - dcX1[i] + dcCoefficient * dcY1[i];
            dcX1[i] = x;
            dcY1[i] = y;
            return y;
        };
        kick = dcBlock (2, kick);
        blockKickPeak = juce::jmax (blockKickPeak, std::abs (kick));

        float inputs[2] {};
        for (int ch = 0; ch < numChannels; ++ch)
            inputs[ch] = dcBlock ((size_t) ch, mainIn.getReadPointer (ch)[s]);
        // Waveform symmetry: analyse the half-cycles now; the gains are applied
        // where the delay line is read (the lookahead lets it see the next half-cycle).
        symmetry.push (numChannels > 1 ? 0.5f * (inputs[0] + inputs[1]) : inputs[0], symmetryOn);
        const float inL = inputs[0];
        const float inR = numChannels > 1 ? inputs[1] : inL;
        const float bassMono = 0.5f * (inL + inR);

        // ---- adaptive analysis (runs on raw input, result applies to output)
        const float activeTarget = adaptive ? adaptiveTarget : manualDelay;

        // How audible this bass sample will be once ducked: it reaches the output
        // L + d samples later, where the envelope uses ppq(now + d).
        // The duck is heard in step with the kick (both reach the output L samples later),
        // so in the kick's own time axis - the one the aligner compares on - its weight
        // does not depend on the bass delay. (Shifting it by the delay in use put the
        // handover in the wrong place by up to 35 ms.)
        weightContext = { this, blockPpq + (double) s / samplesPerBeat, samplesPerBeat, cycleBeats, mix, 0.0f };
        aligner.setFutureWeight (mix > 0.0f ? &PhaseXpertAudioProcessor::futureWeightCallback : nullptr, &weightContext);
        const float audibleWeight = audibleWeightAt (0.0);
        cycleLock.process (kick, bassMono, audibleWeight, activeTarget, lockAmount, lockMaxDelay);

        px::AdaptiveAligner::Result result;
        aligner.setPolarityChoice (autoPolarity, adaptiveSign);
        cycleLock.outputSign = adaptiveSign;
        if (aligner.process (kick, bassMono, threshold, polarity, activeTarget, result, audibleWeight) && result.valid)
        {
            matchConfidence.store (result.confidence);
            const auto best = juce::jlimit (0.0f, maxDelay, result.delaySamples);
            if (adaptive)
            {
                // Pure time alignment, decided note by note:
                //  - new bass note (the bass under this kick differs from the last kick's)
                //    or first kick: jump straight to the best alignment for this note,
                //    ready before this kick is heard;
                //  - same note: stay put; only move if two kicks in a row agree on a
                //    different alignment (no hunting, no growl).
                const float sr = (float) currentSampleRate;
                // Realign at once when the bass changed OR the delay in use is now clearly
                // off for this kick (below 80% of the best possible match).
                // The kick/bass phase relation drifts from kick to kick whenever the note's
                // period does not divide the beat, so "same note" is not "same delay":
                // follow every kick whose match at the current delay has clearly dropped.
                const bool newNote = result.bassChanged || result.currentRatio < 0.92f;

                const float nearest = juce::jlimit (0.0f, maxDelay, result.delaySamples);
                const float strongest = juce::jlimit (0.0f, maxDelay, result.bestDelaySamples);
                const float deadband = (float) adaptiveDeadbandMs * 0.001f * sr;
                const float agree = (float) adaptiveAgreeMs * 0.001f * sr;

                if (! adaptiveLocked || newNote)
                {
                    // Same note drifting against the kick: take the equivalent match closest
                    // to the delay in use, so the switch is a small move (an audible crossfade
                    // between two far-apart delays partly cancels the sub). New note: strongest.
                    const bool useNearest = adaptiveLocked && ! result.bassChanged;
                    proposedTarget = useNearest ? nearest : strongest;
                    proposedSign = autoPolarity && (useNearest ? result.flip : result.bestFlip) ? -1.0f : 1.0f;
                    hasProposal = true;
                    adaptiveLocked = true;
                    havePending = false;
                }
                else if (std::abs (nearest - adaptiveTarget) > deadband)
                {
                    if (havePending && std::abs (nearest - pendingEstimate) < agree)
                    {
                        proposedTarget = nearest;
                        proposedSign = autoPolarity && result.flip ? -1.0f : 1.0f;
                        hasProposal = true;
                        havePending = false;
                    }
                    else
                    {
                        pendingEstimate = nearest;
                        havePending = true;
                    }
                }
                else
                {
                    havePending = false;
                }
            }

            if (learnState.load() == 1)
            {
                learnValues[(size_t) learnCollected++] = best;
                learnProgress.store (learnCollected);
                if (learnCollected >= learnHits)
                {
                    std::sort (learnValues.begin(), learnValues.end());
                    const auto median = 0.5f * (learnValues[learnHits / 2 - 1] + learnValues[learnHits / 2]);
                    learnResultMs.store (median * 1000.0f / (float) currentSampleRate);
                    learnState.store (2);
                }
            }
        }

        // ---- apply a decided alignment only while the bass is muted by the ducking
        //      (inaudible switch). If the curve never mutes it, apply right away.
        if (hasProposal && adaptive)
        {
            const bool curveMutes = 1.0f - (1.0f - lutMinimum) * mix < 0.3f;
            if (! curveMutes || duckGainSmoothed < 0.3f)
            {
                adaptiveTarget = proposedTarget;
                adaptiveSign = proposedSign;
                hasProposal = false;
            }
        }

        // ---- delay tap crossfade (raised cosine)
        const float target = adaptive ? adaptiveTarget : manualDelay;
        const float targetSign = adaptive ? adaptiveSign : 1.0f;
        if (! tapFading && (std::abs (target - tapCurrent) > 0.05f || targetSign != signCurrent))
        {
            delayMoves.fetch_add (1, std::memory_order_relaxed);
            tapNext = target;
            signNext = targetSign;
            tapFading = true;
            tapFadePos = 0.0f;
        }
        const float nextWeight = tapFading ? 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * tapFadePos) : 0.0f;

        // ---- envelope evaluated at OUTPUT time: compensates the lookahead so
        //      ducking lands exactly on the host grid, and is never shifted by
        //      the alignment delay.
        const double outPpq = blockPpq + ((double) s - (double) latencySamples) / samplesPerBeat;
        double cyclePos = outPpq / cycleBeats;
        cyclePos -= std::floor (cyclePos);
        const auto phase = (float) cyclePos;
        const float lutPos = phase * (float) lutSize;
        const int lutIndex = juce::jlimit (0, lutSize - 1, (int) lutPos);
        const float shapeGain = shapeLut[(size_t) lutIndex]
                              + (lutPos - (float) lutIndex) * (shapeLut[(size_t) lutIndex + 1] - shapeLut[(size_t) lutIndex]);
        const float duckTarget = 1.0f - (1.0f - shapeGain) * mix;
        duckGainSmoothed += (duckTarget - duckGainSmoothed) * duckSmoothCoefficient;

        // ---- stereo L/R correction smoothing
        stereoRmsLeftSquared  += (inL * inL - stereoRmsLeftSquared) * rmsCoefficient;
        stereoRmsRightSquared += (inR * inR - stereoRmsRightSquared) * rmsCoefficient;
        for (size_t ch = 0; ch < 2; ++ch)
        {
            const float gainT   = stereoAlign ? stereoGainTarget[ch].load (std::memory_order_relaxed) : 1.0f;
            const float offsetT = stereoAlign ? stereoOffsetTarget[ch].load (std::memory_order_relaxed) : 0.0f;
            const float delayT  = stereoAlign ? (float) stereoDelayTarget[ch].load (std::memory_order_relaxed) : 0.0f;
            stereoGainSmoothed[ch]   += (gainT - stereoGainSmoothed[ch]) * stereoSmooth;
            stereoOffsetSmoothed[ch] += (offsetT - stereoOffsetSmoothed[ch]) * stereoSmooth;
            stereoDelaySmoothed[ch]  += (delayT - stereoDelaySmoothed[ch]) * stereoSmooth;
        }
        const float invertT = stereoAlign && stereoInvertRightTarget.load (std::memory_order_relaxed) ? 1.0f : 0.0f;
        stereoInvertRightSmoothed += (invertT - stereoInvertRightSmoothed) * stereoSmooth;

        const float lockOffset = cycleLock.offsetAtOutput (latencySamples);

        // ---- per channel: write, read aligned taps, duck at output
        float alignedSum = 0.0f, duckedSum = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = mainIn.getWritePointer (ch);
            auto* ring = delayBuffer.getWritePointer (ch);
            const auto sc = (size_t) ch;

            float v = inputs[ch];
            float stereoDelay = 0.0f;
            if (stereoCorrection)
            {
                v *= stereoGainSmoothed[sc];
                stereoDelay = stereoDelaySmoothed[sc];

                balanceMeanSquare[sc] += (v * v - balanceMeanSquare[sc]) * balanceMeasure;
                balanceGain[sc] += (balanceGainTarget[sc] - balanceGain[sc]) * balanceGlide;
                v *= balanceGain[sc];
                balanceOutMeanSquare[sc] += (v * v - balanceOutMeanSquare[sc]) * balanceMeasure;
            }
            ring[writePosition] = v;

            const float base = latencyF + stereoDelay + lockOffset;
            float y = signCurrent * px::readHermite (ring, ringMask, writePosition, base + tapCurrent)
                    * symmetry.gainBehind (base + tapCurrent);
            if (tapFading)
                y += nextWeight * (signNext * px::readHermite (ring, ringMask, writePosition, base + tapNext)
                                   * symmetry.gainBehind (base + tapNext) - y);

            if (stereoCorrection && ch == 1)
                y *= 1.0f - 2.0f * stereoInvertRightSmoothed;
            if (invert)
                y = -y;

            alignedSum += y;
            data[s] = y * duckGainSmoothed;
            duckedSum += data[s];
            blockOutPeak = juce::jmax (blockOutPeak, std::abs (data[s]));
        }

        if (tapFading)
        {
            tapFadePos += tapFadeIncrement;
            if (tapFadePos >= 1.0f)
            {
                tapCurrent = tapNext;
                signCurrent = signNext;
                tapFading = false;
            }
        }

        // ---- scope: kick delayed by the lookahead so both traces are in
        //      output time, binned by envelope phase (peak-hold per bin).
        kickVisualRing[(size_t) writePosition] = kick;
        const float kickOut = kickVisualRing[(size_t) ((writePosition - latencySamples) & ringMask)];
        const float bassOut = alignedSum / (float) numChannels;
        const float duckedOut = duckedSum / (float) numChannels;
        const int bin = juce::jlimit (0, scopeSize - 1, (int) (phase * (float) scopeSize));
        if (bin != scopeBin)
        {
            if (scopeBin >= 0)
            {
                scopeKick[(size_t) scopeBin].store (scopeKickPeak, std::memory_order_relaxed);
                scopeBass[(size_t) scopeBin].store (scopeBassPeak, std::memory_order_relaxed);
                scopeDucked[(size_t) scopeBin].store (scopeDuckedPeak, std::memory_order_relaxed);
            }
            scopeBin = bin;
            scopeKickPeak = kickOut;
            scopeBassPeak = bassOut;
            scopeDuckedPeak = duckedOut;
        }
        else
        {
            if (std::abs (kickOut) > std::abs (scopeKickPeak)) scopeKickPeak = kickOut;
            if (std::abs (bassOut) > std::abs (scopeBassPeak))
            {
                scopeBassPeak = bassOut;
                scopeDuckedPeak = duckedOut;   // same instant, so the ducking reads 1:1
            }
        }

        // ---- stereo history (lock-free, for L/R calibration on the GUI thread)
        const auto h = stereoHistoryWrite.load (std::memory_order_relaxed);
        stereoLeftHistory[(size_t) h].store (inL, std::memory_order_relaxed);
        stereoRightHistory[(size_t) h].store (inR, std::memory_order_relaxed);
        stereoHistoryWrite.store ((h + 1) % stereoHistorySize, std::memory_order_release);

        writePosition = (writePosition + 1) & ringMask;

        if (s == numSamples - 1)
            playPhase.store (phase);
    }

    stereoHistorySamples.store (juce::jmin (stereoHistorySize, stereoHistorySamples.load() + numSamples));
    if (numChannels >= 2)
        stereoHistoryIsStereo.store (true);

    kickHits.store (aligner.getHitCount());
    if (blockKickPeak > kickPeak.load (std::memory_order_relaxed)) kickPeak.store (blockKickPeak);
    if (blockOutPeak > outputPeak.load (std::memory_order_relaxed)) outputPeak.store (blockOutPeak);
    appliedDelayMs.store ((tapFading ? tapNext : tapCurrent) * 1000.0f / (float) currentSampleRate);

    stereoInputChannelsReadout.store (numChannels);
    symBefore.store (symmetry.getAsymmetryIn());
    symAfter.store (symmetryOn ? symmetry.getAsymmetryOut() : symmetry.getAsymmetryIn());
    symReduction.store (symmetryOn ? symmetry.getReductionDb() : 0.0f);
    for (size_t ch = 0; ch < 2; ++ch)
    {
        balanceOutDb[ch].store (10.0f * std::log10 (juce::jmax (1.0e-12f, balanceOutMeanSquare[ch])));
        balanceGainDb[ch].store (gainToDb (balanceGain[ch]));
    }
    stereoInputDbReadout[0].store (gainToDb (std::sqrt (juce::jmax (0.0f, stereoRmsLeftSquared))));
    stereoInputDbReadout[1].store (gainToDb (std::sqrt (juce::jmax (0.0f, stereoRmsRightSquared))));
    stereoTrimDbReadout[0].store (gainToDb (stereoGainSmoothed[0]));
    stereoTrimDbReadout[1].store (gainToDb (stereoGainSmoothed[1]));
    stereoOffsetReadout[0].store (stereoDelaySmoothed[0] * 1000.0f / (float) currentSampleRate);
    stereoOffsetReadout[1].store (stereoDelaySmoothed[1] * 1000.0f / (float) currentSampleRate);
}

//==============================================================================
void PhaseXpertAudioProcessor::copyScope (float* kick, float* bassIn, float* bassOut) const noexcept
{
    for (int i = 0; i < scopeSize; ++i)
    {
        kick[i]    = scopeKick[(size_t) i].load (std::memory_order_relaxed);
        bassIn[i]  = scopeBass[(size_t) i].load (std::memory_order_relaxed);
        bassOut[i] = scopeDucked[(size_t) i].load (std::memory_order_relaxed);
    }
}

bool PhaseXpertAudioProcessor::takeLearnResult (float& milliseconds) noexcept
{
    int expected = 2;
    if (! learnState.compare_exchange_strong (expected, 0))
        return false;
    milliseconds = learnResultMs.load();
    return true;
}

//==============================================================================
px::ShapeData PhaseXpertAudioProcessor::getShape() const
{
    const juce::SpinLock::ScopedLockType lock (shapeLock);
    return shape;
}

void PhaseXpertAudioProcessor::setShape (const px::ShapeData& newShape)
{
    const auto clean = px::sanitiseShape (newShape);
    {
        const juce::SpinLock::ScopedLockType lock (shapeLock);
        shape = clean;
    }
    shapeVersion.fetch_add (1, std::memory_order_release);
}

int PhaseXpertAudioProcessor::addShapePoint (float x, float y)
{
    int inserted = -1;
    {
        const juce::SpinLock::ScopedLockType lock (shapeLock);
        if (shape.count >= px::maxShapePoints)
            return -1;

        x = juce::jlimit (0.0f, 1.0f, x);
        int at = 0;
        while (at < shape.count && shape.x[(size_t) at] < x)
            ++at;

        const bool clashLeft  = at > 0 && x - shape.x[(size_t) at - 1] < px::minPointSpacing;
        const bool clashRight = at < shape.count && shape.x[(size_t) at] - x < px::minPointSpacing;
        if (clashLeft || clashRight)
            return -1;

        for (int i = shape.count; i > at; --i)
        {
            shape.x[(size_t) i] = shape.x[(size_t) i - 1];
            shape.y[(size_t) i] = shape.y[(size_t) i - 1];
            shape.curve[(size_t) i] = shape.curve[(size_t) i - 1];
            shape.curveType[(size_t) i] = shape.curveType[(size_t) i - 1];
        }
        shape.x[(size_t) at] = x;
        shape.y[(size_t) at] = juce::jlimit (0.0f, 1.0f, y);
        // the split segment keeps its bend on both halves
        ++shape.count;
        inserted = at;
    }
    shapeVersion.fetch_add (1, std::memory_order_release);
    return inserted;
}

bool PhaseXpertAudioProcessor::removeShapePoint (int index)
{
    {
        const juce::SpinLock::ScopedLockType lock (shapeLock);
        if (shape.count <= 2 || index < 0 || index >= shape.count)
            return false;
        for (int i = index; i < shape.count - 1; ++i)
        {
            shape.x[(size_t) i] = shape.x[(size_t) i + 1];
            shape.y[(size_t) i] = shape.y[(size_t) i + 1];
            shape.curve[(size_t) i] = shape.curve[(size_t) i + 1];
            shape.curveType[(size_t) i] = shape.curveType[(size_t) i + 1];
        }
        --shape.count;
    }
    shapeVersion.fetch_add (1, std::memory_order_release);
    return true;
}

void PhaseXpertAudioProcessor::moveShapePoint (int index, float x, float y)
{
    {
        const juce::SpinLock::ScopedLockType lock (shapeLock);
        if (index < 0 || index >= shape.count)
            return;
        const auto lo = index > 0 ? shape.x[(size_t) index - 1] + px::minPointSpacing : 0.0f;
        const auto hi = index < shape.count - 1 ? shape.x[(size_t) index + 1] - px::minPointSpacing : 1.0f;
        shape.x[(size_t) index] = juce::jlimit (lo, juce::jmax (lo, hi), x);
        shape.y[(size_t) index] = juce::jlimit (0.0f, 1.0f, y);
    }
    shapeVersion.fetch_add (1, std::memory_order_release);
}

void PhaseXpertAudioProcessor::setSegmentCurve (int segment, float bend, int type)
{
    {
        const juce::SpinLock::ScopedLockType lock (shapeLock);
        if (segment < 0 || segment >= shape.count - 1)
            return;
        shape.curve[(size_t) segment] = juce::jlimit (-1.0f, 1.0f, bend);
        if (type >= 0)
            shape.curveType[(size_t) segment] = type == 1 ? 1 : 0;
    }
    shapeVersion.fetch_add (1, std::memory_order_release);
}

float PhaseXpertAudioProcessor::audibleWeightAt (double samplesFromNow) const noexcept
{
    const auto& w = weightContext;
    if (w.mix <= 0.0f)
        return 1.0f;
    double pos = (w.ppqNow + (samplesFromNow + (double) w.delay) / w.samplesPerBeat) / w.cycleBeats;
    pos -= std::floor (pos);
    const float l = (float) pos * (float) lutSize;
    const int i = juce::jlimit (0, lutSize - 1, (int) l);
    const float shapeAt = shapeLut[(size_t) i] + (l - (float) i) * (shapeLut[(size_t) i + 1] - shapeLut[(size_t) i]);
    return 1.0f - (1.0f - shapeAt) * w.mix;
}

void PhaseXpertAudioProcessor::applyPreset (int presetIndex)
{
    setShape (px::makePreset (presetIndex));
}

//==============================================================================
bool PhaseXpertAudioProcessor::alignStereoChannels() noexcept
{
    const int count = stereoHistorySamples.load();
    if (! stereoHistoryIsStereo.load() || count < stereoHistorySize)
        return false;

    std::array<float, stereoHistorySize> left {}, right {};
    const int first = stereoHistoryWrite.load (std::memory_order_acquire);
    for (int i = 0; i < stereoHistorySize; ++i)
    {
        const auto index = (size_t) ((first + i) % stereoHistorySize);
        left[(size_t) i]  = stereoLeftHistory[index].load (std::memory_order_relaxed);
        right[(size_t) i] = stereoRightHistory[index].load (std::memory_order_relaxed);
    }

    auto leftSorted = left, rightSorted = right;
    std::sort (leftSorted.begin(), leftSorted.end());
    std::sort (rightSorted.begin(), rightSorted.end());
    const auto lo = (size_t) (stereoHistorySize / 100), hi = (size_t) ((stereoHistorySize * 99) / 100);
    const auto leftOffset  = 0.5f * (leftSorted[lo] + leftSorted[hi]);
    const auto rightOffset = 0.5f * (rightSorted[lo] + rightSorted[hi]);

    double leftEnergy = 0.0, rightEnergy = 0.0;
    for (int i = 0; i < stereoHistorySize; ++i)
    {
        const auto l = (double) left[(size_t) i] - leftOffset;
        const auto r = (double) right[(size_t) i] - rightOffset;
        leftEnergy += l * l;
        rightEnergy += r * r;
    }
    const auto leftRms  = std::sqrt (leftEnergy / stereoHistorySize);
    const auto rightRms = std::sqrt (rightEnergy / stereoHistorySize);
    if (leftRms < 1.0e-5 || rightRms < 1.0e-5)
        return false;

    // Offsets only centre the analysis; the 2 Hz DC blocker handles DC in the
    // audio path (a static offset was audible as clicks once the audio stopped).
    stereoOffsetTarget[0].store (0.0f);
    stereoOffsetTarget[1].store (0.0f);
    // Match the weaker channel by cutting only the louder side; never boost.
    const auto matched = juce::jmin (leftRms, rightRms);
    stereoGainTarget[0].store ((float) juce::jlimit (0.001, 1.0, matched / leftRms));
    stereoGainTarget[1].store ((float) juce::jlimit (0.001, 1.0, matched / rightRms));

    double bestMagnitude = 0.0, bestCorrelation = 0.0;
    int bestLag = 0;
    // Only real L/R timing errors (up to 1 ms) are corrected. A larger shift on a
    // sustained bass would just be a disguised polarity flip (half a cycle).
    const int maxLag = juce::jmin (maxStereoDelay, juce::roundToInt (0.001 * currentSampleRate));
    for (int lag = -maxLag; lag <= maxLag; ++lag)
    {
        double c = 0.0, el = 0.0, er = 0.0;
        int pairs = 0;
        for (int i = juce::jmax (0, -lag); i < stereoHistorySize && i + lag < stereoHistorySize; ++i)
        {
            const auto l = (double) left[(size_t) i] - leftOffset;
            const auto r = (double) right[(size_t) (i + lag)] - rightOffset;
            c += l * r;
            el += l * l;
            er += r * r;
            ++pairs;
        }
        if (pairs < 256)
            continue;
        c /= std::sqrt (el * er + 1.0e-18);
        if (c > bestMagnitude)   // in-phase match only: L/R are aligned in time, never by flipping one
        {
            bestMagnitude = c;
            bestCorrelation = c;
            bestLag = lag;
        }
    }

    if (bestMagnitude >= 0.5)
    {
        // Positive lag: right trails left, so delay left.
        stereoDelayTarget[0].store (bestLag > 0 ? bestLag : 0);
        stereoDelayTarget[1].store (bestLag < 0 ? -bestLag : 0);
        juce::ignoreUnused (bestCorrelation);
        stereoInvertRightTarget.store (false);   // never flip polarity: timing and level only
    }
    else
    {
        stereoDelayTarget[0].store (0);
        stereoDelayTarget[1].store (0);
        stereoInvertRightTarget.store (false);
    }
    stereoCalibrationReady.store (true);
    return true;
}

void PhaseXpertAudioProcessor::resetStereoAlignment() noexcept
{
    stereoCalibrationReady.store (false);
    for (size_t ch = 0; ch < 2; ++ch)
    {
        stereoGainTarget[ch].store (1.0f);
        stereoOffsetTarget[ch].store (0.0f);
        stereoDelayTarget[ch].store (0);
    }
    stereoInvertRightTarget.store (false);
}

void PhaseXpertAudioProcessor::getStereoAlignReadout (float& leftInputDb, float& rightInputDb,
                                                      float& leftTrimDb, float& rightTrimDb,
                                                      float& leftDelayMs, float& rightDelayMs,
                                                      int& inputChannels) const noexcept
{
    leftInputDb   = stereoInputDbReadout[0].load();
    rightInputDb  = stereoInputDbReadout[1].load();
    leftTrimDb    = stereoTrimDbReadout[0].load();
    rightTrimDb   = stereoTrimDbReadout[1].load();
    leftDelayMs   = stereoOffsetReadout[0].load();
    rightDelayMs  = stereoOffsetReadout[1].load();
    inputChannels = stereoInputChannelsReadout.load();
}

//==============================================================================
juce::AudioProcessorEditor* PhaseXpertAudioProcessor::createEditor()
{
    return new PhaseXpertAudioProcessorEditor (*this);
}

void PhaseXpertAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    const auto s = getShape();
    state.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
    state.setProperty ("customShapePointCount", s.count, nullptr);
    for (int i = 0; i < s.count; ++i)
    {
        state.setProperty ("customShapePoint"  + juce::String (i), s.y[(size_t) i], nullptr);
        state.setProperty ("customShapePointX" + juce::String (i), s.x[(size_t) i], nullptr);
        state.setProperty ("customShapeCurve" + juce::String (i), s.curve[(size_t) i], nullptr);
        state.setProperty ("customShapeCurveType" + juce::String (i), s.curveType[(size_t) i], nullptr);
    }
    state.setProperty ("stereoGainLeft",    stereoGainTarget[0].load(), nullptr);
    state.setProperty ("stereoGainRight",   stereoGainTarget[1].load(), nullptr);
    state.setProperty ("stereoOffsetLeft",  stereoOffsetTarget[0].load(), nullptr);
    state.setProperty ("stereoOffsetRight", stereoOffsetTarget[1].load(), nullptr);
    state.setProperty ("stereoDelayLeft",   stereoDelayTarget[0].load(), nullptr);
    state.setProperty ("stereoDelayRight",  stereoDelayTarget[1].load(), nullptr);
    state.setProperty ("stereoInvertRight", stereoInvertRightTarget.load(), nullptr);
    state.setProperty ("stereoCalibrationReady", stereoCalibrationReady.load(), nullptr);
    state.setProperty ("editorScale", editorScale.load(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PhaseXpertAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    parameters.replaceState (state);

    px::ShapeData loaded;
    loaded.count = juce::jlimit (2, px::maxShapePoints, (int) state.getProperty ("customShapePointCount", 0));
    bool hasShape = state.hasProperty ("customShapePoint0");
    for (int i = 0; i < loaded.count && hasShape; ++i)
    {
        loaded.y[(size_t) i] = (float) state.getProperty ("customShapePoint" + juce::String (i), 1.0f);
        loaded.x[(size_t) i] = (float) state.getProperty ("customShapePointX" + juce::String (i),
                                                          (float) i / (float) (loaded.count - 1));
        loaded.curve[(size_t) i] = (float) state.getProperty ("customShapeCurve" + juce::String (i), 0.0f);
        loaded.curveType[(size_t) i] = (int) state.getProperty ("customShapeCurveType" + juce::String (i), 0);
    }
    setShape (hasShape ? loaded : px::makePreset (0));

    stereoGainTarget[0].store ((float) juce::jlimit (0.001, 1.0, (double) state.getProperty ("stereoGainLeft", 1.0)));
    stereoGainTarget[1].store ((float) juce::jlimit (0.001, 1.0, (double) state.getProperty ("stereoGainRight", 1.0)));
    stereoOffsetTarget[0].store (0.0f);   // legacy 0.6 offsets are ignored (see DC blocker)
    stereoOffsetTarget[1].store (0.0f);
    stereoDelayTarget[0].store (juce::jlimit (0, maxStereoDelay, (int) state.getProperty ("stereoDelayLeft", 0)));
    stereoDelayTarget[1].store (juce::jlimit (0, maxStereoDelay, (int) state.getProperty ("stereoDelayRight", 0)));
    stereoInvertRightTarget.store (false);   // legacy sessions: polarity flips are no longer applied
    stereoCalibrationReady.store ((bool) state.getProperty ("stereoCalibrationReady", false));
    editorScale.store (juce::jlimit (0.6f, 1.6f, (float) state.getProperty ("editorScale", 1.0f)));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PhaseXpertAudioProcessor();
}
