#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "XpertUI.h"

namespace waxui
{
    const juce::Colour honey { 0xffffb53a };
    const juce::Colour honeyDeep { 0xffc8701e };

    /** A view that repaints itself from the editor timer when what it shows changes. */
    class Display : public juce::Component
    {
    public:
        virtual void refresh() = 0;
    };

    struct Spec
    {
        enum Kind { Knob, Bipolar, Combo, Toggle, Choice, Custom };
        Kind kind = Knob;
        juce::String id, label;
        int width = 0;
        juce::Component* custom = nullptr;
    };

    /** Panel of controls bound to parameters: optional on/off key and header controls,
        an optional display, then rows of controls laid out left to right. */
    class ParamPanel : public juce::Component
    {
    public:
        ParamPanel (juce::AudioProcessorValueTreeState& vts, juce::String title, juce::String onId,
                    std::vector<std::vector<Spec>> rows, std::vector<Spec> header = {},
                    std::unique_ptr<Display> display = {}, int displayHeight = 0, bool bigKnobs = false);

        void paint (juce::Graphics&) override;
        void resized() override;
        void refresh() { if (display) display->refresh(); }
        int getPreferredHeight() const;

    private:
        juce::Component* make (const Spec&);

        juce::AudioProcessorValueTreeState& state;
        juce::String title;
        std::vector<std::vector<Spec>> rows;
        std::vector<Spec> header;
        std::unique_ptr<Display> display;
        int displayHeight;
        bool big;
        std::unique_ptr<juce::TextButton> onButton;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment;
        std::vector<std::vector<juce::Component*>> rowComps;
        std::vector<juce::Component*> headerComps;
        std::vector<std::unique_ptr<xui::Knob>> knobs;
        juce::OwnedArray<juce::Component> owned;
        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAtt;
        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtt;
        std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels;
    };

    class MatrixRow : public juce::Component
    {
    public:
        MatrixRow (juce::AudioProcessorValueTreeState&, int slot);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        int slot;
        juce::ComboBox src, via, dst;
        juce::Slider amount;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> srcA, viaA, dstA;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amtA;
    };
}

class WaxXpertPanel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int designWidth = 1280, designHeight = 820;

    explicit WaxXpertPanel (WaxXpertAudioProcessor&);
    ~WaxXpertPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void showPage (int page);

private:
    void timerCallback() override;
    waxui::ParamPanel* add (juce::Component& page, std::unique_ptr<waxui::ParamPanel>);
    void chooseWav (int osc);

    WaxXpertAudioProcessor& processor;
    juce::TooltipWindow tooltips { this, 700 };
    xui::PresetBar presetBar;
    xui::LevelMeter outMeter { "OUT" };
    std::array<juce::TextButton, 4> tabs;
    std::array<juce::Component, 4> pages;
    juce::OwnedArray<waxui::ParamPanel> panels;
    std::array<waxui::ParamPanel*, 32> layoutSlots {};
    juce::OwnedArray<waxui::MatrixRow> matrixRows;
    std::array<juce::TextButton, 2> loadButtons;
    std::unique_ptr<juce::FileChooser> chooser;
    int currentPage = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaxXpertPanel)
};

using WaxXpertAudioProcessorEditor = xui::ScaledEditor<WaxXpertPanel, WaxXpertAudioProcessor>;
