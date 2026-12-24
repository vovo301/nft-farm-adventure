#pragma once
#include <JuceHeader.h>
#include "XpertCommon.h"
#include "WaxParams.h"
#include "WaxTables.h"
#include "WaxVoice.h"
#include "WaxFx.h"
#include "WaxGen.h"
#include "WaxKick.h"
#include "WaxAI.h"
#include <array>
#include <atomic>

class WaxXpertAudioProcessor final : public juce::AudioProcessor
{
public:
    WaxXpertAudioProcessor();
    ~WaxXpertAudioProcessor() override { ai->alive = false; }   // a running AI call finishes on its own and is dropped

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                  { return true; }
    const juce::String getName() const override      { return JucePlugin_Name; }
    bool acceptsMidi() const override                { return true; }
    bool producesMidi() const override               { return false; }
    bool isMidiEffect() const override               { return false; }
    double getTailLengthSeconds() const override     { return 4.0; }

    int getNumPrograms() override                    { return juce::jmax (1, presetManager.getNumFactory()); }
    int getCurrentProgram() override                 { return juce::jmax (0, presetManager.getCurrentFactoryIndex()); }
    void setCurrentProgram (int index) override      { if (index != presetManager.getCurrentFactoryIndex()) { presetManager.loadFactory (index); resetKickCal(); } }
    /** A new patch: forget the output phase KICK LOCK learned (it is learned again on the next note). */
    void resetKickCal() noexcept { kickCalReset.store (true); }
    const juce::String getProgramName (int index) override { return presetManager.getFactory (index).name; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // editor access
    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return parameters; }
    xpert::PresetManager& getPresetManager() noexcept               { return presetManager; }
    xpert::SpectrumFifo& getScopeFifo() noexcept                    { return scopeFifo; }
    float getEditorScale() const noexcept                           { return editorScale.load(); }
    void setEditorScale (float s) noexcept                          { editorScale.store (s); }
    float takeOutputPeak() noexcept                                 { return outputPeak.exchange (0.0f); }
    float getCpuLoad() const noexcept                               { return cpuLoad.load(); }
    int getActiveVoices() const noexcept                            { return activeVoices.load(); }

    /** What the newest sounding voice is doing (for animated knobs and displays). */
    struct Live
    {
        std::array<std::atomic<float>, wax::dstCount> mod {};
        std::array<std::atomic<float>, wax::numEnvs> env {};
        std::array<std::atomic<float>, wax::numLfos> lfo {}, lfoPhase {};
        std::atomic<bool> active { false };
    };
    const Live& getLive() const noexcept { return live; }
    juce::MidiKeyboardState& getKeyboardState() noexcept { return keyboardState; }
    int getArpStep() const noexcept { return arpStepLive.load(); }

    /** Table an oscillator plays now (factory or the loaded WAV). */
    const wax::Wavetable* getTable (int osc) const noexcept;
    bool loadUserWavetable (int osc, const juce::File& file);
    juce::String getUserWavetableName (int osc) const;

    // generators (offline)
    wax::gen::PromptResult generateFromPrompt (const juce::String& prompt, int variation);
    bool loadVoiceWavetable (int osc, const juce::String& text, bool autoSpeak);
    juce::String getVoiceText (int osc) const { return voiceText[(size_t) osc]; }
    juce::StringArray getVoicePhones (int osc) const { return voicePhones[(size_t) osc]; }
    const wax::gen::PromptResult& getLastPrompt() const noexcept { return lastPrompt; }
    juce::String getLastPromptText() const { return lastPromptText; }

    // AI engine (Claude, online) - the key is per user, kept outside the session
    struct AiStatus { int state = 0; juce::String message, description; double seconds = 0.0; };   // 0 idle, 1 running, 2 done, 3 error
    bool hasAiKey() const { return wax::ai::Settings::key().isNotEmpty(); }
    juce::String getAiKeyMasked() const { return wax::ai::Settings::masked(); }
    void setAiKey (const juce::String& k) { wax::ai::Settings::setKey (k); }
    /** Starts a Claude design in the background; the patch is applied on the message thread. */
    bool generateWithAI (const juce::String& prompt, bool variation);   // uses the engine chosen in settings (Ollama or Claude)
    int getAiEngine() const { return wax::ai::Settings::engine(); }
    void setAiEngine (int e) { wax::ai::Settings::setEngine (e); }
    juce::String getOllamaModel() const { return wax::ai::Settings::ollamaModel(); }
    void setOllamaModel (const juce::String& m) { wax::ai::Settings::setOllamaModel (m); }
    AiStatus getAiStatus() const;
    juce::String aiCatalog (bool compact = false) const;
    juce::String buildAiRequest (const juce::String& prompt, bool variation, bool local = false);
    /** Applies a design (the JSON Claude returns). Public for tests. */
    bool applyDesign (const juce::var& design, const juce::String& prompt, juce::String& error);
    juce::String getGenTableSpec (int osc) const { return genSpec[(size_t) osc]; }

    // KICK LOCK
    bool loadKickLoop (const juce::File& file);
    bool loadKickLoop (const juce::AudioBuffer<float>& buffer, double sr, const juce::String& name);
    void clearKickLoop();
    const wax::kick::Reference* getKickRef() const noexcept { return kickRef.load(); }
    juce::String getKickPath() const { return kickPath; }
    struct KickLive
    {
        std::atomic<float> sinceHit { -1.0f }, noteHz { 0.0f }, lockedPsi { 0.0f }, defaultPsi { 0.0f }, corrDeg { 0.0f },
                           matchBefore { 0.0f }, matchAfter { 0.0f }, loopPos { -1.0f }, bpm { 120.0f };
        std::atomic<int> locks { 0 }, skipped { 0 };
        std::atomic<bool> playing { false }, outside { false }, glided { false };
        std::atomic<float> measuredDeg { 0.0f }, calDeg { 0.0f };   // closed loop: last error on the real output, learned correction
        std::atomic<int> measures { 0 };
    };
    const KickLive& getKickLive() const noexcept { return kickLive; }
    const wax::KickTrace& getKickTrace() const noexcept { return kickTrace; }
    const wax::Voice& getVoice (int i) const noexcept { return voices[(size_t) i]; }   // tests / display

