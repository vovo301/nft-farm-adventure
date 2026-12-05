#pragma once
#include <JuceHeader.h>
#include "XpertCommon.h"
#include "DriveXpertDSP.h"
#include <array>
#include <atomic>

class DriveXpertAudioProcessor final : public xpert::MultibandProcessorBase
{
public:
    static constexpr int numBands = 4;

    DriveXpertAudioProcessor();

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;

    float takeBandInPeak (int band) noexcept  { return bandInPeak[(size_t) band].exchange (0.0f); }
    float takeBandOutPeak (int band) noexcept { return bandOutPeak[(size_t) band].exchange (0.0f); }

private:
    struct BandParams
    {
        std::atomic<float>* type = nullptr, *drive = nullptr, *gate = nullptr, *width = nullptr, *pan = nullptr,
                          * mix = nullptr, *gain = nullptr, *solo = nullptr, *mute = nullptr, *bypass = nullptr;
    };

    void processChunk (juce::AudioBuffer<float>&, int start, int n, int numChannels);
    void saturate (int band, juce::dsp::AudioBlock<float>& block, int osFactor, float globalMix, bool autoGain);
    void setOversampling (int index);

    std::array<BandParams, numBands> bandParams;
    std::array<std::atomic<float>*, 3> crossoverParams {};
    std::atomic<float>* osParam = nullptr, *autoGainParam = nullptr, *mixParam = nullptr, *outputParam = nullptr;

    xpert::Crossover4 crossover;
    std::array<juce::AudioBuffer<float>, numBands> bandBuffers;
    std::array<std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, numBands>, 2> oversamplers;   // [2x, 4x][band]
    std::array<dx::BandState, numBands> states;
    std::array<float, numBands> lastWidth {}, lastPan {}, lastGain {};
    float lastOutput = 1.0f;
    int osIndex = -1, maxBlock = 512;
    double baseRate = 44100.0;

    std::array<std::atomic<float>, numBands> bandInPeak {}, bandOutPeak {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DriveXpertAudioProcessor)
};
