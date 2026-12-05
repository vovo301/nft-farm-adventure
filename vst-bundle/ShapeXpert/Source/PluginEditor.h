#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "XpertUI.h"

//==============================================================================
/** Envelope of a hit after shaping: silence, smooth rise to Attack, hold for
    Length, smooth glide to Release. Three draggable nodes. */
class EnvelopeGraph final : public juce::Component, public juce::SettableTooltipClient
{
public:
    EnvelopeGraph (ShapeXpertAudioProcessor&, int band);

    void refresh();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr float windowMs = 300.0f, onsetMs = 12.0f, riseMs = 12.0f, rangeDb = 24.0f;

private:
    juce::Rectangle<float> plot() const;
    float xForMs (float ms) const;
    float msForX (float x) const;
    float yForDb (float db) const;
    float dbForY (float y) const;
    std::array<juce::Point<float>, 3> nodes() const;
    int nodeAt (juce::Point<float>) const;
    void set (juce::RangedAudioParameter*, float plain);

    ShapeXpertAudioProcessor& processor;
    const int band;
    juce::RangedAudioParameter* attackParam, *lengthParam, *releaseParam;
    std::atomic<float>* bypassParam;
    float attack = 0, length = 60, release = 0, liveGainDb = 0;
    bool bypassed = false;
    int lastTriggers = 0;
    juce::uint32 lastHitTime = 0;
    int dragIndex = -1, hoverIndex = -1;
};

//==============================================================================
class BandStrip final : public juce::Component
{
public:
    BandStrip (ShapeXpertAudioProcessor&, int band);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ShapeXpertAudioProcessor& processor;
    const int band;
    xui::BandKeys keys;
    xui::VMeter meter;
    EnvelopeGraph graph;
    xui::Knob attack, length, release, sensitivity, output;
};

//==============================================================================
class ShapeXpertPanel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int designWidth = 1180, designHeight = 760;

    explicit ShapeXpertPanel (ShapeXpertAudioProcessor&);
    ~ShapeXpertPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    ShapeXpertAudioProcessor& processor;
    juce::TooltipWindow tooltips { this, 700 };
    xui::PresetBar presetBar;
    xui::LevelMeter inMeter { "IN" }, outMeter { "OUT" };
    xui::CrossoverView crossover;
    juce::TextButton liveButton { "LIVE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> liveAttachment;
    xui::Knob mix, output;
    juce::OwnedArray<BandStrip> strips;
    juce::String latencyText;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShapeXpertPanel)
};

using ShapeXpertAudioProcessorEditor = xui::ScaledEditor<ShapeXpertPanel, ShapeXpertAudioProcessor>;