    /** Hand-drawn LFO shapes (message thread). Setting one re-renders the table the audio thread reads. */
    const wax::LfoShape& getLfoShape (int l) const noexcept { return lfoShapes[(size_t) l]; }
    void setLfoShape (int l, wax::LfoShape shape);
    const float* getLfoTable (int l) const noexcept { return lfoTables[(size_t) l][(size_t) lfoTableIdx[(size_t) l].load()].data(); }

private:
    void handleMidi (const juce::MidiMessage&);
    void noteOn (int note, float velocity);
    void noteOff (int note);
    void readParameters();
    void updateGlobalLfos (float dt, double ppq, bool synced);
    void inputNoteOn (int note, float velocity);
    void inputNoteOff (int note);
    void runArp (int n, double ppqStart, bool playing);
    void triggerArpStep (long long k, double stepSamples);
    void stopArp();
    void applyKickLock (wax::Voice& vc);

    juce::StringArray ids;
    juce::AudioProcessorValueTreeState parameters;
    xpert::PresetManager presetManager;
    std::vector<std::atomic<float>*> raw;
    std::vector<float> values;

    std::array<wax::Voice, wax::voicePool> voices;
    wax::Context ctx;
    wax::FxRack fx;
    std::array<wax::Lfo, wax::numLfos> globalLfos;
    std::array<wax::LfoShape, wax::numLfos> lfoShapes;
    std::array<std::array<std::array<float, wax::lfoTableSize + 1>, 2>, wax::numLfos> lfoTables {};
    std::array<std::atomic<int>, wax::numLfos> lfoTableIdx {};
    juce::Random lfoRng;
    std::array<double, wax::numLfos> globalPhase {};

    std::vector<int> heldNotes;
    std::array<bool, 128> sustained {};
    bool sustainPedal = false;
    float lastPitch = 60.0f;
    juce::uint64 noteCounter = 0;
    std::array<float, wax::dstCount - wax::DFxFirst> fxMod {}, voiceFxMod {};
    bool voiceFxValid = false;
    float wheel = 0, after = 0, bend = 0;
    double sampleRate = 44100.0;
    std::vector<float> scratchL, scratchR;

    std::array<std::atomic<const wax::Wavetable*>, wax::numOsc> userTables {};
    std::vector<std::unique_ptr<wax::Wavetable>> ownedTables;   // kept alive while the plugin lives
    std::array<juce::String, wax::numOsc> userPaths, voiceText;
    std::array<juce::StringArray, wax::numOsc> voicePhones;
    wax::gen::PromptResult lastPrompt;
    juce::String lastPromptText;
    std::array<juce::String, wax::numOsc> genSpec;   // generated / AI wavetables (harmonic spec, rebuilt on load)
    bool installSpec (int osc, const wax::ai::TableSpec& spec);
    struct AiShared
    {
        std::atomic<bool> alive { true };
        std::atomic<int> state { 0 };
        juce::CriticalSection lock;
        juce::String message, description;
        double started = 0.0, finished = 0.0;
    };
    std::shared_ptr<AiShared> ai = std::make_shared<AiShared>();
    std::map<juce::String, juce::StringArray> aiHistory;   // earlier designs per prompt (for variations)
    bool installTable (int osc, std::unique_ptr<wax::Wavetable> t);
    juce::CriticalSection loadLock;

    std::atomic<const wax::kick::Reference*> kickRef { nullptr };
    std::vector<std::unique_ptr<wax::kick::Reference>> ownedKicks;   // kept alive while the plugin lives
    juce::String kickPath;
    KickLive kickLive;
    wax::KickTrace kickTrace;
    juce::uint32 kickTraceId = 0;

    // KICK LOCK closed loop: the bass fundamental measured on the final output (after filters, unison,
    // warp and FX) against the kick, every two bass periods; the correction is learned per note
    struct KickMeasure
    {
        juce::uint32 id = 0;
        int note = -1, count = 0, windows = 0;
        std::complex<double> z {};
        double energy = 0.0, wsum = 0.0;
    } kickMeas;
    std::array<float, 128> kickCal {};
    std::array<bool, 128> kickCalValid {};
    std::atomic<bool> kickCalReset { false };
    void measureKick (const float* mono, int numSamples);
    void finishKickMeasure();
    double kickCalFor (int note) const noexcept;
    double blockPpq = 0.0;
    bool blockPlaying = false;
    int eventOffset = 0;

    xpert::SpectrumFifo scopeFifo;
    std::atomic<float> outputPeak { 0.0f }, cpuLoad { 0.0f }, editorScale { 1.0f };
    std::atomic<int> activeVoices { 0 };
    juce::MidiKeyboardState keyboardState;

    // arpeggiator / note input
    std::array<int, 128> noteMap {};
    std::vector<std::pair<int, float>> arpHeld;   // played order
    struct ArpOff { int note; double samples; };
    std::vector<ArpOff> arpOffs;
    int arpPhysical = 0, arpNoteIdx = 0;
    long long arpNextStep = 0;
    double arpPos = 0.0, arpLastEnd = 0.0;
    bool arpWasPlaying = false, arpWasOn = false;
    juce::Random arpRng;
    std::atomic<int> arpStepLive { -1 };
    Live live;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaxXpertAudioProcessor)
};
