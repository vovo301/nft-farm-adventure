#pragma once
// WaxXpert look: neon-green glass panels, 3D knobs, drag-to-modulate.
#include <JuceHeader.h>
#include "PluginProcessor.h"

namespace wui
{
    namespace col
    {
        const juce::Colour bg0      { 0xff020605 };
        const juce::Colour bg1      { 0xff06100d };
        const juce::Colour glass    { 0xff0a1512 };
        const juce::Colour edge     { 0xff16302a };
        const juce::Colour track    { 0xff13241f };
        const juce::Colour text     { 0xffe4fff2 };
        const juce::Colour muted    { 0xff5d7a70 };
        const juce::Colour neon     { 0xff2bff8a };
        const juce::Colour neonDeep { 0xff0a9e52 };
        const juce::Colour cyan     { 0xff38e1ff };
        const juce::Colour magenta  { 0xffff4fd8 };
        const juce::Colour lime     { 0xffffd84a };   // "other" sources: velocity, note, wheel...
        const juce::Colour hot      { 0xffff4a3a };
    }

    inline juce::Font font (float size, bool bold = true, float kerning = 0.08f)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (kerning);
    }
    inline juce::Font mono (float size)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold));
    }

    inline juce::Colour sourceColour (int src)
    {
        if (src >= wax::SEnv1 && src <= wax::SEnv4) return juce::Colour (0xffff8f3a);
        if (src >= wax::SLfo1 && src <= wax::SLfo4) return col::cyan;
        if (src >= wax::SMac1 && src <= wax::SMac4) return col::magenta;
        return col::lime;
    }

    inline juce::String sourceShort (int src)
    {
        static const char* n[] { "-", "ENV 1", "ENV 2", "ENV 3", "ENV 4", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "VEL", "NOTE",
                                 "WHEEL", "AT", "BEND", "MACRO 1", "MACRO 2", "MACRO 3", "MACRO 4", "RAND" };
        return n[juce::jlimit (0, wax::srcCount - 1, src)];
    }

    /** Which matrix destination a knob drives, and how one unit of modulation maps onto the knob's travel. */
    struct DstMap { int dst = -1; float scale = 1.0f; };
    inline DstMap dstForParam (const juce::String& id)
    {
        using namespace wax;
        for (int o = 0; o < 2; ++o)
        {
            const juce::String p = o == 0 ? "a" : "b";
            const int d0 = o == 0 ? DOscA : DOscB;
            if (id == p + "Level")  return { d0 + DLevel, 1 };
            if (id == p + "Pan")    return { d0 + DPan, 1 };
            if (id == p + "Semi")   return { d0 + DPitch, 2 };
            if (id == p + "Pos")    return { d0 + DPos, 1 };
            if (id == p + "Warp")   return { d0 + DWarp, 1 };
            if (id == p + "Detune") return { d0 + DDetune, 1 };
            if (id == p + "Blend")  return { d0 + DBlend, 1 };
            if (id == p + "Width")  return { d0 + DWidth, 1 };
        }
        static const std::pair<const char*, int> table[] {
            { "subLevel", DSubLevel }, { "noiseLevel", DNoiseLevel }, { "noiseColor", DNoiseColor },
            { "f1Cut", DF1Cut }, { "f1Res", DF1Res }, { "f1Drive", DF1Drive }, { "f1Mix", DF1Mix },
            { "f2Cut", DF2Cut }, { "f2Res", DF2Res }, { "f2Drive", DF2Drive }, { "f2Mix", DF2Mix },
            { "hypMix", DHypMix }, { "dstDrive", DDstDrive }, { "dstMix", DDstMix }, { "flgMix", DFlgMix }, { "phsMix", DPhsMix },
            { "choMix", DChoMix }, { "dlyMix", DDlyMix }, { "dlyFb", DDlyFb }, { "revMix", DRevMix }, { "revSize", DRevSize },
            { "cmpDepth", DCmpDepth } };
        for (auto& [k, d] : table)
            if (id == k) return { d, 1 };
        for (int l = 0; l < numLfos; ++l)
            if (id == "l" + juce::String (l + 1) + "Rate") return { DLfo1Rate + l, 0.5f };
        return {};
    }

    //==========================================================================
    namespace mod
    {
        inline float value (juce::AudioProcessorValueTreeState& s, const juce::String& id) { return s.getRawParameterValue (id)->load(); }
        inline void set (juce::AudioProcessorValueTreeState& s, const juce::String& id, float plain)
        {
            if (auto* p = s.getParameter (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 (plain));
                p->endChangeGesture();
            }
        }
        inline juce::String slotId (int slot, const char* field) { return "m" + juce::String (slot + 1) + field; }

        /** Adds src -> dst (25 %) in the first free matrix row. Returns the row or -1. */
        inline int add (juce::AudioProcessorValueTreeState& s, int src, int dst)
        {
            for (int i = 0; i < wax::numSlots; ++i)
                if ((int) value (s, slotId (i, "Src")) == src && (int) value (s, slotId (i, "Dst")) == dst) return i;
            for (int i = 0; i < wax::numSlots; ++i)
                if ((int) value (s, slotId (i, "Src")) == wax::SNone || (int) value (s, slotId (i, "Dst")) == wax::DNone)
                {
                    set (s, slotId (i, "Src"), (float) src);
                    set (s, slotId (i, "Dst"), (float) dst);
                    set (s, slotId (i, "Via"), 0.0f);
                    set (s, slotId (i, "Amt"), 25.0f);
                    return i;
                }
            return -1;
        }

        inline void clear (juce::AudioProcessorValueTreeState& s, int slot)
        {
            set (s, slotId (slot, "Src"), 0.0f);
            set (s, slotId (slot, "Via"), 0.0f);
            set (s, slotId (slot, "Dst"), 0.0f);
            set (s, slotId (slot, "Amt"), 0.0f);
        }

        struct Route { int slot, src; float amt; };
        inline std::vector<Route> routesTo (juce::AudioProcessorValueTreeState& s, int dst)
        {
            std::vector<Route> r;
            if (dst < 0) return r;
            for (int i = 0; i < wax::numSlots; ++i)
            {
                const int src = (int) value (s, slotId (i, "Src"));
                if (src != wax::SNone && (int) value (s, slotId (i, "Dst")) == dst)
                    r.push_back ({ i, src, value (s, slotId (i, "Amt")) * 0.01f });
            }
            return r;
        }
    }

    //==========================================================================
    class Look final : public juce::LookAndFeel_V4
    {
    public:
        Look()
        {
            setColour (juce::ComboBox::textColourId, col::neon);
            setColour (juce::PopupMenu::backgroundColourId, col::bg1);
            setColour (juce::PopupMenu::textColourId, col::text);
            setColour (juce::PopupMenu::headerTextColourId, col::muted);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, col::neon.withAlpha (0.9f));
            setColour (juce::PopupMenu::highlightedTextColourId, col::bg0);
            setColour (juce::TooltipWindow::backgroundColourId, col::bg1);
            setColour (juce::TooltipWindow::textColourId, col::text);
            setColour (juce::TooltipWindow::outlineColourId, col::neon.withAlpha (0.4f));
            setColour (juce::Label::textColourId, col::text);
            setColour (juce::TextEditor::backgroundColourId, col::bg1);
            setColour (juce::TextEditor::textColourId, col::neon);
            setColour (juce::TextEditor::outlineColourId, col::neon.withAlpha (0.6f));
            setColour (juce::TextEditor::focusedOutlineColourId, col::neon);
            setColour (juce::TextEditor::highlightColourId, col::neon.withAlpha (0.3f));
            setColour (juce::CaretComponent::caretColourId, col::neon);
        }

        static juce::Colour accentOf (const juce::Component& c)
        {
            const auto v = c.getProperties()["accent"];
            return v.isString() ? juce::Colour::fromString (v.toString()) : col::neon;
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            const auto r = b.getLocalBounds().toFloat().reduced (1.5f);
            const bool lit = b.getToggleState() || (bool) b.getProperties()["led"];
            const auto a = accentOf (b);
            if ((bool) b.getProperties()["tab"])
            {
                if (lit)
                {
                    g.setColour (a.withAlpha (0.10f));
                    g.fillRoundedRectangle (r, 8.0f);
                    g.setColour (a);
                    g.fillRoundedRectangle (r.getX() + r.getWidth() * 0.25f, r.getBottom() - 2.5f, r.getWidth() * 0.5f, 2.5f, 1.25f);
                    g.setColour (a.withAlpha (0.25f));
                    g.fillRoundedRectangle (r.getX() + r.getWidth() * 0.15f, r.getBottom() - 5.0f, r.getWidth() * 0.7f, 5.0f, 2.5f);
                }
                else if (over)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.04f));
                    g.fillRoundedRectangle (r, 8.0f);
                }
                return;
            }
            const float rad = r.getHeight() * 0.5f;
            if (lit)
            {
                g.setColour (a.withAlpha (0.10f));
                g.fillRoundedRectangle (r.expanded (1.5f), rad + 1.5f);
                g.setColour (a.withAlpha (down ? 0.26f : 0.17f));
                g.fillRoundedRectangle (r, rad);
                g.setColour (a.withAlpha (0.9f));
                g.drawRoundedRectangle (r, rad, 1.2f);
            }
            else
            {
                g.setColour (juce::Colours::white.withAlpha (down ? 0.09f : (over ? 0.06f : 0.035f)));
                g.fillRoundedRectangle (r, rad);
                g.setColour (juce::Colours::white.withAlpha (over ? 0.16f : 0.09f));
                g.drawRoundedRectangle (r, rad, 1.0f);
            }
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool) override
        {
            const bool lit = b.getToggleState() || (bool) b.getProperties()["led"];
            const bool tab = (bool) b.getProperties()["tab"];
            g.setFont (font (tab ? 12.5f : ((bool) b.getProperties()["small"] ? 10.0f : 11.5f), true, 0.14f));
            g.setColour ((lit ? accentOf (b) : (over ? col::text : col::muted)).withAlpha (b.isEnabled() ? 1.0f : 0.4f));
            auto r = b.getLocalBounds();
            if ((bool) b.getProperties()["ledDot"])
            {
                auto dot = r.removeFromLeft (r.getHeight()).toFloat().withSizeKeepingCentre (6.0f, 6.0f).translated (4.0f, 0.0f);
                g.fillEllipse (dot);
                if (lit) { g.setColour (accentOf (b).withAlpha (0.35f)); g.fillEllipse (dot.expanded (3.0f)); g.setColour (accentOf (b)); }
            }
            g.drawFittedText (b.getButtonText(), r.reduced (4, 0), juce::Justification::centred, 1, 0.7f);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box) override
        {
            const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (1.0f);
            g.setColour (juce::Colours::white.withAlpha (down ? 0.07f : (box.isMouseOver (true) ? 0.055f : 0.035f)));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (juce::Colours::white.withAlpha (box.isMouseOver (true) ? 0.16f : 0.08f));
            g.drawRoundedRectangle (r, 7.0f, 1.0f);
            juce::Path chevron;
            const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
            chevron.startNewSubPath (cx - 3.5f, cy - 1.5f);
            chevron.lineTo (cx, cy + 2.0f);
            chevron.lineTo (cx + 3.5f, cy - 1.5f);
            g.setColour (col::neon);
            g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (8, 1, box.getWidth() - 24, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
            label.setColour (juce::Label::textColourId, col::neon);
            label.setJustificationType (juce::Justification::centredLeft);
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return mono (12.5f); }
        juce::Font getPopupMenuFont() override                { return font (13.5f, false, 0.02f); }
        juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (11.0f); }

        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
        {
            g.fillAll (col::bg1);
            g.setColour (col::neon.withAlpha (0.25f));
            g.drawRect (0, 0, w, h, 1);
        }
    };

    //==========================================================================
    /** Ring knob bound to a parameter: shows its matrix modulations as outer arcs and,
        while a note plays, a live dot where the modulation has moved it. Drop a
        modulation source chip on it to add a route; right-click to edit routes. */
    class ModKnob final : public juce::Slider, public juce::DragAndDropTarget
    {
    public:
        ModKnob (WaxXpertAudioProcessor& p, const juce::String& paramId, const juce::String& label, bool bipolar, juce::Colour accent = col::neon)
            : proc (p), state (p.getValueTreeState()), id (paramId), map (dstForParam (paramId)), bip (bipolar), colour (accent)
        {
            setName (label);
            setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
            setMouseDragSensitivity (200);
            setVelocityModeParameters (1.0, 1, 0.0, false, juce::ModifierKeys::shiftModifier);
            attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, *this);
            if (auto* prm = state.getParameter (id))
            {
                setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
                setTooltip (prm->getName (64) + (map.dst >= 0 ? "  -  drag a mod source here, right-click for its routes" : ""));
            }
        }

        void refresh()
        {
            if (map.dst < 0) return;
            routes = mod::routesTo (state, map.dst);
            const auto& live = proc.getLive();
            const float lv = live.active.load() ? live.mod[(size_t) map.dst].load() : 0.0f;
            float key = lv * 1000.0f;
            for (auto& r : routes) key += (float) r.src * 3.1f + r.amt * 17.0f + (float) r.slot;
            if (key != lastKey) { lastKey = key; liveMod = lv; repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            const bool small = b.getWidth() < 62.0f;
            auto labelArea = b.removeFromBottom (small ? 12.0f : 14.0f);
            auto valueArea = b.removeFromBottom (small ? 14.0f : 16.0f);
            const float size = juce::jmin (b.getWidth(), b.getHeight());
            const auto c = b.getCentre();
            const float r = size * 0.5f - 5.0f;
            const float a0 = getRotaryParameters().startAngleRadians, a1 = getRotaryParameters().endAngleRadians;
            const float norm = (float) valueToProportionOfLength (getValue());
            auto angleOf = [&] (float n) { return a0 + juce::jlimit (0.0f, 1.0f, n) * (a1 - a0); };
            const bool hot = isMouseOverOrDragging() || dropHover;
            const float thick = small ? 3.0f : 3.6f;

            auto arc = [&] (float rad, float from, float to, juce::Colour cl, float w)
            {
                if (std::abs (to - from) < 0.002f) return;
                juce::Path p;
                p.addCentredArc (c.x, c.y, rad, rad, 0.0f, juce::jmin (from, to), juce::jmax (from, to), true);
                g.setColour (cl);
                g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };

            arc (r, a0, a1, col::track, thick);
            const float from = bip ? (a0 + a1) * 0.5f : a0;
            const float to = angleOf (norm);
            arc (r, from, to, colour.withAlpha (0.18f), thick * 3.2f);
            arc (r, from, to, colour, thick);

            // matrix routes: outer arcs
            float ring = r + (small ? 4.5f : 5.5f);
            for (auto& rt : routes)
            {
                const auto sc = sourceColour (rt.src);
                arc (ring, to, angleOf (norm + rt.amt * map.scale), sc.withAlpha (0.85f), 2.0f);
                ring += 2.8f;
            }
            // live modulated position
            if (std::abs (liveMod) > 1.0e-4f && ! routes.empty())
            {
                const float la = angleOf (norm + liveMod * map.scale);
                const auto sc = sourceColour (routes.front().src);
                const juce::Point<float> d (c.x + std::sin (la) * r, c.y - std::cos (la) * r);
                g.setColour (sc.withAlpha (0.3f));
                g.fillEllipse (d.x - 6.0f, d.y - 6.0f, 12.0f, 12.0f);
                g.setColour (juce::Colours::white);
                g.fillEllipse (d.x - 2.6f, d.y - 2.6f, 5.2f, 5.2f);
            }

            // centre cap: a machined button seen from above (shadow, knurled skirt, domed face, highlight)
            const float cr = r * 0.72f;
            {
                juce::Path cap; cap.addEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f);
                juce::DropShadow (juce::Colours::black.withAlpha (0.85f), juce::roundToInt (cr * 0.7f), { 0, juce::roundToInt (cr * 0.28f) }).drawForPath (g, cap);
            }
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a5a56), c.x, c.y - cr, juce::Colour (0xff07090d), c.x, c.y + cr, false));
            g.fillEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            for (int i = 0; i < 48; ++i)
            {
                const float a = (float) i / 48.0f * juce::MathConstants<float>::twoPi;
                const juce::Point<float> u (std::sin (a), -std::cos (a));
                g.drawLine (c.x + u.x * cr * 0.86f, c.y + u.y * cr * 0.86f, c.x + u.x * cr * 0.99f, c.y + u.y * cr * 0.99f, 0.8f);
            }
            const float fr = cr * 0.80f;
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0c1311), c.x, c.y - fr, juce::Colour (0xff384843), c.x, c.y + fr, false));
            g.fillEllipse (c.x - fr - 1.0f, c.y - fr - 1.0f, fr * 2.0f + 2.0f, fr * 2.0f + 2.0f);
            {
                juce::ColourGradient face (juce::Colour (hot ? 0xff3a4a45 : 0xff2f3c38), c.x - fr * 0.45f, c.y - fr * 0.6f,
                                           juce::Colour (0xff0d1412), c.x + fr * 0.6f, c.y + fr * 0.9f, true);
                g.setGradientFill (face);
                g.fillEllipse (c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f);
            }
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.22f), c.x, c.y - fr, juce::Colours::white.withAlpha (0.0f), c.x, c.y, false));
            g.fillEllipse (c.x - fr * 0.78f, c.y - fr * 0.92f, fr * 1.56f, fr * 1.0f);
            // graduation ticks in the gap between cap and ring
            for (int i = 0; i <= 20; ++i)
            {
                const float n = (float) i / 20.0f, a = angleOf (n);
                const juce::Point<float> u (std::sin (a), -std::cos (a));
                const bool lit = bip ? ((n >= 0.5f && n <= norm + 0.001f) || (n <= 0.5f && n >= norm - 0.001f)) : n <= norm + 0.001f;
                const float r0 = r - thick * 0.5f - (i % 5 == 0 ? 4.2f : 2.6f), r1 = r - thick * 0.5f - 1.0f;
                g.setColour (lit ? colour.withAlpha (0.85f) : juce::Colours::white.withAlpha (i % 5 == 0 ? 0.22f : 0.10f));
                g.drawLine (c.x + u.x * r0, c.y + u.y * r0, c.x + u.x * r1, c.y + u.y * r1, i % 5 == 0 ? 1.1f : 0.8f);
            }
            {   // LED at the end of the value arc
                const juce::Point<float> e (c.x + std::sin (to) * r, c.y - std::cos (to) * r);
                g.setColour (colour.withAlpha (0.28f)); g.fillEllipse (e.x - 5.0f, e.y - 5.0f, 10.0f, 10.0f);
                g.setColour (colour.brighter (0.6f)); g.fillEllipse (e.x - 2.0f, e.y - 2.0f, 4.0f, 4.0f);
            }
            const juce::Point<float> dir (std::sin (to), -std::cos (to));
            const auto p1 = c + dir * (fr * 0.28f), p2 = c + dir * (fr * 0.86f);
            g.setColour (colour.withAlpha (0.35f));
            g.drawLine (p1.x, p1.y, p2.x, p2.y, small ? 4.5f : 5.5f);
            g.setColour (colour.brighter (0.3f));
            g.drawLine (p1.x, p1.y, p2.x, p2.y, small ? 1.8f : 2.2f);
            if (dropHover)
            {
                g.setColour (col::text.withAlpha (0.6f));
                g.drawEllipse (c.x - r - 8.0f, c.y - r - 8.0f, (r + 8.0f) * 2.0f, (r + 8.0f) * 2.0f, 1.2f);
            }

            g.setFont (mono (small ? 10.5f : 11.5f));
            g.setColour (hot ? colour : col::text.withAlpha (0.9f));
            g.drawText (getTextFromValue (getValue()), valueArea, juce::Justification::centred, false);
            g.setFont (font (small ? 8.8f : 9.5f, true, 0.16f));
            g.setColour (col::muted);
            g.drawFittedText (getName().toUpperCase(), labelArea.toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu() && map.dst >= 0) { showRoutes(); return; }
            juce::Slider::mouseDown (e);
        }

        bool isInterestedInDragSource (const SourceDetails& d) override { return map.dst >= 0 && d.description.toString().startsWith ("src:"); }
        void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
        void itemDragExit (const SourceDetails&) override  { dropHover = false; repaint(); }
        void itemDropped (const SourceDetails& d) override
        {
            dropHover = false;
            const int src = d.description.toString().fromFirstOccurrenceOf ("src:", false, false).getIntValue();
            mod::add (state, src, map.dst);
            lastKey = -1.0e9f;
            refresh();
            repaint();
        }

    private:
        void showRoutes()
        {
            juce::PopupMenu m;
            m.addSectionHeader ("MODULATION OF " + getName().toUpperCase());
            if (routes.empty()) m.addItem (-1, "Drag ENV / LFO / MACRO chips onto this knob", false, false);
            for (auto& rt : routes)
            {
                juce::PopupMenu sub;
                for (int a : { 5, 10, 25, 50, 100, -5, -10, -25, -50, -100 })
                    sub.addItem (10000 + rt.slot * 1000 + a + 200, (a > 0 ? "+" : "") + juce::String (a) + " %");
                sub.addSeparator();
                sub.addItem (500 + rt.slot, "Invert");
                sub.addItem (300 + rt.slot, "Remove");
                m.addSubMenu (sourceShort (rt.src) + "   " + juce::String (juce::roundToInt (rt.amt * 100.0f)) + " %", sub);
            }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
            {
                if (r <= 0) return;
                if (r >= 300 && r < 300 + wax::numSlots) mod::clear (state, r - 300);
                else if (r >= 500 && r < 500 + wax::numSlots) mod::set (state, mod::slotId (r - 500, "Amt"), -mod::value (state, mod::slotId (r - 500, "Amt")));
                else if (r >= 10000)
                    mod::set (state, mod::slotId ((r - 10000) / 1000, "Amt"), (float) ((r - 10000) % 1000 - 200));
                lastKey = -1.0e9f;
                refresh();
            });
        }

        WaxXpertAudioProcessor& proc;
        juce::AudioProcessorValueTreeState& state;
        juce::String id;
        DstMap map;
        bool bip, dropHover = false;
        juce::Colour colour;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        std::vector<mod::Route> routes;
        float lastKey = -1.0e9f, liveMod = 0.0f;
    };

    //==========================================================================
    /** Draggable modulation source. */
    class SourceChip final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit SourceChip (int source) : src (source)
        {
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            setTooltip ("Drag " + sourceShort (src) + " onto any knob to modulate it");
        }

        void setSource (int s) { src = s; setTooltip ("Drag " + sourceShort (src) + " onto any knob to modulate it"); repaint(); }

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.0f);
            const auto c = sourceColour (src);
            const float rad = r.getHeight() * 0.5f;
            g.setColour (c.withAlpha (isMouseOver() ? 0.24f : 0.13f));
            g.fillRoundedRectangle (r, rad);
            g.setColour (c.withAlpha (0.85f));
            g.drawRoundedRectangle (r, rad, 1.0f);
            // grip dots
            g.setColour (c);
            const float gx = r.getX() + 8.0f, gy = r.getCentreY();
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 2; ++j)
                    g.fillEllipse (gx + (float) j * 3.6f - 1.1f, gy + (float) (i - 1) * 3.6f - 1.1f, 2.2f, 2.2f);
            g.setFont (font (9.5f, true, 0.14f));
            g.drawText (sourceShort (src), r.withTrimmedLeft (16.0f), juce::Justification::centred, false);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (e.getDistanceFromDragStart() < 4) return;
            if (auto* dc = juce::DragAndDropContainer::findParentDragContainerFor (this))
                if (! dc->isDragAndDropActive())
                    dc->startDragging ("src:" + juce::String (src), this, juce::ScaledImage (createComponentSnapshot (getLocalBounds(), true, 2.0f), 2.0f));
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }

    private:
        int src;
    };

    //==========================================================================
    /** Glass panel with a header (optional ON key) and helpers that create bound controls. */
    class Section : public juce::Component
    {
    public:
        Section (WaxXpertAudioProcessor& p, juce::String t, juce::String onId = {}, juce::Colour accent = col::neon)
            : proc (p), state (p.getValueTreeState()), title (std::move (t)), colour (accent)
        {
            if (onId.isNotEmpty())
            {
                onButton = toggle (onId, "");
                onButton->getProperties().set ("ledDot", true);
                onButton->setTooltip ("Turn this section on or off");
            }
        }

        virtual void refresh()
        {
            for (auto* k : knobs) k->refresh();
            const bool on = onButton == nullptr || onButton->getToggleState();
            if (on != lastOn) { lastOn = on; repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            const bool on = onButton == nullptr || onButton->getToggleState();
            {   // floating glass slab: drop shadow, body, header band, bevel
                juce::Path slab; slab.addRoundedRectangle (r.reduced (1.0f), 12.0f);
                g.setGradientFill (juce::ColourGradient (col::glass.brighter (0.08f), 0, 0, col::glass.darker (0.35f), 0, r.getBottom(), false));
                g.fillPath (slab);
                g.setGradientFill (juce::ColourGradient (colour.withAlpha (on ? 0.07f : 0.02f), 0, 0, colour.withAlpha (0.0f), 0, 40.0f, false));
                g.fillRoundedRectangle (r.withHeight (40.0f).reduced (1.0f, 1.0f), 12.0f);
                g.setGradientFill (juce::ColourGradient (colour.withAlpha (on ? 0.05f : 0.0f), r.getRight(), r.getBottom(), colour.withAlpha (0.0f), r.getRight() - 220.0f, r.getBottom() - 160.0f, true));
                g.fillPath (slab);
                g.setColour (juce::Colours::white.withAlpha (0.06f));          // top bevel
                g.drawLine (14.0f, 1.5f, r.getWidth() - 14.0f, 1.5f, 1.0f);
                g.setColour (juce::Colours::black.withAlpha (0.5f));            // bottom bevel
                g.drawLine (14.0f, r.getBottom() - 1.0f, r.getWidth() - 14.0f, r.getBottom() - 1.0f, 1.0f);
                g.setColour (col::edge.brighter (on ? 0.15f : 0.0f));
                g.strokePath (slab, juce::PathStrokeType (1.0f));
                // dotted divider under the header
                g.setColour (colour.withAlpha (on ? 0.22f : 0.08f));
                for (float x = 14.0f; x < r.getWidth() - 14.0f; x += 4.0f) g.fillRect (x, 38.0f, 1.5f, 1.0f);
                // corner brackets
                g.setColour (colour.withAlpha (on ? 0.55f : 0.15f));
                const float L = 9.0f, m = 5.0f, R = r.getWidth() - m, B = r.getHeight() - m;
                g.drawLine (R - L, m, R, m, 1.2f); g.drawLine (R, m, R, m + L, 1.2f);
                g.drawLine (m, B, m + L, B, 1.2f); g.drawLine (m, B, m, B - L, 1.2f);
                g.drawLine (R - L, B, R, B, 1.2f); g.drawLine (R, B, R, B - L, 1.2f);
                // tiny screws
                for (auto pt : { juce::Point<float> (9.0f, r.getHeight() * 0.5f), juce::Point<float> (r.getWidth() - 9.0f, r.getHeight() * 0.5f) })
                {
                    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillEllipse (pt.x - 2.5f, pt.y - 2.0f, 5.0f, 5.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillEllipse (pt.x - 2.0f, pt.y - 2.5f, 4.0f, 4.0f);
                }
            }
            // accent line on the header
            g.setGradientFill (juce::ColourGradient (colour.withAlpha (on ? 0.9f : 0.15f), 14.0f, 0, colour.withAlpha (0.0f), juce::jmin (r.getWidth(), 260.0f), 0, false));
            g.fillRect (14.0f, 0.0f, juce::jmin (r.getWidth() - 28.0f, 246.0f), 1.6f);
            g.setColour (on ? col::text : col::muted);
            g.setFont (font (11.5f, true, 0.22f));
            g.drawText (title, onButton != nullptr ? 40 : 16, 10, 220, 20, juce::Justification::centredLeft, false);
            paintOverlay (g);
        }

        virtual void paintOverlay (juce::Graphics&) {}

        void placeOn() { if (onButton) onButton->setBounds (10, 9, 24, 22); }

    protected:
        ModKnob* knob (const juce::String& id, const juce::String& label, bool bipolar = false, juce::Colour c = col::neon)
        {
            auto* k = new ModKnob (proc, id, label, bipolar, c);
            owned.add (k); knobs.add (k); addAndMakeVisible (k);
            return k;
        }
        juce::ComboBox* combo (const juce::String& id)
        {
            auto* cb = new juce::ComboBox();
            owned.add (cb);
            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (id)))
                cb->addItemList (choice->choices, 1);
            if (auto* prm = state.getParameter (id)) cb->setTooltip (prm->getName (64));
            addAndMakeVisible (cb);
            combos.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, id, *cb));
            return cb;
        }
        juce::TextButton* toggle (const juce::String& id, const juce::String& text)
        {
            auto* b = new juce::TextButton (text);
            owned.add (b);
            b->setClickingTogglesState (true);
            b->getProperties().set ("small", true);
            b->getProperties().set ("accent", colour.toString());
            if (auto* prm = state.getParameter (id)) b->setTooltip (prm->getName (64));
            addAndMakeVisible (b);
            buttons.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, id, *b));
            return b;
        }
        xui::ChoiceButtons* choice (const juce::String& id)
        {
            auto* c = new xui::ChoiceButtons (state, id);
            owned.add (c);
            addAndMakeVisible (c);
            return c;
        }
        void label (juce::Graphics& g, juce::Component* c, const juce::String& text) const
        {
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));
            g.drawText (text.toUpperCase(), c->getX() + 2, c->getY() - 14, c->getWidth(), 12, juce::Justification::centredLeft, false);
        }
        /** Lays knobs out in a row from x, each w wide. */
        static void row (std::initializer_list<juce::Component*> cs, int x, int y, int w, int h, int gap = 0)
        {
            for (auto* c : cs) { c->setBounds (x, y, w, h); x += w + gap; }
        }

        WaxXpertAudioProcessor& proc;
        juce::AudioProcessorValueTreeState& state;
        juce::String title;
        juce::Colour colour;
        juce::TextButton* onButton = nullptr;
        juce::OwnedArray<juce::Component> owned;
        juce::Array<ModKnob*> knobs;
        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> combos;
        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttons;
        bool lastOn = true;
    };
}
