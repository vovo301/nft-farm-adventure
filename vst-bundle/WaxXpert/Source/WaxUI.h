#pragma once
// WaxXpert look: gunmetal and black panels, neon-green lines, drag-to-modulate.
#include <JuceHeader.h>
#include "PluginProcessor.h"

namespace wui
{
    namespace col
    {
        const juce::Colour bg0      { 0xff040405 };   // black page
        const juce::Colour bg1      { 0xff0b0c0e };   // header, menus
        const juce::Colour glass    { 0xff0b0c0e };
        const juce::Colour edge     { 0xff26292d };   // borders on black
        const juce::Colour track    { 0xff1c2023 };   // knob track inside the well
        const juce::Colour text     { 0xffe6eaed };   // light text on black
        const juce::Colour muted    { 0xff80878e };   // soft text on black
        const juce::Colour silverHi { 0xffd9dde0 };
        const juce::Colour silverLo { 0xff9ca2a8 };
        const juce::Colour ink      { 0xffd4d9dd };   // text on the gunmetal plate
        const juce::Colour inkSoft  { 0xff858c93 };
        const juce::Colour pointer  { 0xff15181b };   // knob pointer on the metal cap
        const juce::Colour neon     { 0xff2bff8a };   // the only accent: every line and curve
        const juce::Colour neonDeep { 0xff0b7a40 };
        const juce::Colour cyan     { 0xff38e1ff };
        const juce::Colour magenta  { 0xffff4fd8 };
        const juce::Colour lime     { 0xffffd84a };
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

    /** Fine grain for the satin aluminium, made once. */
    inline const juce::Image& grainTile()
    {
        static juce::Image img = []
        {
            juce::Image im (juce::Image::ARGB, 160, 160, true);
            juce::Random rnd (4242);
            for (int y = 0; y < im.getHeight(); ++y)
                for (int x = 0; x < im.getWidth(); ++x)
                {
                    const bool light = rnd.nextBool();
                    im.setPixelAt (x, y, (light ? juce::Colours::white : juce::Colours::black).withAlpha (rnd.nextFloat() * 0.10f));
                }
            return im;
        }();
        return img;
    }

