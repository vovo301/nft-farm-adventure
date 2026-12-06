#pragma once
#include <JuceHeader.h>
#include "PhaseXpertDSP.h"
#include <array>
#include <atomic>

namespace px::id
{
    inline constexpr const char* division        = "division";
    inline constexpr const char* grid            = "gridDivision";
    inline constexpr const char* snap            = "snapGrid";
    inline constexpr const char* linear          = "linearEnvelope";
    inline constexpr const char* mix             = "sidechainMix";
    inline constexpr const char* delay           = "alignmentDelay";
    inline constexpr const char* invert          = "phaseInvert";
    inline constexpr const char* adaptive        = "adaptive";
    inline constexpr const char* threshold       = "kickThreshold";
    inline constexpr const char* stereoAlign     = "stereoAlign";
    inline constexpr const char* smooth          = "duckSmooth";
    inline constexpr const char* balance         = "autoBalance";
    inline constexpr const char* symmetry        = "waveSymmetry";
    inline constexpr const char* cycleLock       = "cycleLock";
    inline constexpr const char* cycleLockAmount = "cycleLockAmount";
    inline constexpr const char* autoPolarity    = "autoPolarity";
}

class PhaseXpertAudioProcessor final : public juce::AudioProcessor
{
public:
    PhaseXpertAudioProcessor();
    ~PhaseXpertAudioProcessor() override = default;

    // ------------------------------------------------------------ AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }
    const juce::String getName() const override         { return JucePlugin_Name; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    bool isMidiEffect() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.0; }
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return parameters; }

    // -------------------------------------------- envelope shape (message thread)
    px::ShapeData getShape() const;
    juce::uint32 getShapeVersion() const noexcept { return shapeVersion.load(); }
    void setShape (const px::ShapeData&);
    int addShapePoint (float x, float y);            // returns new index or -1
    bool removeShapePoint (int index);
    void moveShapePoint (int index, float x, float y);
    void setSegmentCurve (int segment, float bend, int type = -1);   // type -1 = keep
    void applyPreset (int presetIndex);

    // ------------------------------------------------------- live readouts (GUI)
    static constexpr int scopeSize = 512;
    void copyScope (float* kick, float* bassIn, float* bassOut) const noexcept;
    float getCurrentBpm() const noexcept          { return currentBpm.load(); }
    bool isHostSynced() const noexcept            { return hostSynced.load(); }
    float getPlayPhase() const noexcept           { return playPhase.load(); }
    float getAppliedDelayMs() const noexcept      { return appliedDelayMs.load(); }
    float getMatchConfidence() const noexcept     { return matchConfidence.load(); }
    int getKickHitCount() const noexcept          { return kickHits.load(); }
    int getSidechainChannels() const noexcept     { return sidechainChannels.load(); }
    int getDelayMoveCount() const noexcept        { return delayMoves.load(); }
    float takeKickPeak() noexcept                 { return kickPeak.exchange (0.0f); }   // peak since last call
    float takeOutputPeak() noexcept               { return outputPeak.exchange (0.0f); }
    float getLatencyMs() const noexcept           { return (float) (1000.0 * latencySamples / juce::jmax (1.0, currentSampleRate)); }

    // ----------------------------------------------------------- learn / reset
    static constexpr int learnHits = 8;
    void startLearn() noexcept                    { learnRequested.store (true); }
    int getLearnState() const noexcept            { return learnState.load(); }   // 0 idle, 1 running, 2 done
    int getLearnProgress() const noexcept         { return learnProgress.load(); }
    bool takeLearnResult (float& milliseconds) noexcept;
    void requestAlignReset() noexcept             { resetRequested.store (true); }

    // ------------------------------------------------------------ stereo L/R
    bool alignStereoChannels() noexcept;
    void resetStereoAlignment() noexcept;
    bool isStereoCalibrationReady() const noexcept { return stereoCalibrationReady.load(); }
    void getStereoAlignReadout (float& leftInputDb, float& rightInputDb,
                                float& leftTrimDb, float& rightTrimDb,
                                float& leftDelayMs, float& rightDelayMs,
                                int& inputChannels) const noexcept;

    /** Waveform symmetry readout: asymmetry before/after (-1..+1) and average reduction of the bigger side (dB). */
    void getSymmetryReadout (float& before, float& after, float& reductionDb) const noexcept
    {
        before = symBefore.load(); after = symAfter.load(); reductionDb = symReduction.load();
    }

    /** Real-time L/R balance readout (dB). */
    void getBalanceReadout (float& outLeftDb, float& outRightDb, float& gainLeftDb, float& gainRightDb) const noexcept
    {
        outLeftDb = balanceOutDb[0].load();  outRightDb = balanceOutDb[1].load();
        gainLeftDb = balanceGainDb[0].load(); gainRightDb = balanceGainDb[1].load();
    }

    float getEditorScale() const noexcept         { return editorScale.load(); }
    void setEditorScale (float s) noexcept        { editorScale.store (s); }

