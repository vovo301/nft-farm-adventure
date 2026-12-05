#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "XpertUI.h"

/** Transfer curve of a band (type + drive), with its frequency range. */
class CurveView final : public juce::Component
{
public:
    CurveView (DriveXpertAudioProcessor&, int band);
    void refresh();
    void paint (juce::Graphics&) override;

private:
    DriveXpertAudioProcessor& processor;
    const int band;
    int type = 0;
    float drive = 0;
    bool bypassed = false;
    std::array<float, 3> freqs {};
};

class BandStrip final : public juce::Component
{
public:
    BandStrip (DriveXpertAudioProcessor&, int band);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    DriveXpertAudioProcessor& processor;
    const int band;
    xui::BandKeys keys;
    xui::ChoiceButtons types;
    CurveView curve;
    xui::VMeter inMeter, outMeter;
    xui::Knob drive, gate, width, pan, mix, out;
};

class DriveXpertPanel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int designWidth = 1180, designHeight = 760;

    explicit DriveXpertPanel (DriveXpertAudioProcessor&);
    ~DriveXpertPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    DriveXpertAudioProcessor& processor;
    juce::TooltipWindow tooltips { this, 700 };
    xui::PresetBar presetBar;
    xui::LevelMeter inMeter { "IN" }, outMeter { "OUT" };
    xui::CrossoverView crossover;
    xui::ChoiceButtons oversampling;
    juce::TextButton autoGainButton { "AUTO GAIN" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAttachment;
    xui::Knob mix, output;
    juce::OwnedArray<BandStrip> strips;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DriveXpertPanel)
};

using DriveXpertAudioProcessorEditor = xui::ScaledEditor<DriveXpertPanel, DriveXpertAudioProcessor>;
