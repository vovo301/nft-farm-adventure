#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "XpertUI.h"
#include "WaxUI.h"

class WaxXpertPanel final : public juce::Component, public juce::DragAndDropContainer, private juce::Timer
{
public:
    static constexpr int designWidth = 1440, designHeight = 900;
    enum Page { Synth, Gen, Kick, Mix, Arp, Matrix, Fx, Options, numPages };

    explicit WaxXpertPanel (WaxXpertAudioProcessor&);
    ~WaxXpertPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void showPage (int page);

private:
    void timerCallback() override;
    void chooseWav (int osc);

    WaxXpertAudioProcessor& processor;
    juce::TooltipWindow tooltips { this, 600 };
    xui::PresetBar presetBar;
    std::array<juce::TextButton, numPages> tabs;
    std::array<std::unique_ptr<juce::Component>, numPages> pages;
    std::unique_ptr<juce::Component> scope, meter;
    std::unique_ptr<juce::FileChooser> chooser;
    int currentPage = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaxXpertPanel)
};

class WaxXpertAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit WaxXpertAudioProcessorEditor (WaxXpertAudioProcessor&);
    ~WaxXpertAudioProcessorEditor() override;
    void resized() override;
    WaxXpertPanel& getPanel() noexcept { return panel; }

private:
    WaxXpertAudioProcessor& processor;
    wui::Look look;
    WaxXpertPanel panel;
};
