#pragma once
// Shared look (same palette and controls as PhaseXpert / SpectraXpert) and widgets
// for the Xpert multiband plugins. Keep this file identical in every plugin folder.
#include <JuceHeader.h>
#include "XpertCommon.h"
#include <array>

namespace xui
{
    namespace colours
    {
        const juce::Colour background { 0xff0a0c0e };
        const juce::Colour panel      { 0xff14171a };
        const juce::Colour raised     { 0xff1c2024 };
        const juce::Colour stroke     { 0xff2c3238 };
        const juce::Colour screen     { 0xff07090a };
        const juce::Colour segmentOff { 0xff161a1d };
        const juce::Colour text       { 0xffeef1ea };
        const juce::Colour muted      { 0xff7f878e };
        const juce::Colour accent     { 0xffc8f53a };   // neon lime
        const juce::Colour warm       { 0xffffcf3a };
        const juce::Colour hot        { 0xffff4a2b };

        /** Four shades of the same lime, so bands read apart without leaving the palette. */
        inline juce::Colour band (int i)
        {
            static const juce::Colour c[] { juce::Colour (0xffe8f53a), juce::Colour (0xffc8f53a),
                                            juce::Colour (0xffa4ea4a), juce::Colour (0xff7fdc62) };
            return c[juce::jlimit (0, 3, i)];
        }
    }

