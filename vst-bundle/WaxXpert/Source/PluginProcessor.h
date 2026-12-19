#pragma once
#include <JuceHeader.h>
#include "XpertCommon.h"
#include "WaxParams.h"
#include "WaxTables.h"
#include "WaxVoice.h"
#include "WaxFx.h"
#include <array>
#include <atomic>

class WaxXpertAudioProcessor final : public juce::AudioProcessor
{
public:
    WaxXpertAudioProcessor();
    ~WaxXpertAudioProcessor() override = default;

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
    void setCurrentProgram (int index) override      { if (index != presetManager.getCurrentFactoryIndex()) presetManager.loadFactory (index); }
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

    /** Table an oscillator plays now (factory or the loaded WAV). */
    const wax::Wavetable* getTable (int osc) const noexcept;
    bool loadUserWavetable (int osc, const juce::File& file);
    juce::String getUserWavetableName (int osc) const;

private:
    void handleMidi (const juce::MidiMessage&);
    void noteOn (int note, float velocity);
    void noteOff (int note);
    void readParameters();
    void updateGlobalLfos (float dt, double ppq, bool synced);

    juce::StringArray ids;
    juce::AudioProcessorValueTreeState parameters;
    xpert::PresetManager presetManager;
    std::vector<std::atomic<float>*> raw;
    std::vector<float> values;

    std::array<wax::Voice, wax::voicePool> voices;
    wax::Context ctx;
    wax::FxRack fx;
    std::array<wax::Lfo, wax::numLfos> globalLfos;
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
    std::array<juce::String, wax::numOsc> userPaths;
    juce::CriticalSection loadLock;

    xpert::SpectrumFifo scopeFifo;
    std::atomic<float> outputPeak { 0.0f }, cpuLoad { 0.0f }, editorScale { 1.0f };
    std::atomic<int> activeVoices { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaxXpertAudioProcessor)
};