private:
    void rebuildShapeLut() noexcept;

    juce::AudioProcessorValueTreeState parameters;
    std::atomic<float>* divisionParam = nullptr;
    std::atomic<float>* linearParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* delayParam = nullptr;
    std::atomic<float>* invertParam = nullptr;
    std::atomic<float>* adaptiveParam = nullptr;
    std::atomic<float>* thresholdParam = nullptr;
    std::atomic<float>* stereoAlignParam = nullptr;
    std::atomic<float>* smoothParam = nullptr;
    std::atomic<float>* balanceParam = nullptr;
    std::atomic<float>* symmetryParam = nullptr;
    std::atomic<float>* cycleLockParam = nullptr;
    std::atomic<float>* autoPolarityParam = nullptr;
    std::atomic<float>* cycleLockAmountParam = nullptr;
    px::CycleLock cycleLock;
    px::HalfWaveSymmetry symmetry;
    std::atomic<float> symBefore { 0.0f }, symAfter { 0.0f }, symReduction { 0.0f };

    // ---- real-time L/R balance (power preserving, gated, slow and smooth)
    std::array<float, 2> balanceMeanSquare { 0.0f, 0.0f }, balanceOutMeanSquare { 0.0f, 0.0f };
    std::array<float, 2> balanceGainTarget { 1.0f, 1.0f }, balanceGain { 1.0f, 1.0f };
    std::array<std::atomic<float>, 2> balanceOutDb { -120.0f, -120.0f }, balanceGainDb { 0.0f, 0.0f };

    // ---- timing
    double currentSampleRate = 44100.0;
    int latencySamples = 0;
    double freeRunPpq = 0.0;
    double lastBpm = 120.0;

    // ---- delay lines (power of two, Hermite reads)
    juce::AudioBuffer<float> delayBuffer;
    std::vector<float> kickVisualRing;
    int ringMask = 0;
    int writePosition = 0;

    // ---- tap crossfader (delay changes never glide = no pitch warble)
    float tapCurrent = 0.0f, tapNext = 0.0f, tapFadePos = 1.0f, tapFadeIncrement = 0.0f;
    float signCurrent = 1.0f, signNext = 1.0f;          // per-note polarity of each tap (auto polarity)
    float adaptiveSign = 1.0f, proposedSign = 1.0f;
    bool tapFading = false;
    float duckGainSmoothed = 1.0f, duckSmoothCoefficient = 1.0f;

    // ---- adaptive engine
    px::AdaptiveAligner aligner;
    float adaptiveTarget = 0.0f;
    bool adaptiveWasOn = false, adaptiveLocked = false;
    float lastBassPeriod = 0.0f, pendingEstimate = 0.0f;
    bool havePending = false;
    float proposedTarget = 0.0f;      // decided alignment, applied when the bass is muted
    bool hasProposal = false;
    float lutMinimum = 1.0f;          // lowest point of the ducking curve
    // ducking weight of the bass at a future input sample (for the adaptive engine)
    struct WeightContext { const PhaseXpertAudioProcessor* owner; double ppqNow, samplesPerBeat, cycleBeats; float mix, delay; };
    WeightContext weightContext {};
    float audibleWeightAt (double samplesFromNow) const noexcept;
    static float futureWeightCallback (void* ctx, int offset) noexcept
    { auto* w = static_cast<WeightContext*> (ctx); return w->owner->audibleWeightAt ((double) offset); }
    std::atomic<int> delayMoves { 0 };
    std::atomic<bool> resetRequested { false }, learnRequested { false };
    std::atomic<int> learnState { 0 }, learnProgress { 0 };
    std::atomic<float> learnResultMs { 0.0f };
    std::array<float, learnHits> learnValues {};
    int learnCollected = 0;

    // ---- envelope shape: message thread edits under a spin lock, the audio
    //      thread try-locks once per block and rebuilds a lookup table.
    mutable juce::SpinLock shapeLock;
    px::ShapeData shape;
    std::atomic<juce::uint32> shapeVersion { 1 };
    px::ShapeData audioShape;
    juce::uint32 audioShapeVersion = 0;
    bool audioShapeLinear = false;
    static constexpr int lutSize = 2048;
    std::array<float, lutSize + 1> shapeLut {};

    // ---- readouts
    std::atomic<float> currentBpm { 120.0f }, playPhase { 0.0f }, appliedDelayMs { 0.0f }, matchConfidence { 0.0f };
    std::atomic<bool> hostSynced { false };
    std::atomic<int> kickHits { 0 }, sidechainChannels { 0 };
    std::atomic<float> kickPeak { 0.0f }, outputPeak { 0.0f };
    std::array<std::atomic<float>, scopeSize> scopeKick {}, scopeBass {}, scopeDucked {};
    int scopeBin = -1;
    float scopeKickPeak = 0.0f, scopeBassPeak = 0.0f, scopeDuckedPeak = 0.0f;

    // DC blockers (2 Hz): DC in the source would otherwise be pumped by the
    // ducking envelope and heard as clicks on every beat, even in silence.
    std::array<float, 3> dcX1 {}, dcY1 {};
    float dcCoefficient = 0.9997f;

    // ---- stereo L/R calibration
    static constexpr int stereoHistorySize = 2048;
    std::array<std::atomic<float>, stereoHistorySize> stereoLeftHistory {}, stereoRightHistory {};
    std::atomic<int> stereoHistoryWrite { 0 }, stereoHistorySamples { 0 };
    std::atomic<bool> stereoHistoryIsStereo { false };
    std::array<std::atomic<float>, 2> stereoGainTarget { 1.0f, 1.0f };
    std::array<std::atomic<float>, 2> stereoOffsetTarget { 0.0f, 0.0f };
    std::array<std::atomic<int>, 2> stereoDelayTarget { 0, 0 };
    std::atomic<bool> stereoInvertRightTarget { false };
    std::array<float, 2> stereoGainSmoothed { 1.0f, 1.0f };
    std::array<float, 2> stereoOffsetSmoothed { 0.0f, 0.0f };
    std::array<float, 2> stereoDelaySmoothed { 0.0f, 0.0f };
    float stereoInvertRightSmoothed = 0.0f;
    float stereoRmsLeftSquared = 0.0f, stereoRmsRightSquared = 0.0f;
    std::array<std::atomic<float>, 2> stereoInputDbReadout { -120.0f, -120.0f };
    std::array<std::atomic<float>, 2> stereoTrimDbReadout { 0.0f, 0.0f };
    std::array<std::atomic<float>, 2> stereoOffsetReadout { 0.0f, 0.0f };
    std::atomic<int> stereoInputChannelsReadout { 0 };
    std::atomic<bool> stereoCalibrationReady { false };

    std::atomic<float> editorScale { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhaseXpertAudioProcessor)
};
