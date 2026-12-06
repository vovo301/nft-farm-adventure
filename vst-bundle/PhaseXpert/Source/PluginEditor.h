#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>
#include <vector>

//==============================================================================
/** Clean dark look: near-black panels, one strong neon accent, outlined keys
    with a soft 3D relief that light up in the accent colour when active. */
class PhaseXpertLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PhaseXpertLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;

    static juce::Font uiFont (float size, bool bold = true);
    static bool isLit (const juce::Button&);
};

//==============================================================================
/** Label / value rows on a flat dark plate. */
class LcdDisplay final : public juce::Component
{
public:
    struct Row
    {
        juce::String label, value;
        int led = -1;               // -1 none, 0 off, 1 on
        bool highlight = false;
    };

    LcdDisplay() { setOpaque (true); setInterceptsMouseClicks (false, false); }
    void setRows (std::vector<Row>);
    void paint (juce::Graphics&) override;

private:
    std::vector<Row> rows;
};

//==============================================================================
/** Segmented peak meter with hold and a dB readout. */
class LevelMeter final : public juce::Component
{
public:
    explicit LevelMeter (juce::String name) : title (std::move (name)) { setOpaque (true); }
    void pushPeak (float linearPeak);
    void paint (juce::Graphics&) override;

private:
    juce::String title;
    float levelDb = -80.0f, holdDb = -80.0f;
    int holdFrames = 0;
};

//==============================================================================
/** Preset tile showing a thumbnail of its curve. */
class PresetTile final : public juce::Button
{
public:
    explicit PresetTile (int presetIndex);
    void setActive (bool);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    int index;
    bool active = false;
    px::ShapeData shape;
};

//==============================================================================
/** Scope + grid + envelope + playhead in one component and one coordinate
    system, so nodes, grid lines and the audible curve always coincide. */
class EnvelopeDisplay final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit EnvelopeDisplay (PhaseXpertAudioProcessor&);

    void refreshFromProcessor();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> plotArea() const;
    juce::Point<float> toScreen (float x, float y) const;
    juce::Point<float> toNormal (juce::Point<float>) const;
    int nodeAt (juce::Point<float>) const;
    int segmentHandleAt (juce::Point<float>) const;
    juce::Point<float> segmentHandle (int segment) const;
    void showSegmentMenu (int segment);
    float snapX (float x, float lo, float hi, float fallback) const;
    void dragNode (const juce::MouseEvent&);
    void showContextMenu();

    PhaseXpertAudioProcessor& processor;
    px::ShapeData shape;
    juce::uint32 shapeVersion = 0;
    bool linear = false, snap = true, synced = false;
    int division = 2, grid = 2;
    float playPhase = 0.0f;
    std::array<float, PhaseXpertAudioProcessor::scopeSize> kick {}, bass {}, bassOut {};
    int dragIndex = -1, hoverIndex = -1;
    bool dragSnapped = false;
    int curveIndex = -1, curveHover = -1;      // segment whose bend is being dragged / hovered
    float curveStart = 0.0f, curveStartY = 0.0f;
};

//==============================================================================
class PhaseXpertPanel final : public juce::Component, private juce::Timer
{
public:
    static constexpr int designWidth = 1180, designHeight = 700;

    explicit PhaseXpertPanel (PhaseXpertAudioProcessor&);
    ~PhaseXpertPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setParameter (const char* id, float plainValue);
    void stereoButtonClicked();

    using SliderAttachment   = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment   = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    PhaseXpertAudioProcessor& processor;
    juce::TooltipWindow tooltips { this, 700 };

    juce::Slider delayKnob, mixKnob, thresholdKnob, smoothKnob;
    juce::TextButton adaptiveButton { "ADAPTIVE" }, learnButton { "LEARN 8 HITS" },
                     invertButton { "INVERT" }, resetButton { "RESET" },
                     snapButton { "SNAP" }, straightButton { "STRAIGHT" },
                     stereoButton { "STEREO FIX" }, balanceButton { "BALANCE L/R" },
                     symmetryButton { "SYMMETRY" }, cycleLockButton { "CYCLE LOCK" }, autoPolarityButton { "+/-" };
    std::array<juce::TextButton, 6> cycleChips;
    std::vector<std::unique_ptr<PresetTile>> presetTiles;
    juce::ComboBox gridBox;
    EnvelopeDisplay envelope;
    LcdDisplay alignLcd, stereoLcd;
    LevelMeter kickMeter { "KICK" }, outMeter { "BASS OUT" };
    juce::Label tempoLabel;

    std::unique_ptr<SliderAttachment> delayAttachment, mixAttachment, thresholdAttachment, smoothAttachment;
    std::unique_ptr<ButtonAttachment> cycleLockAttachment, autoPolarityAttachment;
    std::unique_ptr<ButtonAttachment> adaptiveAttachment, invertAttachment, snapAttachment, straightAttachment, balanceAttachment, symmetryAttachment;
    std::unique_ptr<ComboBoxAttachment> gridAttachment;

    int lastHitCount = 0;
    juce::uint32 lastHitTime = 0;
    juce::String learnMessage;
    juce::uint32 learnMessageTime = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhaseXpertPanel)
};

//==============================================================================
class PhaseXpertAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PhaseXpertAudioProcessorEditor (PhaseXpertAudioProcessor&);
    ~PhaseXpertAudioProcessorEditor() override;

    void resized() override;

private:
    PhaseXpertAudioProcessor& processor;
    PhaseXpertLookAndFeel lookAndFeel;
    PhaseXpertPanel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhaseXpertAudioProcessorEditor)
};