    inline juce::Font uiFont (float size, bool bold = true)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (0.06f);
    }

    inline juce::Font monoFont (float size)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold));
    }

    inline juce::Path circle (juce::Point<float> c, float r)
    {
        juce::Path p;
        p.addEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        return p;
    }

    inline void setParameter (juce::AudioProcessorValueTreeState& vts, const juce::String& id, float plain)
    {
        if (auto* p = vts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (plain));
            p->endChangeGesture();
        }
    }

    //==========================================================================
    /** PhaseXpert look. Extra per-component properties:
        slider "compact" (small knob), "bipolar" (arc from the centre);
        button "accent" (ARGB string, lit colour), "small" (small text). */
    class LookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
        {
            setColour (juce::ComboBox::textColourId, colours::accent);
            setColour (juce::PopupMenu::backgroundColourId, colours::raised);
            setColour (juce::PopupMenu::textColourId, colours::text);
            setColour (juce::PopupMenu::headerTextColourId, colours::muted);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::accent);
            setColour (juce::PopupMenu::highlightedTextColourId, colours::background);
            setColour (juce::TooltipWindow::backgroundColourId, colours::raised);
            setColour (juce::TooltipWindow::textColourId, colours::text);
            setColour (juce::TooltipWindow::outlineColourId, colours::accent.withAlpha (0.5f));
            setColour (juce::Label::textColourId, colours::text);
            setColour (juce::TextEditor::backgroundColourId, colours::raised);
            setColour (juce::TextEditor::textColourId, colours::accent);
            setColour (juce::TextEditor::outlineColourId, colours::accent.withAlpha (0.7f));
            setColour (juce::TextEditor::focusedOutlineColourId, colours::accent);
            setColour (juce::TextEditor::highlightColourId, colours::accent.withAlpha (0.3f));
            setColour (juce::CaretComponent::caretColourId, colours::accent);
        }

        static bool isLit (const juce::Button& b) { return b.getToggleState() || (bool) b.getProperties()["led"]; }

        static juce::Colour accentOf (const juce::Component& c)
        {
            const auto v = c.getProperties()["accent"];
            return v.isString() ? juce::Colour::fromString (v.toString()) : colours::accent;
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                               float sliderPos, float startAngle, float endAngle, juce::Slider& slider) override
        {
            const bool compact = (bool) slider.getProperties()["compact"];
            const bool bipolar = (bool) slider.getProperties()["bipolar"];
            const auto accent = accentOf (slider);

            auto area = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
            auto nameArea = area.removeFromBottom (compact ? 13.0f : 16.0f);
            auto valueArea = area.removeFromBottom (compact ? 18.0f : 24.0f);
            area.removeFromBottom (compact ? 2.0f : 6.0f);

            const float size = juce::jmin (area.getWidth(), area.getHeight());
            const auto c = area.getCentre();
            const float ringR = size * 0.5f - (compact ? 4.0f : 6.0f);
            const float bodyR = ringR * 0.74f;
            const float pos = juce::jlimit (0.0f, 1.0f, sliderPos);
            const float angle = startAngle + pos * (endAngle - startAngle);
            const auto dir = [] (float a) { return juce::Point<float> (std::sin (a), -std::cos (a)); };
            const bool enabled = slider.isEnabled();
            const float track = compact ? 3.5f : 4.5f;

            juce::Path trackPath;
            trackPath.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, startAngle, endAngle, true);
            g.setColour (colours::stroke);
            g.strokePath (trackPath, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
            if (std::abs (angle - from) > 0.01f)
            {
                juce::Path arc;
                arc.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
                g.setColour (accent.withAlpha (enabled ? 0.16f : 0.06f));
                g.strokePath (arc, juce::PathStrokeType (track * 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (enabled ? accent : accent.withAlpha (0.35f));
                g.strokePath (arc, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            juce::DropShadow (juce::Colours::black.withAlpha (0.7f), compact ? 10 : 16, { 0, compact ? 4 : 6 }).drawForPath (g, circle (c, bodyR));
            juce::ColourGradient body (juce::Colour (0xff30363c), c.x, c.y - bodyR, juce::Colour (0xff111416), c.x, c.y + bodyR, false);
            g.setGradientFill (body);
            g.fillPath (circle (c, bodyR));
            juce::ColourGradient face (juce::Colour (0xff262b30), c.x, c.y - bodyR * 0.8f, juce::Colour (0xff15181b), c.x, c.y + bodyR * 0.8f, false);
            g.setGradientFill (face);
            g.fillPath (circle (c, bodyR * 0.86f));
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            juce::Path rim;
            rim.addCentredArc (c.x, c.y, bodyR - 0.5f, bodyR - 0.5f, 0.0f, -2.2f, 2.2f, true);
            g.strokePath (rim, juce::PathStrokeType (1.0f));

            const auto p1 = c + dir (angle) * (bodyR * 0.30f);
            const auto p2 = c + dir (angle) * (bodyR * 0.74f);
            g.setColour (enabled ? colours::text : colours::muted);
            g.drawLine (p1.x, p1.y, p2.x, p2.y, compact ? 2.2f : 3.0f);
            g.setColour (accent.withAlpha (enabled ? 1.0f : 0.4f));
            const float dot = compact ? 2.0f : 2.6f;
            g.fillEllipse (p2.x - dot, p2.y - dot, dot * 2.0f, dot * 2.0f);

            g.setColour (enabled ? colours::text : colours::muted);
            g.setFont (monoFont (compact ? 12.0f : 14.0f));
            g.drawText (slider.getTextFromValue (slider.getValue()), valueArea, juce::Justification::centred, false);
            g.setColour (colours::muted);
            g.setFont (uiFont (compact ? 9.5f : 11.0f));
            g.drawFittedText (slider.getName().toUpperCase(), nameArea.toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted, bool down) override
        {
            auto r = button.getLocalBounds().toFloat().reduced (2.0f);
            r.removeFromBottom (2.0f);
            const float radius = juce::jmin (7.0f, r.getHeight() * 0.3f);
            const bool lit = isLit (button);
            const auto accent = accentOf (button);
            const float press = down ? 1.5f : 0.0f;

            if (! down)
            {
                g.setColour (juce::Colours::black.withAlpha (0.55f));
                g.fillRoundedRectangle (r.translated (0.0f, 2.0f), radius);
            }
            const auto key = r.translated (0.0f, press);
            if (lit)
            {
                g.setColour (accent.withAlpha (0.12f));
                g.fillRoundedRectangle (key.expanded (3.0f), radius + 3.0f);
            }
            auto top = lit ? juce::Colour (0xff1a1d16).interpolatedWith (accent, 0.12f) : juce::Colour (0xff252a2f);
            auto bottom = lit ? juce::Colour (0xff121410).interpolatedWith (accent, 0.06f) : juce::Colour (0xff17191c);
            if (highlighted && ! down) { top = top.brighter (0.12f); bottom = bottom.brighter (0.08f); }
            if (down)                  { top = top.darker (0.2f);    bottom = bottom.darker (0.1f); }
            juce::ColourGradient fill (top, 0.0f, key.getY(), bottom, 0.0f, key.getBottom(), false);
            g.setGradientFill (fill);
            g.fillRoundedRectangle (key, radius);
            g.setColour (juce::Colours::white.withAlpha (down ? 0.03f : 0.09f));
            g.drawLine (key.getX() + radius, key.getY() + 1.0f, key.getRight() - radius, key.getY() + 1.0f, 1.0f);
            g.setColour (lit ? accent : (highlighted ? colours::muted.withAlpha (0.6f) : colours::stroke.brighter (0.15f)));
            g.drawRoundedRectangle (key.reduced (0.5f), radius, lit ? 1.6f : 1.0f);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool down) override
        {
            auto r = button.getLocalBounds().toFloat().reduced (2.0f);
            r.removeFromBottom (2.0f);
            r = r.translated (0.0f, down ? 1.5f : 0.0f);
            const bool lit = isLit (button);
            g.setFont (uiFont ((bool) button.getProperties()["small"] ? 10.5f : 12.5f));
            g.setColour ((lit ? accentOf (button) : colours::text.withAlpha (0.85f)).withAlpha (button.isEnabled() ? 1.0f : 0.35f));
            g.drawFittedText (button.getButtonText(), r.reduced (3.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
        }

        void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown, int, int, int, int, juce::ComboBox&) override
        {
            const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (1.0f);
            g.setColour (isButtonDown ? colours::raised.brighter (0.05f) : colours::raised);
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (colours::stroke.brighter (0.15f));
            g.drawRoundedRectangle (r, 7.0f, 1.0f);
            juce::Path arrow;
            const float ax = (float) width - 14.0f, ay = (float) height * 0.5f;
            arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
            g.setColour (colours::accent);
            g.fillPath (arrow);
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (10, 1, box.getWidth() - 28, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
            label.setColour (juce::Label::textColourId, colours::accent);
            label.setJustificationType (juce::Justification::centredLeft);
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return monoFont (14.0f); }
        juce::Font getPopupMenuFont() override                { return uiFont (14.0f, false); }

        void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
        {
            g.fillAll (colours::raised);
            g.setColour (colours::stroke.brighter (0.2f));
            g.drawRect (0, 0, width, height, 1);
        }
    };

    //==========================================================================
    inline void panelBox (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (colours::stroke.withAlpha (0.8f));
        g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);
        if (title.isNotEmpty())
        {
            g.setColour (colours::muted);
            g.setFont (uiFont (11.5f));
            g.drawText (title, juce::Rectangle<float> (r.getX() + 18.0f, r.getY() + 12.0f, r.getWidth() - 36.0f, 16.0f),
                        juce::Justification::centredLeft, false);
        }
    }

    /** Header bar with mark, title and version (PhaseXpert layout). */
    template <typename DrawMark>
    void drawHeader (juce::Graphics& g, int width, const juce::String& title, DrawMark&& drawMark)
    {
        g.setColour (colours::panel);
        g.fillRect (0, 0, width, 64);
        g.setColour (colours::stroke);
        g.drawHorizontalLine (64, 0.0f, (float) width);

        const juce::Point<float> c (40.0f, 32.0f);
        g.setColour (colours::raised);
        g.fillRoundedRectangle (c.x - 20.0f, c.y - 20.0f, 40.0f, 40.0f, 10.0f);
        drawMark (g, juce::Rectangle<float> (c.x - 13.0f, c.y - 11.0f, 26.0f, 22.0f));

        g.setColour (colours::text);
        const auto titleFont = juce::Font (juce::FontOptions (26.0f, juce::Font::bold)).withExtraKerningFactor (-0.01f);
        g.setFont (titleFont);
        g.drawText (title, 72, 14, 220, 36, juce::Justification::centredLeft, false);
        const auto titleWidth = juce::GlyphArrangement::getStringWidth (titleFont, title);
        g.setColour (colours::accent);
        g.setFont (monoFont (13.0f));
        g.drawText (juce::String ("v") + JucePlugin_VersionString,
                    juce::roundToInt (72.0f + titleWidth + 8.0f), 16, 60, 36, juce::Justification::centredLeft, false);
    }

    //==========================================================================
    /** Horizontal segmented peak meter with hold and dB readout (PhaseXpert header meter). */
    class LevelMeter final : public juce::Component
    {
    public:
        explicit LevelMeter (juce::String name) : title (std::move (name)) { setOpaque (true); }

        void pushPeak (float linearPeak)
        {
            const float db = linearPeak > 1.0e-5f ? 20.0f * std::log10 (linearPeak) : -80.0f;
            levelDb = juce::jmax (db, levelDb - 1.6f);
            if (db >= holdDb) { holdDb = db; holdFrames = 45; }
            else if (--holdFrames <= 0) holdDb = juce::jmax (levelDb, holdDb - 1.0f);
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.fillAll (colours::panel);
            g.setFont (uiFont (11.0f));
            g.setColour (colours::muted);
            g.drawText (title, b.removeFromLeft (40.0f), juce::Justification::centredLeft, false);
            auto readout = b.removeFromRight (50.0f);
            g.setFont (monoFont (13.0f));
            g.setColour (holdDb > -0.5f ? colours::hot : colours::text);
            g.drawText (holdDb <= -79.0f ? "-inf" : juce::String (holdDb, 1), readout, juce::Justification::centredRight, false);

            auto bar = b.reduced (0.0f, 8.0f).withTrimmedRight (8.0f);
            constexpr int segments = 24;
            const float gap = 2.0f;
            const float w = (bar.getWidth() - gap * (segments - 1)) / (float) segments;
            for (int i = 0; i < segments; ++i)
            {
                const float segDb = -48.0f + 48.0f * (float) (i + 1) / (float) segments;
                const auto colour = segDb > -1.5f ? colours::hot : segDb > -9.0f ? colours::warm : colours::accent;
                const bool on = levelDb >= segDb - 48.0f / segments;
                const bool hold = std::abs (holdDb - segDb) < 48.0f / segments * 0.5f;
                g.setColour (on || hold ? colour : colours::raised.brighter (0.06f));
                g.fillRoundedRectangle (bar.getX() + (float) i * (w + gap), bar.getY(), w, bar.getHeight(), 1.5f);
            }
        }

    private:
        juce::String title;
        float levelDb = -80.0f, holdDb = -80.0f;
        int holdFrames = 0;
    };

    /** Vertical segmented meter for band panels. */
    class VMeter final : public juce::Component
    {
    public:
        VMeter() { setInterceptsMouseClicks (false, false); }

        void pushPeak (float linearPeak)
        {
            const float db = linearPeak > 1.0e-5f ? 20.0f * std::log10 (linearPeak) : -80.0f;
            const float next = juce::jmax (db, levelDb - 1.6f);
            if (std::abs (next - levelDb) > 0.05f || next > -79.0f)
            {
                levelDb = next;
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (colours::screen);
            g.fillRoundedRectangle (b, 3.0f);
            b = b.reduced (2.0f);
            constexpr int segments = 22;
            const float gap = 2.0f;
            const float h = (b.getHeight() - gap * (segments - 1)) / (float) segments;
            for (int i = 0; i < segments; ++i)
            {
                const float segDb = -54.0f + 54.0f * (float) (i + 1) / (float) segments;
                const auto colour = segDb > -1.5f ? colours::hot : segDb > -9.0f ? colours::warm : colours::accent;
                g.setColour (levelDb >= segDb - 54.0f / segments ? colour : colours::segmentOff);
                g.fillRoundedRectangle (b.getX(), b.getBottom() - (float) (i + 1) * h - (float) i * gap, b.getWidth(), h, 1.0f);
            }
        }

    private:
        float levelDb = -80.0f;
    };

    //==========================================================================
    /** Row of keys bound to a choice parameter (one lit at a time). */
    class ChoiceButtons final : public juce::Component
    {
    public:
        ChoiceButtons (juce::AudioProcessorValueTreeState& vts, const juce::String& paramId, bool smallText = true)
            : attachment (*vts.getParameter (paramId), [this] (float v) { setIndex (juce::roundToInt (v)); }, nullptr)
        {
            auto* choice = dynamic_cast<juce::AudioParameterChoice*> (vts.getParameter (paramId));
            jassert (choice != nullptr);
            for (int i = 0; i < choice->choices.size(); ++i)
            {
                auto* b = buttons.add (new juce::TextButton (choice->choices[i]));
                b->getProperties().set ("small", smallText);
                b->onClick = [this, i] { attachment.setValueAsCompleteGesture ((float) i); };
                addAndMakeVisible (b);
            }
            attachment.sendInitialUpdate();
        }

        void setButtonTooltip (int i, const juce::String& tip) { if (auto* b = buttons[i]) b->setTooltip (tip); }
        int getIndex() const noexcept { return index; }

        void resized() override
        {
            const int n = buttons.size();
            const float w = (float) getWidth() / (float) juce::jmax (1, n);
            for (int i = 0; i < n; ++i)
                buttons[i]->setBounds (juce::roundToInt ((float) i * w), 0, juce::roundToInt (w), getHeight());
        }

    private:
        void setIndex (int i)
        {
            index = i;
            for (int k = 0; k < buttons.size(); ++k)
                buttons[k]->setToggleState (k == i, juce::dontSendNotification);
        }

        juce::ParameterAttachment attachment;
        juce::OwnedArray<juce::TextButton> buttons;
        int index = 0;
    };

    //==========================================================================
    /** S / M / B keys of a band. */
    class BandKeys final : public juce::Component
    {
    public:
        BandKeys (juce::AudioProcessorValueTreeState& vts, int band)
        {
            const struct { juce::TextButton* b; const char* id; juce::Colour c; const char* tip; } keys[] {
                { &solo,   "solo",   colours::warm, "Solo this band" },
                { &mute,   "mute",   colours::hot,  "Mute this band" },
                { &bypass, "bypass", colours::text, "Bypass the processing of this band" } };
            for (auto& k : keys)
            {
                k.b->setClickingTogglesState (true);
                k.b->getProperties().set ("small", true);
                k.b->getProperties().set ("accent", k.c.toString());
                k.b->setTooltip (k.tip);
                addAndMakeVisible (*k.b);
                attachments.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (vts, xpert::bandId (k.id, band), *k.b));
            }
        }

        void resized() override
        {
            const int w = getWidth() / 3;
            solo.setBounds (0, 0, w, getHeight());
            mute.setBounds (w, 0, w, getHeight());
            bypass.setBounds (2 * w, 0, getWidth() - 2 * w, getHeight());
        }

    private:
        juce::TextButton solo { "S" }, mute { "M" }, bypass { "B" };
        juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> attachments;
    };

    //==========================================================================
    /** Knob: PhaseXpert rotary bound to a parameter. */
    inline void setupKnob (juce::Component& owner, juce::Slider& s, const juce::String& name, const juce::String& tip,
                           bool compact, bool bipolar = false)
    {
        s.setName (name);
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        s.setMouseDragSensitivity (compact ? 180 : 220);
        s.setVelocityModeParameters (1.0, 1, 0.0, false, juce::ModifierKeys::shiftModifier);
        s.getProperties().set ("compact", compact);
        s.getProperties().set ("bipolar", bipolar);
        s.setTooltip (tip);
        owner.addAndMakeVisible (s);
    }

    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

        void attach (juce::Component& owner, juce::AudioProcessorValueTreeState& vts, const juce::String& id,
                     const juce::String& name, const juce::String& tip, bool compact, bool bipolar = false)
        {
            setupKnob (owner, slider, name, tip, compact, bipolar);
            attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (vts, id, slider);
            if (auto* p = vts.getParameter (id))
                slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        }
    };

    //==========================================================================
    /** Preset selector: < [ combo ] >, factory presets by category, user presets, save. */
    class PresetBar final : public juce::Component
    {
    public:
        explicit PresetBar (xpert::PresetManager& pm) : presets (pm)
        {
            for (auto* b : { &prevButton, &nextButton })
            {
                b->getProperties().set ("small", true);
                addAndMakeVisible (*b);
            }
            prevButton.setTooltip ("Previous preset");
            nextButton.setTooltip ("Next preset");
            prevButton.onClick = [this] { step (-1); };
            nextButton.onClick = [this] { step (1); };

            box.setTooltip ("Factory and user presets. Choose \"Save preset...\" to store your own.");
            box.onChange = [this] { boxChanged(); };
            addAndMakeVisible (box);

            nameEditor.setFont (monoFont (14.0f));
            nameEditor.setJustification (juce::Justification::centredLeft);
            nameEditor.setIndents (10, 0);
            nameEditor.setTextToShowWhenEmpty ("preset name, Enter to save", colours::muted);
            nameEditor.onReturnKey = [this] { finishSave (true); };
            nameEditor.onEscapeKey = [this] { finishSave (false); };
            nameEditor.onFocusLost = [this] { finishSave (false); };
            addChildComponent (nameEditor);
            rebuild();
        }

        void rebuild()
        {
            userNames = presets.getUserPresetNames();
            box.clear (juce::dontSendNotification);
            juce::String category;
            for (int i = 0; i < presets.getNumFactory(); ++i)
            {
                const auto& p = presets.getFactory (i);
                if (p.category != category)
                {
                    category = p.category;
                    box.addSectionHeading (category.toUpperCase());
                }
                box.addItem (p.name, i + 1);
            }
            if (! userNames.isEmpty())
            {
                box.addSectionHeading ("USER");
                for (int j = 0; j < userNames.size(); ++j)
                    box.addItem (userNames[j], userBase + j);
            }
            box.addSeparator();
            box.addItem ("Save preset...", saveId);
            box.addItem ("Open user preset folder", folderId);
            showCurrent();
        }

        /** Call from the editor timer: follows host program changes. */
        void refresh()
        {
            if (presets.getVersion() != shownVersion)
                showCurrent();
        }

        void resized() override
        {
            auto r = getLocalBounds();
            prevButton.setBounds (r.removeFromLeft (34));
            nextButton.setBounds (r.removeFromRight (34));
            r.reduce (4, 3);
            box.setBounds (r);
            nameEditor.setBounds (r);
        }

    private:
        void showCurrent()
        {
            shownVersion = presets.getVersion();
            const auto name = presets.getCurrentName();
            const int factoryIndex = presets.getCurrentFactoryIndex();
            if (factoryIndex >= 0 && factoryIndex < presets.getNumFactory())
                box.setSelectedId (factoryIndex + 1, juce::dontSendNotification);
            else if (userNames.contains (name))
                box.setSelectedId (userBase + userNames.indexOf (name), juce::dontSendNotification);
            else
                box.setText (name, juce::dontSendNotification);
        }

        void step (int delta)
        {
            const int total = presets.getNumFactory() + userNames.size();
            if (total == 0) return;
            int pos = presets.getCurrentFactoryIndex();
            if (pos < 0)
            {
                const int u = userNames.indexOf (presets.getCurrentName());
                pos = u >= 0 ? presets.getNumFactory() + u : 0;
            }
            load ((pos + delta + total) % total);
        }

        void load (int combined)
        {
            if (combined < presets.getNumFactory()) presets.loadFactory (combined);
            else presets.loadUser (userNames[combined - presets.getNumFactory()]);
            showCurrent();
        }

        void boxChanged()
        {
            const int id = box.getSelectedId();
            if (id == saveId)
            {
                showCurrent();
                nameEditor.setText (presets.getCurrentName(), false);
                box.setVisible (false);
                nameEditor.setVisible (true);
                nameEditor.grabKeyboardFocus();
                nameEditor.selectAll();
            }
            else if (id == folderId)
            {
                showCurrent();
                auto folder = presets.getUserFolder();
                folder.createDirectory();
                folder.startAsProcess();
            }
            else if (id >= userBase)
                load (presets.getNumFactory() + id - userBase);
            else if (id > 0)
                load (id - 1);
        }

        void finishSave (bool commit)
        {
            if (! nameEditor.isVisible()) return;
            const auto name = nameEditor.getText().trim();
            nameEditor.setVisible (false);
            box.setVisible (true);
            if (commit && name.isNotEmpty())
                presets.saveUser (name);
            rebuild();
        }

        static constexpr int userBase = 1001, saveId = 9001, folderId = 9002;
        xpert::PresetManager& presets;
        juce::TextButton prevButton { "<" }, nextButton { ">" };
        juce::ComboBox box;
        juce::TextEditor nameEditor;
        juce::StringArray userNames;
        int shownVersion = -1;
    };

    //==========================================================================
    /** Output spectrum with the four bands and draggable crossover lines. */
    class CrossoverView final : public juce::Component
    {
    public:
        CrossoverView (xpert::MultibandProcessorBase& p) : processor (p)
        {
            setOpaque (true);
            auto& vts = processor.getValueTreeState();
            for (int i = 0; i < 3; ++i)
            {
                params[(size_t) i] = vts.getParameter ("xover" + juce::String (i + 1));
                values[(size_t) i] = vts.getRawParameterValue ("xover" + juce::String (i + 1));
            }
            spectrum.fill (-120.0f);
        }

        void setBandInfo (int band, bool audible, const juce::String& badge)
        {
            bandAudible[(size_t) band] = audible;
            badges[(size_t) band] = badge;
        }

        /** Pull analyser samples, run the FFT, repaint. Call ~30 times per second. */
        void refresh()
        {
            float tmp[1024];
            int n;
            while ((n = processor.getSpectrumFifo().pull (tmp, 1024)) > 0)
                for (int i = 0; i < n; ++i)
                {
                    ring[(size_t) ringPos] = tmp[i];
                    ringPos = (ringPos + 1) % fftSize;
                }

            for (int i = 0; i < fftSize; ++i)
                fftData[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)];
            std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
            window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
            fft.performFrequencyOnlyForwardTransform (fftData.data());
            const float scale = 4.0f / (float) fftSize;   // Hann: full-scale sine reads 0 dB
            for (int k = 0; k <= fftSize / 2; ++k)
            {
                const float db = juce::Decibels::gainToDecibels (fftData[(size_t) k] * scale, -120.0f);
                auto& s = spectrum[(size_t) k];
                s += (db - s) * (db > s ? 0.35f : 0.12f);
            }
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            g.fillAll (colours::panel);
            g.setColour (colours::screen);
            g.fillRoundedRectangle (b.reduced (0.5f), 9.0f);
            g.setColour (colours::stroke);
            g.drawRoundedRectangle (b.reduced (0.5f), 9.0f, 1.0f);

            const auto plot = plotArea();
            const auto f = freqs();

            // Band regions.
            for (int band = 0; band < 4; ++band)
            {
                const float x0 = band == 0 ? plot.getX() : xForFreq (f[(size_t) band - 1]);
                const float x1 = band == 3 ? plot.getRight() : xForFreq (f[(size_t) band]);
                const auto region = juce::Rectangle<float> (x0, plot.getY(), x1 - x0, plot.getHeight());
                const auto c = colours::band (band);
                g.setColour (bandAudible[(size_t) band] ? c.withAlpha (0.055f) : juce::Colours::black.withAlpha (0.45f));
                g.fillRect (region);
                g.setColour (bandAudible[(size_t) band] ? c : colours::muted);
                g.setFont (monoFont (12.0f));
                g.drawText (juce::String (band + 1), region.withHeight (18.0f).translated (0.0f, -20.0f), juce::Justification::centred, false);
                if (badges[(size_t) band].isNotEmpty() && region.getWidth() > 46.0f)
                {
                    g.setFont (monoFont (10.5f));
                    g.setColour (colours::text.withAlpha (bandAudible[(size_t) band] ? 0.7f : 0.3f));
                    g.drawFittedText (badges[(size_t) band], region.withHeight (16.0f).translated (0.0f, 4.0f).toNearestInt(),
                                      juce::Justification::centred, 1, 0.7f);
                }
            }

            // Grid.
            g.setFont (monoFont (10.0f));
            for (float db = 0.0f; db >= -72.0f; db -= 12.0f)
            {
                const float y = yForDb (db);
                g.setColour (colours::stroke.withAlpha (db == 0.0f ? 0.9f : 0.45f));
                g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
                g.setColour (colours::muted.withAlpha (0.8f));
                g.drawText (juce::String ((int) db), juce::Rectangle<float> (b.getX() + 4.0f, y - 7.0f, 30.0f, 14.0f), juce::Justification::centredRight, false);
            }
            for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
            {
                const float x = xForFreq (hz);
                g.setColour (colours::stroke.withAlpha (0.45f));
                g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
                g.setColour (colours::muted.withAlpha (0.8f));
                g.drawText (hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "k" : juce::String ((int) hz),
                            juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 3.0f, 40.0f, 12.0f), juce::Justification::centred, false);
            }

            // Spectrum (+3 dB/oct tilt around 1 kHz so a mix reads roughly flat).
            const double sr = processor.getCurrentSampleRate();
            // Power average per pixel column, then light ~1/24-octave smoothing: harmonic peaks stay, their tips are rounded.
            const int cols = juce::jmax (2, (int) (plot.getWidth() / 2.0f));
            const float colW = plot.getWidth() / (float) (cols - 1);
            std::vector<float> dbs ((size_t) cols);
            for (int i = 0; i < cols; ++i)
            {
                const float x = plot.getX() + (float) i * colW;
                const float f0 = freqForX (x - colW * 0.5f), f1 = freqForX (x + colW * 0.5f);
                const float b0 = (float) (f0 * fftSize / sr), b1 = (float) (f1 * fftSize / sr);
                float power = 0.0f;
                if (b1 - b0 < 1.0f)
                {
                    const float bc = juce::jlimit (0.0f, (float) (fftSize / 2 - 1), 0.5f * (b0 + b1));
                    const int k = (int) bc;
                    const float t = bc - (float) k;
                    power = juce::Decibels::decibelsToGain (spectrum[(size_t) k] + (spectrum[(size_t) k + 1] - spectrum[(size_t) k]) * t);
                    power *= power;
                }
                else
                {
                    int num = 0;
                    for (int k = juce::jmax (0, (int) b0); k <= juce::jmin (fftSize / 2, (int) b1); ++k, ++num)
                    {
                        const float g = juce::Decibels::decibelsToGain (spectrum[(size_t) k]);
                        power += g * g;
                    }
                    power /= (float) juce::jmax (1, num);
                }
                dbs[(size_t) i] = 10.0f * std::log10 (power + 1.0e-14f)
                                + 3.0f * std::log2 (juce::jmax (20.0f, freqForX (x)) / 1000.0f);   // +3 dB/oct tilt around 1 kHz
            }
            const int radius = juce::jmax (1, juce::roundToInt (plot.getWidth() / 240.0f / colW));   // ~1/24 octave
            for (int pass = 0; pass < 2; ++pass)
            {
                const auto src = dbs;
                for (int i = 0; i < cols; ++i)
                {
                    float sum = 0.0f; int num = 0;
                    for (int j = juce::jmax (0, i - radius); j <= juce::jmin (cols - 1, i + radius); ++j) { sum += src[(size_t) j]; ++num; }
                    dbs[(size_t) i] = sum / (float) num;
                }
            }
            juce::Path line;
            for (int i = 0; i < cols; ++i)
            {
                const juce::Point<float> pt (plot.getX() + (float) i * colW, juce::jlimit (plot.getY(), plot.getBottom(), yForDb (dbs[(size_t) i])));
                if (i == 0) line.startNewSubPath (pt); else line.lineTo (pt);
            }
            juce::Path fill (line);
            fill.lineTo (plot.getRight(), plot.getBottom());
            fill.lineTo (plot.getX(), plot.getBottom());
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (colours::accent.withAlpha (0.20f), 0.0f, plot.getY(),
                                                     colours::accent.withAlpha (0.01f), 0.0f, plot.getBottom(), false));
            g.fillPath (fill);
            g.setColour (colours::accent.withAlpha (0.16f));
            g.strokePath (line, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (colours::accent);
            g.strokePath (line, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Crossover lines with handles.
            for (int i = 0; i < 3; ++i)
            {
                const float x = xForFreq (f[(size_t) i]);
                const bool active = i == dragIndex || i == hoverIndex;
                g.setColour (colours::text.withAlpha (active ? 0.95f : 0.55f));
                g.drawLine (x, plot.getY(), x, plot.getBottom(), active ? 2.0f : 1.2f);
                const auto label = xpert::hzText (f[(size_t) i], 0);
                g.setFont (monoFont (11.0f));
                const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 14.0f;
                auto pill = juce::Rectangle<float> (x - w * 0.5f, plot.getBottom() - 22.0f, w, 18.0f);
                pill = pill.withX (juce::jlimit (plot.getX(), plot.getRight() - w, pill.getX()));
                g.setColour (active ? colours::accent : colours::raised);
                g.fillRoundedRectangle (pill, 9.0f);
                g.setColour (active ? colours::background : colours::text);
                g.drawText (label, pill, juce::Justification::centred, false);
                g.setColour (active ? colours::accent : colours::text);
                g.fillEllipse (x - 4.5f, plot.getY() + 4.0f, 9.0f, 9.0f);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = lineAt (e.position);
            if (h != hoverIndex) { hoverIndex = h; repaint(); }
            setMouseCursor (h >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        }

        void mouseExit (const juce::MouseEvent&) override { hoverIndex = -1; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragIndex = lineAt (e.position);
            if (dragIndex >= 0)
                params[(size_t) dragIndex]->beginChangeGesture();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragIndex < 0) return;
            const auto f = freqs();
            const float lo = dragIndex == 0 ? 20.0f : f[(size_t) dragIndex - 1] * 1.26f;
            const float hi = dragIndex == 2 ? 20000.0f : f[(size_t) dragIndex + 1] / 1.26f;
            const float hz = juce::jlimit (lo, hi, freqForX (e.position.x));
            auto* p = params[(size_t) dragIndex];
            p->setValueNotifyingHost (p->convertTo0to1 (hz));
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragIndex >= 0)
                params[(size_t) dragIndex]->endChangeGesture();
            dragIndex = -1;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int i = lineAt (e.position);
            if (i < 0) return;
            auto* p = params[(size_t) i];
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }

    private:
        juce::Rectangle<float> plotArea() const
        {
            return getLocalBounds().toFloat().withTrimmedLeft (40.0f).withTrimmedRight (14.0f)
                                             .withTrimmedTop (26.0f).withTrimmedBottom (20.0f);
        }

        float xForFreq (float hz) const
        {
            const auto p = plotArea();
            return p.getX() + p.getWidth() * std::log (juce::jmax (20.0f, hz) / 20.0f) / std::log (1000.0f);
        }

        float freqForX (float x) const
        {
            const auto p = plotArea();
            return 20.0f * std::pow (1000.0f, (x - p.getX()) / p.getWidth());
        }

        float yForDb (float db) const
        {
            const auto p = plotArea();
            return p.getY() + p.getHeight() * (6.0f - db) / 90.0f;   // +6 .. -84 dB
        }

        std::array<float, 3> freqs() const
        {
            std::array<float, 3> f { values[0]->load(), values[1]->load(), values[2]->load() };
            xpert::Crossover4::constrain (f, juce::jmax (44100.0, processor.getCurrentSampleRate()));
            return f;
        }

        int lineAt (juce::Point<float> pos) const
        {
            const auto f = freqs();
            int best = -1;
            float bestDist = 8.0f;
            for (int i = 0; i < 3; ++i)
            {
                const float d = std::abs (xForFreq (f[(size_t) i]) - pos.x);
                if (d < bestDist) { bestDist = d; best = i; }
            }
            return best;
        }

        static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
        xpert::MultibandProcessorBase& processor;
        std::array<juce::RangedAudioParameter*, 3> params {};
        std::array<std::atomic<float>*, 3> values {};
        juce::dsp::FFT fft { fftOrder };
        juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
        std::array<float, fftSize> ring {};
        std::array<float, fftSize * 2> fftData {};
        std::array<float, fftSize / 2 + 1> spectrum {};
        int ringPos = 0;
        std::array<bool, 4> bandAudible { true, true, true, true };
        std::array<juce::String, 4> badges;
        int dragIndex = -1, hoverIndex = -1;
    };

    //==========================================================================
    /** Editor wrapper: fixed design size, scaled with a locked aspect ratio (60-160 %). */
    template <typename Panel, typename Processor>
    class ScaledEditor : public juce::AudioProcessorEditor
    {
    public:
        explicit ScaledEditor (Processor& p) : juce::AudioProcessorEditor (&p), processor (p), panel (p)
        {
            const auto scale = juce::jlimit (0.6f, 1.6f, processor.getEditorScale());
            panel.setLookAndFeel (&lookAndFeel);
            addAndMakeVisible (panel);
            constexpr auto w = Panel::designWidth, h = Panel::designHeight;
            setResizable (true, true);
            setResizeLimits (juce::roundToInt (w * 0.6), juce::roundToInt (h * 0.6), juce::roundToInt (w * 1.6), juce::roundToInt (h * 1.6));
            if (auto* c = getConstrainer())
                c->setFixedAspectRatio ((double) w / (double) h);
            setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
        }

        ~ScaledEditor() override { panel.setLookAndFeel (nullptr); }

        void resized() override
        {
            const auto scale = (float) getWidth() / (float) Panel::designWidth;
            panel.setTransform (juce::AffineTransform::scale (scale));
            panel.setBounds (0, 0, Panel::designWidth, Panel::designHeight);
            processor.setEditorScale (scale);
        }

    private:
        Processor& processor;
        LookAndFeel lookAndFeel;
        Panel panel;
    };
}