    /** Black base with a very fine grain (the page itself). */
    inline void aluminium (juce::Graphics& g, const juce::Path& area, juce::Rectangle<float> r)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff111316), 0, r.getY(), juce::Colour (0xff08090a), 0, r.getBottom(), false));
        g.fillPath (area);   // (the grain overlay was dropped: invisible on black and costly to redraw)
    }

    /** Thin brushed-metal edge: the silver is only a detail. */
    inline void metalEdge (juce::Graphics& g, juce::Rectangle<float> r, float radius)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff767d85), 0, r.getY(), juce::Colour (0xff24282c), 0, r.getBottom(), false));
        g.drawRoundedRectangle (r, radius, 1.0f);
    }

    /** A dark module: graphite body, slightly lighter header strip, metal hairlines. */
    inline void module (juce::Graphics& g, juce::Rectangle<float> r, float radius, float headerH)
    {
        juce::Path body; body.addRoundedRectangle (r, radius);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff181b1f), 0, r.getY(), juce::Colour (0xff121417), 0, r.getBottom(), false));
        g.fillPath (body);
        if (headerH > 0.0f)
        {
            juce::Path head;
            head.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), headerH, radius, radius, true, true, false, false);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff272b31), 0, r.getY(), juce::Colour (0xff1d2025), 0, r.getY() + headerH, false));
            g.fillPath (head);
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawHorizontalLine (juce::roundToInt (r.getY() + headerH), r.getX() + 1.0f, r.getRight() - 1.0f);
            g.setColour (juce::Colour (0xff3a4047));
            g.drawHorizontalLine (juce::roundToInt (r.getY() + headerH) + 1, r.getX() + 1.0f, r.getRight() - 1.0f);
        }
        metalEdge (g, r, radius);
        g.setColour (juce::Colours::white.withAlpha (0.12f));   // light catching the top edge
        g.drawLine (r.getX() + radius, r.getY() + 1.0f, r.getRight() - radius, r.getY() + 1.0f, 1.0f);
    }

    /** A frame around something on the page (keyboard, guide). */
    inline void groove (juce::Graphics& g, juce::Rectangle<float> r, float radius = 7.0f)
    {
        module (g, r, radius, 0.0f);
    }

    /** Free-standing module with a soft shadow (used on the black pages). */
    inline void silverPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius = 10.0f)
    {
        juce::Path slab; slab.addRoundedRectangle (r, radius);
        juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 10, { 0, 3 }).drawForPath (g, slab);
        module (g, r, radius, 30.0f);
    }

    /** The whole page as one faceplate. */
    inline void faceplate (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff111316), 0, r.getY(), juce::Colour (0xff08090a), 0, r.getBottom(), false));
        g.fillRect (r);
    }

    /** Black window cut into the panel: inner shadow at the top, light lip at the bottom. */
    inline void blackWindow (juce::Graphics& g, juce::Rectangle<float> r, float radius = 6.0f, bool grid = true)
    {
        g.setColour (juce::Colour (0xff020303));
        g.fillRoundedRectangle (r, radius);
        if (grid)
        {
            g.setColour (juce::Colour (0xff0e1214));
            for (float x = r.getX() + 24.0f; x < r.getRight() - 2.0f; x += 24.0f) g.drawVerticalLine (juce::roundToInt (x), r.getY() + 2.0f, r.getBottom() - 2.0f);
            for (float y = r.getY() + 24.0f; y < r.getBottom() - 2.0f; y += 24.0f) g.drawHorizontalLine (juce::roundToInt (y), r.getX() + 2.0f, r.getRight() - 2.0f);
        }
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.9f), 0, r.getY(), juce::Colours::black.withAlpha (0.0f), 0, r.getY() + 10.0f, false));
        g.fillRoundedRectangle (r.withHeight (10.0f), radius);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r, radius, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawLine (r.getX() + radius, r.getBottom() + 0.8f, r.getRight() - radius, r.getBottom() + 0.8f, 1.0f);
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
            setColour (juce::ComboBox::textColourId, col::text);
            setColour (juce::PopupMenu::backgroundColourId, col::bg1);
            setColour (juce::PopupMenu::textColourId, col::text);
            setColour (juce::PopupMenu::headerTextColourId, col::muted);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, col::neon.withAlpha (0.85f));
            setColour (juce::PopupMenu::highlightedTextColourId, col::bg0);
            setColour (juce::TooltipWindow::backgroundColourId, col::bg1);
            setColour (juce::TooltipWindow::textColourId, col::text);
            setColour (juce::TooltipWindow::outlineColourId, col::neon.withAlpha (0.4f));
            setColour (juce::Label::textColourId, col::text);
            setColour (juce::TextEditor::backgroundColourId, col::bg1);
            setColour (juce::TextEditor::textColourId, col::text);
            setColour (juce::TextEditor::outlineColourId, col::edge);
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
            if ((bool) b.getProperties()["tab"])   // main page tabs on the black header
            {
                if (lit)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.05f));
                    g.fillRoundedRectangle (r, 6.0f);
                    g.setColour (col::neon);
                    g.fillRect (r.getX() + 10.0f, r.getBottom() - 2.0f, r.getWidth() - 20.0f, 2.0f);
                    g.setColour (col::neon.withAlpha (0.18f));
                    g.fillRect (r.getX() + 6.0f, r.getBottom() - 6.0f, r.getWidth() - 12.0f, 4.0f);
                }
                else if (over)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.04f));
                    g.fillRoundedRectangle (r, 6.0f);
                }
                return;
            }
            // every other button is a black key set into the panel
            const float rad = juce::jmin (6.0f, r.getHeight() * 0.35f);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawRoundedRectangle (r.translated (0.0f, 0.8f), rad, 1.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (down ? 0xff050607 : 0xff0d0f11), 0, r.getY(), juce::Colour (over ? 0xff23272b : 0xff1a1d20), 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, rad);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (r, rad, 1.0f);
            if (lit)
            {
                g.setColour (col::neon.withAlpha (0.10f));
                g.fillRoundedRectangle (r.reduced (1.0f), rad);
                g.setColour (col::neon.withAlpha (0.55f));
                g.fillRect (r.getX() + rad, r.getBottom() - 2.0f, r.getWidth() - rad * 2.0f, 1.2f);
            }
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool) override
        {
            const bool lit = b.getToggleState() || (bool) b.getProperties()["led"];
            const bool tab = (bool) b.getProperties()["tab"];
            g.setFont (font (tab ? 12.5f : ((bool) b.getProperties()["small"] ? 9.8f : 11.0f), true, 0.14f));
            const auto c = lit ? (tab ? col::text : col::neon) : (over ? col::text : col::muted);
            g.setColour (c.withAlpha (b.isEnabled() ? 1.0f : 0.4f));
            auto r = b.getLocalBounds();
            if ((bool) b.getProperties()["ledDot"])
            {
                auto dot = r.removeFromLeft (juce::jmin (r.getHeight(), 24)).toFloat().withSizeKeepingCentre (6.0f, 6.0f).translated (b.getButtonText().isEmpty() ? 0.0f : 3.0f, 0.0f);
                if (b.getButtonText().isEmpty()) dot = b.getLocalBounds().toFloat().withSizeKeepingCentre (6.0f, 6.0f);
                g.setColour (lit ? col::neon : juce::Colour (0xff3b4146));
                g.fillEllipse (dot);
                if (lit) { g.setColour (col::neon.withAlpha (0.35f)); g.fillEllipse (dot.expanded (3.0f)); }
                g.setColour (c);
            }
            if (tab && lit) { g.setColour (col::text); }
            g.drawFittedText (b.getButtonText(), r.reduced (4, 0), juce::Justification::centred, 1, 0.7f);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawRoundedRectangle (r.translated (0.0f, 0.8f), 5.0f, 1.0f);
            g.setColour (juce::Colour (box.isMouseOver (true) ? 0xff0a0c0d : 0xff030404));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
            juce::Path chevron;
            const float cx = (float) w - 12.0f, cy = (float) h * 0.5f;
            chevron.startNewSubPath (cx - 3.5f, cy - 1.5f);
            chevron.lineTo (cx, cy + 2.0f);
            chevron.lineTo (cx + 3.5f, cy - 1.5f);
            g.setColour (col::neon);
            g.strokePath (chevron, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (7, 1, box.getWidth() - 22, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
            label.setColour (juce::Label::textColourId, col::text);
            label.setJustificationType (juce::Justification::centredLeft);
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return mono (12.0f); }
        juce::Font getPopupMenuFont() override                { return font (13.5f, false, 0.02f); }
        juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (11.0f); }

        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
        {
            g.fillAll (col::bg1);
            g.setColour (col::edge);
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
            setRepaintsOnMouseActivity (true);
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

        bool onDark = false;   // sits in a black window (light text) instead of on silver

        void paint (juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            const bool small = b.getWidth() < 62.0f || b.getHeight() < 62.0f;
            auto labelArea = b.removeFromBottom (small ? 14.0f : 16.0f);
            const float size = juce::jmin (b.getWidth(), b.getHeight());
            const auto c = b.getCentre();
            const float r = juce::jmin (size * 0.5f - 7.0f, 30.0f);
            const float a0 = getRotaryParameters().startAngleRadians, a1 = getRotaryParameters().endAngleRadians;
            const float norm = (float) valueToProportionOfLength (getValue());
            auto angleOf = [&] (float n) { return a0 + juce::jlimit (0.0f, 1.0f, n) * (a1 - a0); };
            const bool hot = isMouseOverOrDragging() || dropHover;
            const float thick = small ? 2.6f : 3.0f;

            // recessed well cut into the panel
            const float wr = r + 5.0f;
            g.setColour (juce::Colours::white.withAlpha (onDark ? 0.06f : 0.07f));
            g.fillEllipse (c.x - wr, c.y - wr + 1.0f, wr * 2.0f, wr * 2.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff000000), c.x, c.y - wr, juce::Colour (0xff16191c), c.x, c.y + wr, false));
            g.fillEllipse (c.x - wr, c.y - wr, wr * 2.0f, wr * 2.0f);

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
            arc (r, from, to, colour.withAlpha (0.20f), thick * 2.8f);
            arc (r, from, to, colour, thick);

            // modulation routes: thin arcs just outside the value ring
            float ring = r + 3.6f;
            for (auto& rt : routes)
            {
                arc (ring, to, angleOf (norm + rt.amt * map.scale), sourceColour (rt.src).withAlpha (0.9f), 1.6f);
                ring += 2.4f;
            }
            if (std::abs (liveMod) > 1.0e-4f && ! routes.empty())
            {
                const float la = angleOf (norm + liveMod * map.scale);
                const juce::Point<float> d (c.x + std::sin (la) * r, c.y - std::cos (la) * r);
                g.setColour (juce::Colours::white.withAlpha (0.3f));
                g.fillEllipse (d.x - 5.0f, d.y - 5.0f, 10.0f, 10.0f);
                g.setColour (juce::Colours::white);
                g.fillEllipse (d.x - 2.2f, d.y - 2.2f, 4.4f, 4.4f);
            }

            // brushed aluminium cap
            const float cr = r * 0.70f;
            {
                juce::Path cap; cap.addEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f);
                juce::DropShadow (juce::Colours::black.withAlpha (0.9f), juce::roundToInt (cr * 0.6f), { 0, juce::roundToInt (cr * 0.25f) }).drawForPath (g, cap);
            }
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9ced3), c.x - cr * 0.6f, c.y - cr, juce::Colour (0xff4a5056), c.x + cr * 0.5f, c.y + cr, false));
            g.fillEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            for (int i = 0; i < 40; ++i)   // knurled rim
            {
                const float a = (float) i / 40.0f * juce::MathConstants<float>::twoPi;
                const juce::Point<float> u (std::sin (a), -std::cos (a));
                g.drawLine (c.x + u.x * cr * 0.84f, c.y + u.y * cr * 0.84f, c.x + u.x * cr * 0.99f, c.y + u.y * cr * 0.99f, 0.7f);
            }
            const float fr = cr * 0.80f;
            {
                juce::ColourGradient face (juce::Colour (hot ? 0xffd6dbdf : 0xffb7bdc2), c.x - fr * 0.4f, c.y - fr * 0.5f,
                                           juce::Colour (0xff6a7177), c.x + fr * 0.7f, c.y + fr * 0.9f, true);
                g.setGradientFill (face);
                g.fillEllipse (c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f);
                g.setColour (juce::Colours::black.withAlpha (0.25f));
                g.drawEllipse (c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f, 0.8f);
            }
            const juce::Point<float> dir (std::sin (to), -std::cos (to));
            const auto p1 = c + dir * (fr * 0.25f), p2 = c + dir * (fr * 0.92f);
            g.setColour (col::pointer);
            g.drawLine (p1.x, p1.y, p2.x, p2.y, small ? 1.8f : 2.2f);
            {   // LED at the end of the value arc
                const juce::Point<float> e (c.x + std::sin (to) * r, c.y - std::cos (to) * r);
                g.setColour (colour.brighter (0.5f)); g.fillEllipse (e.x - 1.5f, e.y - 1.5f, 3.0f, 3.0f);
            }
            if (dropHover)
            {
                g.setColour (col::neon.withAlpha (0.8f));
                g.drawEllipse (c.x - wr - 3.0f, c.y - wr - 3.0f, (wr + 3.0f) * 2.0f, (wr + 3.0f) * 2.0f, 1.2f);
            }

            if (hot)
            {
                g.setFont (mono (small ? 10.5f : 11.5f));
                g.setColour (onDark ? col::neon : col::ink);
                g.drawFittedText (getTextFromValue (getValue()), labelArea.toNearestInt(), juce::Justification::centred, 1, 0.7f);
            }
            else
            {
                g.setFont (font (small ? 8.6f : 9.2f, true, 0.16f));
                g.setColour (onDark ? col::muted : col::inkSoft);
                g.drawFittedText (getName().toUpperCase(), labelArea.toNearestInt(), juce::Justification::centred, 1, 0.7f);
            }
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
            const float rad = 5.0f;
            g.setColour (juce::Colours::white.withAlpha (0.3f));
            g.drawRoundedRectangle (r.translated (0.0f, 0.8f), rad, 1.0f);
            g.setColour (juce::Colour (isMouseOver() ? 0xff1d2024 : 0xff0c0e10));
            g.fillRoundedRectangle (r, rad);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (r, rad, 1.0f);
            g.setColour (c);   // source colour lives only in the grip
            const float gx = r.getX() + 8.0f, gy = r.getCentreY();
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 2; ++j)
                    g.fillEllipse (gx + (float) j * 3.4f - 1.0f, gy + (float) (i - 1) * 3.4f - 1.0f, 2.0f, 2.0f);
            g.setColour (isMouseOver() ? col::text : col::muted.brighter (0.2f));
            g.setFont (font (9.0f, true, 0.14f));
            g.drawText (sourceShort (src), r.withTrimmedLeft (14.0f), juce::Justification::centred, false);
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
    /** A silver module. With dark = true its body is a black window (displays and knobs set inside it). */
    class Section : public juce::Component
    {
    public:
        Section (WaxXpertAudioProcessor& p, juce::String t, juce::String onId = {}, juce::Colour accent = col::neon, bool darkBody = false)
            : proc (p), state (p.getValueTreeState()), title (std::move (t)), colour (accent), dark (darkBody)
        {
            if (onId.isNotEmpty())
            {
                onButton = toggle (onId, "");
                onButton->getProperties().set ("ledDot", true);
                onButton->setTooltip ("Turn this module on or off");
            }
        }

        virtual void refresh()
        {
            for (auto* k : knobs) k->refresh();
            const bool on = onButton == nullptr || onButton->getToggleState();
            if (on != lastOn) { lastOn = on; repaint(); }
        }

        static constexpr int headerH = 34;

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (2.0f);
            const bool onPlate = getParentComponent() != nullptr && (bool) getParentComponent()->getProperties()["plate"];
            if (onPlate) module (g, r, 7.0f, (float) headerH - 4.0f);
            else silverPanel (g, r, 8.0f);
            if (dark) blackWindow (g, bodyRect().toFloat(), 5.0f, false);
            const bool on = onButton == nullptr || onButton->getToggleState();
            g.setFont (font (11.0f, true, 0.24f));
            const float tx = onButton != nullptr ? 38.0f : 14.0f;
            g.setColour (juce::Colours::black.withAlpha (0.8f));     // engraved title
            const int tw = juce::jmax (120, getWidth() - (int) tx - 160);
            g.drawText (title, (int) tx, 10, tw, 18, juce::Justification::centredLeft, false);
            g.setColour (on ? col::ink : juce::Colour (0xff6e757c));
            g.drawText (title, (int) tx, 9, tw, 18, juce::Justification::centredLeft, false);
            paintOverlay (g);
        }

        virtual void paintOverlay (juce::Graphics&) {}

        void placeOn() { if (onButton) onButton->setBounds (10, 8, 24, 22); }

    protected:
        juce::Rectangle<int> bodyRect() const { return { 8, headerH, getWidth() - 16, getHeight() - headerH - 8 }; }

        ModKnob* knob (const juce::String& id, const juce::String& label, bool bipolar = false, juce::Colour c = col::neon)
        {
            auto* k = new ModKnob (proc, id, label, bipolar, c);
            k->onDark = dark;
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
        juce::Colour inkColour() const     { return dark ? col::text : col::ink; }
        juce::Colour softColour() const    { return dark ? col::muted : col::inkSoft; }
        void label (juce::Graphics& g, juce::Component* c, const juce::String& text) const
        {
            g.setColour (softColour());
            g.setFont (font (8.6f, true, 0.18f));
            g.drawText (text.toUpperCase(), c->getX() + 2, c->getY() - 13, c->getWidth() + 40, 12, juce::Justification::centredLeft, false);
        }
        static void row (std::initializer_list<juce::Component*> cs, int x, int y, int w, int h, int gap = 0)
        {
            for (auto* c : cs) { c->setBounds (x, y, w, h); x += w + gap; }
        }

        WaxXpertAudioProcessor& proc;
        juce::AudioProcessorValueTreeState& state;
        juce::String title;
        juce::Colour colour;
        bool dark = false;
        juce::TextButton* onButton = nullptr;
        juce::OwnedArray<juce::Component> owned;
        juce::Array<ModKnob*> knobs;
        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> combos;
        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttons;
        bool lastOn = true;
    };
}
