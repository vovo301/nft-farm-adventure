#pragma once
#include <JuceHeader.h>
#include "XpertCommon.h"
#include "ShapeXpertDSP.h"
#include <array>
#include <atomic>

class ShapeXpertAudioProcessor final : public xpert::MultibandProcessorBase
{
public:
    static constexpr int numBands = 4;

    ShapeXpertAudioProcessor();

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;

    // GUI readouts
    float getBandGainDb (int band) const noexcept    { return bandGainDb[(size_t) band].load(); }
    float takeBandPeak (int band) noexcept           { return bandPeak[(size_t) band].exchange (0.0f); }
    int getBandTriggers (int band) const noexcept    { return bandTriggers[(size_t) band].load(); }

private:
    struct BandParams
    {
        std::atomic<float>* attack = nullptr, *length = nullptr, *release = nullptr, *sens = nullptr,
                          * gain = nullptr, *solo = nullptr, *mute = nullptr, *bypass = nullptr;
    };

    void updateLatency (bool live);

    std::array<BandParams, numBands> bandParams;
    std::array<std::atomic<float>*, 3> crossoverParams {};
    std::atomic<float>* liveParam = nullptr, *mixParam = nullptr, *outputParam = nullptr;

    xpert::Crossover4 crossover;
    std::array<sx::EnvelopeShaperBand, numBands> shapers;

    // Lookahead: the bands are detected undelayed and heard delayed.
    std::array<std::array<std::vector<float>, 2>, numBands> delayLines;
    int delaySize = 1, delayWrite = 0, lookahead = 0, maxLookahead = 0;
    bool lastLive = false, latencyKnown = false;

    juce::SmoothedValue<float> mixSmooth, outputSmooth;
    std::array<juce::SmoothedValue<float>, numBands> bandGainSmooth;

    std::array<std::atomic<float>, numBands> bandGainDb {}, bandPeak {};
    std::array<std::atomic<int>, numBands> bandTriggers {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShapeXpertAudioProcessor)
};
