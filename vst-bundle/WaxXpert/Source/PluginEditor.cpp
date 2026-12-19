#include "PluginEditor.h"
#include <complex>

using namespace waxui;
namespace P = wax::P;

namespace
{
    float param (juce::AudioProcessorValueTreeState& s, const juce::String& id) { return s.getRawParameterValue (id)->load(); }

    void screen (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (xui::colours::screen);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (xui::colours::stroke.withAlpha (0.8f));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    }

    //==========================================================================
    class WavetableView final : public Display
    {
    public:
        WavetableView (WaxXpertAudioProcessor& p, int o) : proc (p), osc (o), pre (o == 0 ? "a" : "b") {}

        void refresh() override
        {
            auto& s = proc.getValueTreeState();
            const auto* t = proc.getTable (osc);
            const std::array<float, 4> k { param (s, pre + "Pos"), param (s, pre + "WarpMode"), param (s, pre + "Warp"), param (s, pre + "On") };
            if (t != table || k != key) { table = t; key = k; repaint(); }
        }

        float warpPhase (float p) const
        {
            const int mode = (int) key[1];
            const float w = key[2] * 0.01f;
            switch (mode)
            {
                case 1: { const float q = p * (1.0f + 7.0f * w); return q - std::floor (q); }
                case 2: case 3:
                {
                    const float e = mode == 2 ? 1.0f + 4.0f * w : 1.0f / (1.0f + 4.0f * w), q = 2.0f * p - 1.0f;
                    return juce::jlimit (0.0f, 0.9999f, 0.5f + 0.5f * (q < 0 ? -1.0f : 1.0f) * std::pow (std::abs (q), e));
                }
                case 4: { const float pw = 1.0f - 0.95f * w; return p < pw ? p / pw : -1.0f; }
                case 5: { const float c = 0.5f - 0.49f * w; return p < c ? p * 0.5f / c : 0.5f + (p - c) * 0.5f / (1.0f - c); }
                case 7: { const float st = std::pow (2.0f, 1.0f + (1.0f - w) * 10.0f); return std::floor (p * st) / st; }
                default: return p;
            }
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            screen (g, r);
            if (table == nullptr) return;
            const bool on = key[3] > 0.5f;
            const int F = table->frames;
            const int layers = juce::jmin (F, 18);
            const float dx = (r.getWidth() * 0.18f) / (float) juce::jmax (1, layers - 1);
            const float dy = (r.getHeight() * 0.26f) / (float) juce::jmax (1, layers - 1);
            auto plot = r.reduced (14.0f, 12.0f).withTrimmedTop (14.0f).withTrimmedRight (r.getWidth() * 0.18f).withTrimmedBottom (r.getHeight() * 0.0f);
            const float amp = plot.getHeight() * 0.36f;

            auto pathFor = [&] (int frame, float ox, float oy, bool warped)
            {
                juce::Path path;
                const float* d = table->get (frame, 0);
                const int pts = 160;
                for (int i = 0; i <= pts; ++i)
                {
                    float ph = (float) i / (float) pts;
                    float v = 0.0f;
                    if (warped) { const float w = warpPhase (ph); v = w < 0 ? 0.0f : d[(int) (w * wax::tableSize) & wax::tableMask]; }
                    else v = d[(int) (ph * wax::tableSize) & wax::tableMask];
                    if (warped && (int) key[1] == 8 && ph >= 1.0f - key[2] * 0.00999f) v = -v;
                    const float x = plot.getX() + ox + ph * plot.getWidth();
                    const float y = plot.getCentreY() + oy + plot.getHeight() * 0.12f - v * amp;
                    if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
                }
                return path;
            };

            // stacked frames (back to front), like layers of wax
            for (int j = layers - 1; j >= 0; --j)
            {
                const int frame = layers > 1 ? juce::roundToInt ((float) j * (float) (F - 1) / (float) (layers - 1)) : 0;
                const float ox = (float) j * dx, oy = -(float) j * dy;
                g.setColour (honey.withAlpha ((on ? 0.10f : 0.05f) + 0.12f * (1.0f - (float) j / (float) layers)));
                g.strokePath (pathFor (frame, ox, oy, false), juce::PathStrokeType (1.0f));
            }

            const float fpos = key[0] * 0.01f * (float) (F - 1);
            const int cur = juce::roundToInt (fpos);
            const float ox = layers > 1 ? fpos / (float) juce::jmax (1, F - 1) * (float) (layers - 1) * dx : 0.0f;
            const float oy = layers > 1 ? -fpos / (float) juce::jmax (1, F - 1) * (float) (layers - 1) * dy : 0.0f;
            auto p = pathFor (cur, ox, oy, true);
            auto fill = p;
            const float base = plot.getCentreY() + oy + plot.getHeight() * 0.12f;
            fill.lineTo (plot.getRight() + ox, base);
            fill.lineTo (plot.getX() + ox, base);
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (honey.withAlpha (on ? 0.35f : 0.1f), 0, base - amp, honeyDeep.withAlpha (0.0f), 0, base + amp, false));
            g.fillPath (fill);
            g.setColour (honey.withAlpha (on ? 0.25f : 0.08f));
            g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (on ? honey : xui::colours::muted);
            g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setFont (xui::uiFont (11.5f));
            g.setColour (on ? honey : xui::colours::muted);
            g.drawText (table->name.toUpperCase(), r.reduced (12.0f, 8.0f), juce::Justification::topLeft, false);
            g.setFont (xui::monoFont (12.0f));
            g.setColour (xui::colours::muted);
            g.drawText ("FRAME " + juce::String (cur + 1) + "/" + juce::String (F), r.reduced (12.0f, 8.0f), juce::Justification::topRight, false);
        }

    private:
        WaxXpertAudioProcessor& proc;
        int osc;
        juce::String pre;
        const wax::Wavetable* table = nullptr;
        std::array<float, 4> key { -1, -1, -1, -1 };
    };

    //==========================================================================
    class FilterView final : public Display
    {
    public:
        FilterView (juce::AudioProcessorValueTreeState& s, int f) : state (s), pre ("f" + juce::String (f + 1)) {}

        void refresh() override
        {
            const std::array<float, 5> k { param (state, pre + "Type"), param (state, pre + "Cut"), param (state, pre + "Res"),
                                           param (state, pre + "Mix"), param (state, pre + "On") };
            if (k != key) { key = k; repaint(); }
        }

        float magnitudeDb (float hz) const
        {
            using C = std::complex<float>;
            const int type = (int) key[0];
            const float fc = key[1], res = key[2] * 0.01f, mix = key[3] * 0.01f;
            const float w = hz / fc;
            const C s (0.0f, w);
            const float k = 2.0f - 1.97f * res;
            auto lp = [&] (float kk) { return C (1.0f) / (s * s + kk * s + C (1.0f)); };
            auto hp = [&] (float kk) { return (s * s) / (s * s + kk * s + C (1.0f)); };
            auto bp = [&] (float kk) { return (kk * s) / (s * s + kk * s + C (1.0f)); };
            C h;
            switch (type)
            {
                case 0: h = lp (k); break;
                case 1: h = lp (1.414f) * lp (k); break;
                case 2: h = hp (k); break;
                case 3: h = hp (1.414f) * hp (k); break;
                case 4: h = bp (k); break;
                case 5: h = bp (1.414f) * bp (k); break;
                case 6: h = (s * s + C (1.0f)) / (s * s + k * s + C (1.0f)); break;
                case 7: h = C (1.0f) + (0.5f + 3.5f * res) * bp (k); break;
                case 8: h = C (1.0f); break;
                case 9: case 10:
                {
                    const float fb = (type == 9 ? 1.0f : -1.0f) * res * 0.97f;
                    h = 0.6f / (C (1.0f) - fb * std::exp (C (0.0f, -juce::MathConstants<float>::twoPi * w)));
                    break;
                }
                case 11:
                {
                    static const float F[5][3] { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 2950 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
                    const float sp = juce::jlimit (0.0f, 0.9999f, wax::normFromCutoff (fc)) * 4.0f;
                    const int i = (int) sp; const float fr = sp - (float) i;
                    h = 0.0f;
                    const float q = (2.0f - 1.9f * (0.4f + 0.6f * res)) * 0.35f;
                    for (int j = 0; j < 3; ++j)
                    {
                        const float ff = F[i][j] + fr * (F[i + 1][j] - F[i][j]);
                        const C sj (0.0f, hz / ff);
                        h += (j == 0 ? 1.0f : (j == 1 ? 0.7f : 0.45f)) * 2.0f * (q * sj) / (sj * sj + q * sj + C (1.0f));
                    }
                    break;
                }
                case 12: h = lp (1.414f) * lp (2.0f - 1.6f * res); break;
                default: h = 1.0f;
            }
            h = C (1.0f) + mix * (h - C (1.0f));
            return juce::Decibels::gainToDecibels (std::abs (h), -60.0f);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            screen (g, r);
            auto plot = r.reduced (6.0f, 6.0f);
            g.setColour (xui::colours::stroke.withAlpha (0.5f));
            for (float hz : { 100.0f, 1000.0f, 10000.0f })
            {
                const float x = plot.getX() + wax::normFromCutoff (hz) * plot.getWidth();
                g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            }
            const float zeroY = plot.getY() + plot.getHeight() * (24.0f / 54.0f);
            g.drawHorizontalLine (juce::roundToInt (zeroY), plot.getX(), plot.getRight());

            juce::Path path;
            const int pts = 140;
            for (int i = 0; i <= pts; ++i)
            {
                const float n = (float) i / (float) pts;
                const float db = juce::jlimit (-30.0f, 24.0f, magnitudeDb (wax::cutoffFromNorm (n)));
                const float y = plot.getY() + plot.getHeight() * (24.0f - db) / 54.0f;
                const float x = plot.getX() + n * plot.getWidth();
                if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            }
            const bool on = key[4] > 0.5f;
            auto fill = path;
            fill.lineTo (plot.getRight(), plot.getBottom());
            fill.lineTo (plot.getX(), plot.getBottom());
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (honey.withAlpha (on ? 0.28f : 0.06f), 0, plot.getY(), honey.withAlpha (0.0f), 0, plot.getBottom(), false));
            g.fillPath (fill);
            g.setColour (on ? honey : xui::colours::muted);
            g.strokePath (path, juce::PathStrokeType (1.8f));
        }

    private:
        juce::AudioProcessorValueTreeState& state;
        juce::String pre;
        std::array<float, 5> key { -1, -1, -1, -1, -1 };
    };

    //==========================================================================
    class EnvView final : public Display
    {
    public:
        EnvView (juce::AudioProcessorValueTreeState& s, int e) : state (s), pre ("e" + juce::String (e + 1)) {}

        void refresh() override
        {
            std::array<float, 7> k;
            const char* ids[] { "Att", "Hold", "Dec", "Sus", "Rel", "ACurve", "DCurve" };
            for (size_t i = 0; i < 7; ++i) k[i] = param (state, pre + ids[i]);
            if (k != key) { key = k; repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            screen (g, r);
            auto plot = r.reduced (8.0f, 8.0f);
            auto w = [] (float t) { return std::sqrt (juce::jmax (0.0005f, t)); };
            const float wa = w (key[0]), wh = w (key[1]) * 0.6f, wd = w (key[2]), ws = 0.6f, wr = w (key[4]);
            const float total = wa + wh + wd + ws + wr;
            const float sx = plot.getWidth() / total;
            const float sus = key[3] * 0.01f, ac = key[5] * 0.01f, dc = key[6] * 0.01f;
            auto yOf = [&] (float lvl) { return plot.getBottom() - lvl * plot.getHeight(); };
            juce::Path p;
            float x = plot.getX();
            p.startNewSubPath (x, yOf (0));
            const int n = 24;
            for (int i = 1; i <= n; ++i) { const float t = (float) i / n; p.lineTo (x + t * wa * sx, yOf (wax::Env::curve (t, -ac))); }
            x += wa * sx; p.lineTo (x + wh * sx, yOf (1)); x += wh * sx;
            for (int i = 1; i <= n; ++i) { const float t = (float) i / n; p.lineTo (x + t * wd * sx, yOf (1.0f - (1.0f - sus) * wax::Env::curve (t, dc))); }
            x += wd * sx; p.lineTo (x + ws * sx, yOf (sus)); x += ws * sx;
            for (int i = 1; i <= n; ++i) { const float t = (float) i / n; p.lineTo (x + t * wr * sx, yOf (sus * (1.0f - wax::Env::curve (t, dc)))); }
            auto fill = p;
            fill.lineTo (plot.getRight(), plot.getBottom());
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (honey.withAlpha (0.3f), 0, plot.getY(), honey.withAlpha (0.0f), 0, plot.getBottom(), false));
            g.fillPath (fill);
            g.setColour (honey);
            g.strokePath (p, juce::PathStrokeType (1.8f));
        }

    private:
        juce::AudioProcessorValueTreeState& state;
        juce::String pre;
        std::array<float, 7> key {};
    };

    //==========================================================================
    class LfoView final : public Display
    {
    public:
        LfoView (juce::AudioProcessorValueTreeState& s, int l) : state (s), pre ("l" + juce::String (l + 1)) {}

        void refresh() override
        {
            const std::array<float, 5> k { param (state, pre + "Shape"), param (state, pre + "Phase"), param (state, pre + "Uni"),
                                           param (state, pre + "Sync"), param (state, pre + "Rate") };
            if (k != key) { key = k; repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            screen (g, r);
            auto plot = r.reduced (8.0f, 10.0f);
            const int shape = (int) key[0];
            const float off = key[1] / 360.0f;
            const bool uni = key[2] > 0.5f;
            static const float rnd[] { 0.3f, -0.7f, 0.9f, -0.2f, 0.5f, -0.9f, 0.1f, 0.7f, -0.4f };
            juce::Path p;
            const int n = 200;
            for (int i = 0; i <= n; ++i)
            {
                const float t = (float) i / n * 2.0f;   // two cycles
                float ph = t + off;
                const int cyc = (int) std::floor (ph);
                ph -= (float) cyc;
                float v = wax::Lfo::shape (shape, ph, rnd[cyc % 9], rnd[cyc % 9], rnd[(cyc + 1) % 9]);
                if (uni) v = 0.5f * (v + 1.0f);
                const float y = uni ? plot.getBottom() - v * plot.getHeight() : plot.getCentreY() - v * plot.getHeight() * 0.5f;
                const float x = plot.getX() + t * 0.5f * plot.getWidth();
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (xui::colours::stroke.withAlpha (0.6f));
            g.drawHorizontalLine (juce::roundToInt (uni ? plot.getBottom() : plot.getCentreY()), plot.getX(), plot.getRight());
            g.setColour (honey.withAlpha (0.25f));
            g.strokePath (p, juce::PathStrokeType (5.0f));
            g.setColour (honey);
            g.strokePath (p, juce::PathStrokeType (1.8f));
            const int sync = (int) key[3];
            g.setFont (xui::monoFont (11.0f));
            g.setColour (xui::colours::muted);
            g.drawText (sync == 0 ? juce::String (key[4], 2) + " Hz" : wax::syncNames()[sync], r.reduced (8.0f, 4.0f), juce::Justification::topRight, false);
        }

    private:
        juce::AudioProcessorValueTreeState& state;
        juce::String pre;
        std::array<float, 5> key {};
    };

    //==========================================================================
    class ScopeView final : public Display
    {
    public:
        explicit ScopeView (WaxXpertAudioProcessor& p) : proc (p) { ring.assign (4096, 0.0f); }

        void refresh() override
        {
            float tmp[2048];
            int got;
            while ((got = proc.getScopeFifo().pull (tmp, 2048)) > 0)
                for (int i = 0; i < got; ++i) { ring[(size_t) writePos] = tmp[i]; writePos = (writePos + 1) & 4095; }
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            screen (g, r);
            auto plot = r.reduced (10.0f, 26.0f);
            // trigger on a rising zero crossing within the last 2048 samples
            const int span = 1024;
            int start = (writePos - span - 1024 + 8192) & 4095;
            for (int i = 0; i < 1024; ++i)
            {
                const int a = (start + i) & 4095, b = (start + i + 1) & 4095;
                if (ring[(size_t) a] <= 0.0f && ring[(size_t) b] > 0.0f) { start = b; break; }
            }
            juce::Path p;
            for (int i = 0; i < span; i += 2)
            {
                const float v = juce::jlimit (-1.0f, 1.0f, ring[(size_t) ((start + i) & 4095)]);
                const float x = plot.getX() + (float) i / (float) span * plot.getWidth();
                const float y = plot.getCentreY() - v * plot.getHeight() * 0.5f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (xui::colours::stroke.withAlpha (0.6f));
            g.drawHorizontalLine (juce::roundToInt (plot.getCentreY()), plot.getX(), plot.getRight());
            g.setColour (honey.withAlpha (0.25f));
            g.strokePath (p, juce::PathStrokeType (5.0f));
            g.setColour (honey);
            g.strokePath (p, juce::PathStrokeType (1.6f));

            g.setFont (xui::monoFont (13.0f));
            g.setColour (xui::colours::text);
            const float cpu = proc.getCpuLoad() * 100.0f;
            g.drawText ("VOICES " + juce::String (proc.getActiveVoices()), r.reduced (12.0f, 6.0f), juce::Justification::topLeft, false);
            g.setColour (cpu > 60.0f ? xui::colours::hot : xui::colours::accent);
            g.drawText ("DSP " + juce::String (cpu, 1) + " %", r.reduced (12.0f, 6.0f), juce::Justification::topRight, false);
            g.setColour (xui::colours::muted);
            g.setFont (xui::uiFont (10.0f));
            g.drawText ("OUTPUT", r.reduced (12.0f, 6.0f), juce::Justification::bottomLeft, false);
        }

    private:
        WaxXpertAudioProcessor& proc;
        std::vector<float> ring;
        int writePos = 0;
    };
}

//==============================================================================
ParamPanel::ParamPanel (juce::AudioProcessorValueTreeState& vts, juce::String t, juce::String onId,
                        std::vector<std::vector<Spec>> r, std::vector<Spec> h,
                        std::unique_ptr<Display> d, int dh, bool bigKnobs)
    : state (vts), title (std::move (t)), rows (std::move (r)), header (std::move (h)), display (std::move (d)), displayHeight (dh), big (bigKnobs)
{
    if (onId.isNotEmpty())
    {
        onButton = std::make_unique<juce::TextButton> ("ON");
        onButton->setClickingTogglesState (true);
        onButton->getProperties().set ("small", true);
        onButton->setTooltip ("Turn this section on or off");
        addAndMakeVisible (*onButton);
        onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (vts, onId, *onButton);
    }
    if (display) addAndMakeVisible (*display);
    for (auto& s : header) headerComps.push_back (make (s));
    for (auto& row : rows)
    {
        rowComps.emplace_back();
        for (auto& s : row) rowComps.back().push_back (make (s));
    }
}

juce::Component* ParamPanel::make (const Spec& s)
{
    auto* p = state.getParameter (s.id);
    switch (s.kind)
    {
        case Spec::Knob: case Spec::Bipolar:
        {
            auto k = std::make_unique<xui::Knob>();
            k->attach (*this, state, s.id, s.label, p != nullptr ? p->getName (64) : s.label, ! big, s.kind == Spec::Bipolar);
            k->slider.getProperties().set ("accent", honey.toString());
            auto* c = &k->slider;
            knobs.push_back (std::move (k));
            return c;
        }
        case Spec::Combo:
        {
            auto* cb = new juce::ComboBox(); owned.add (cb);
            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (p))
                cb->addItemList (choice->choices, 1);
            cb->setTooltip (p != nullptr ? p->getName (64) : s.label);
            addAndMakeVisible (cb);
            comboAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, s.id, *cb));
            return cb;
        }
        case Spec::Toggle:
        {
            auto* b = new juce::TextButton (s.label); owned.add (b);
            b->setClickingTogglesState (true);
            b->getProperties().set ("small", true);
            b->getProperties().set ("accent", honey.toString());
            b->setTooltip (p != nullptr ? p->getName (64) : s.label);
            addAndMakeVisible (b);
            buttonAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, s.id, *b));
            return b;
        }
        case Spec::Choice:
        {
            auto* c = new xui::ChoiceButtons (state, s.id); owned.add (c);
            addAndMakeVisible (c);
            return c;
        }
        case Spec::Custom:
            addAndMakeVisible (s.custom);
            return s.custom;
    }
    return nullptr;
}

int ParamPanel::getPreferredHeight() const
{
    const int rowH = big ? 104 : 74;
    return 40 + (display ? displayHeight + 8 : 0) + (int) rows.size() * rowH + 8;
}

static int specWidth (const Spec& s, bool big)
{
    if (s.width > 0) return s.width;
    switch (s.kind)
    {
        case Spec::Knob: case Spec::Bipolar: return big ? 78 : 58;
        case Spec::Toggle: return 46;
        default: return 110;
    }
}

void ParamPanel::resized()
{
    labels.clear();
    const int w = getWidth();
    if (onButton) onButton->setBounds (10, 8, 44, 26);

    int x = w - 10;
    for (size_t i = 0; i < header.size(); ++i)
    {
        const int sw = specWidth (header[i], big);
        x -= sw;
        headerComps[i]->setBounds (x, 8, sw, 26);
        x -= 6;
    }

    int y = 40;
    if (display) { display->setBounds (10, y, w - 20, displayHeight); y += displayHeight + 8; }
    const int rowH = big ? 104 : 74;
    for (size_t r = 0; r < rows.size(); ++r)
    {
        int cx = 10;
        for (size_t i = 0; i < rows[r].size(); ++i)
        {
            const auto& s = rows[r][i];
            const int sw = specWidth (s, big);
            auto* c = rowComps[r][i];
            if (s.kind == Spec::Knob || s.kind == Spec::Bipolar)
                c->setBounds (cx, y, sw, rowH - 2);
            else
            {
                const int ch = 28;
                const int cy = y + (rowH - ch) / 2 + 6;
                c->setBounds (cx, cy, sw, ch);
                if (s.kind != Spec::Toggle && s.label.isNotEmpty())
                    labels.push_back ({ { cx + 2, cy - 17, sw, 14 }, s.label });
            }
            cx += sw + 4;
        }
        y += rowH;
    }
}

void ParamPanel::paint (juce::Graphics& g)
{
    xui::panelBox (g, getLocalBounds().toFloat(), {});
    g.setColour (xui::colours::text.withAlpha (0.9f));
    g.setFont (xui::uiFont (12.5f));
    g.drawText (title, onButton ? 62 : 16, 8, 200, 26, juce::Justification::centredLeft, false);
    g.setColour (xui::colours::muted);
    g.setFont (xui::uiFont (9.5f));
    for (auto& [r, t] : labels)
        g.drawText (t.toUpperCase(), r, juce::Justification::centredLeft, false);
}

//==============================================================================
MatrixRow::MatrixRow (juce::AudioProcessorValueTreeState& vts, int s) : slot (s)
{
    const juce::String p = "m" + juce::String (s + 1);
    for (auto* cb : { &src, &via, &dst }) addAndMakeVisible (cb);
    src.addItemList (wax::srcNames(), 1);
    via.addItemList (wax::srcNames(), 1);
    dst.addItemList (wax::dstNames(), 1);
    src.setTooltip ("Source");
    via.setTooltip ("Via: multiplies the amount by a second source (\"-\" = none)");
    dst.setTooltip ("Destination");
    amount.setSliderStyle (juce::Slider::LinearBar);
    amount.setColour (juce::Slider::trackColourId, honey.withAlpha (0.55f));
    amount.setColour (juce::Slider::backgroundColourId, xui::colours::raised);
    amount.setColour (juce::Slider::textBoxTextColourId, xui::colours::text);
    amount.setColour (juce::Slider::textBoxOutlineColourId, xui::colours::stroke);
    amount.setTooltip ("Amount (-100..+100 %). Double-click resets.");
    amount.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (amount);
    srcA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (vts, p + "Src", src);
    viaA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (vts, p + "Via", via);
    dstA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (vts, p + "Dst", dst);
    amtA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (vts, p + "Amt", amount);
}

void MatrixRow::paint (juce::Graphics& g)
{
    g.setColour (xui::colours::raised.withAlpha (0.5f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    g.setColour (honey);
    g.setFont (xui::monoFont (13.0f));
    g.drawText (juce::String (slot + 1), 0, 0, 30, getHeight(), juce::Justification::centred, false);
    g.setColour (xui::colours::muted);
    g.setFont (xui::uiFont (10.0f));
    g.drawText ("x", via.getX() - 14, 0, 12, getHeight(), juce::Justification::centred, false);
    g.drawText (">", dst.getX() - 14, 0, 12, getHeight(), juce::Justification::centred, false);
}

void MatrixRow::resized()
{
    const int h = getHeight() - 8, y = 4;
    src.setBounds (32, y, 150, h);
    via.setBounds (198, y, 118, h);
    amount.setBounds (324, y, 124, h);
    dst.setBounds (464, y, getWidth() - 470, h);
}

//==============================================================================
WaxXpertPanel::WaxXpertPanel (WaxXpertAudioProcessor& p)
    : processor (p), presetBar (p.getPresetManager())
{
    auto& vts = p.getValueTreeState();
    addAndMakeVisible (presetBar);
    addAndMakeVisible (outMeter);

    const char* tabNames[] { "OSC", "MOD", "MATRIX", "FX" };
    for (int i = 0; i < 4; ++i)
    {
        tabs[(size_t) i].setButtonText (tabNames[i]);
        tabs[(size_t) i].getProperties().set ("accent", honey.toString());
        tabs[(size_t) i].onClick = [this, i] { showPage (i); };
        addAndMakeVisible (tabs[(size_t) i]);
        addChildComponent (pages[(size_t) i]);
    }

    using S = Spec;
    auto K = [] (const juce::String& id, const juce::String& l) { return S { S::Knob, id, l }; };
    auto B = [] (const juce::String& id, const juce::String& l) { return S { S::Bipolar, id, l }; };
    auto T = [] (const juce::String& id, const juce::String& l, int w = 0) { return S { S::Toggle, id, l, w }; };
    auto C = [] (const juce::String& id, const juce::String& l, int w = 0) { return S { S::Combo, id, l, w }; };
    int slotIdx = 0;
    auto put = [&] (int page, std::unique_ptr<ParamPanel> panel) { layoutSlots[(size_t) slotIdx++] = add (pages[(size_t) page], std::move (panel)); };

    // ---- OSC page
    for (int o = 0; o < 2; ++o)
    {
        const juce::String q = o == 0 ? "a" : "b";
        auto& lb = loadButtons[(size_t) o];
        lb.setButtonText ("LOAD WAV");
        lb.getProperties().set ("small", true);
        lb.setTooltip ("Load a wavetable (.wav, frames of 2048 samples) into this oscillator");
        lb.onClick = [this, o] { chooseWav (o); };
        put (0, std::make_unique<ParamPanel> (vts, o == 0 ? "OSC A" : "OSC B", q + "On",
            std::vector<std::vector<S>> {
                { K (q + "Pos", "WT Pos"), K (q + "Warp", "Warp"), B (q + "Oct", "Oct"), B (q + "Semi", "Semi"), B (q + "Fine", "Fine"),
                  K (q + "Level", "Level"), B (q + "Pan", "Pan"), T (q + "F1", "F1"), T (q + "F2", "F2") },
                { K (q + "Uni", "Unison"), K (q + "Detune", "Detune"), K (q + "Blend", "Blend"), K (q + "Width", "Width"),
                  K (q + "Phase", "Phase"), K (q + "Rand", "Rand") } },
            std::vector<S> { C (q + "WarpMode", "", 120), S { S::Custom, "", "", 86, &lb }, C (q + "Table", "", 170) },
            std::make_unique<WavetableView> (p, o), 120));
    }
    put (0, std::make_unique<ParamPanel> (vts, "SUB", "subOn",
        std::vector<std::vector<S>> { { S { S::Choice, "subWave", "Wave", 276 } },
                                      { B ("subOct", "Oct"), K ("subLevel", "Level"), B ("subPan", "Pan"), T ("subF1", "F1"), T ("subF2", "F2") } }));
    put (0, std::make_unique<ParamPanel> (vts, "NOISE", "noiseOn",
        std::vector<std::vector<S>> { { C ("noiseType", "Type", 150) },
                                      { K ("noiseColor", "Color"), K ("noiseLevel", "Level"), B ("noisePan", "Pan"), T ("noiseF1", "F1"), T ("noiseF2", "F2") } }));
    for (int f = 0; f < 2; ++f)
    {
        const juce::String q = "f" + juce::String (f + 1);
        put (0, std::make_unique<ParamPanel> (vts, "FILTER " + juce::String (f + 1), q + "On",
            std::vector<std::vector<S>> { { K (q + "Cut", "Cutoff"), K (q + "Res", "Reso"), K (q + "Drive", "Drive"), K (q + "Key", "Key"), K (q + "Mix", "Mix") } },
            std::vector<S> { C (q + "Type", "", 116) },
            std::make_unique<FilterView> (vts, f), 62));
    }
    put (0, std::make_unique<ParamPanel> (vts, "VOICING", "",
        std::vector<std::vector<S>> {
            { K ("poly", "Voices"), K ("glide", "Glide"), K ("bend", "Bend"), K ("velAmp", "Vel>Amp"), K ("master", "Master"),
              S { S::Choice, "fRoute", "Filter routing", 220 } },
            { T ("mono", "MONO", 80), T ("legato", "LEGATO", 80), T ("glideLegato", "GLIDE ON LEGATO", 140), T ("eco", "ECO", 80) } }));
    put (0, std::make_unique<ParamPanel> (vts, "OUTPUT", "", std::vector<std::vector<S>> {}, std::vector<S> {},
        std::make_unique<ScopeView> (p), 134));

    // ---- MOD page
    for (int e = 0; e < 4; ++e)
    {
        const juce::String q = "e" + juce::String (e + 1);
        put (1, std::make_unique<ParamPanel> (vts, e == 0 ? "ENV 1  (AMP)" : "ENV " + juce::String (e + 1), "",
            std::vector<std::vector<S>> { { K (q + "Att", "Attack"), K (q + "Hold", "Hold"), K (q + "Dec", "Decay"), K (q + "Sus", "Sustain") },
                                          { K (q + "Rel", "Release"), B (q + "ACurve", "A Curve"), B (q + "DCurve", "D/R Curve") } },
            std::vector<S> {}, std::make_unique<EnvView> (vts, e), 70));
    }
    for (int l = 0; l < 4; ++l)
    {
        const juce::String q = "l" + juce::String (l + 1);
        put (1, std::make_unique<ParamPanel> (vts, "LFO " + juce::String (l + 1), "",
            std::vector<std::vector<S>> { { K (q + "Rate", "Rate"), K (q + "Rise", "Rise"), K (q + "Phase", "Phase"), K (q + "Smooth", "Smooth") },
                                          { C (q + "Sync", "Sync", 88), C (q + "Mode", "Mode", 100), T (q + "Uni", "UNI", 50) } },
            std::vector<S> { C (q + "Shape", "", 120) }, std::make_unique<LfoView> (vts, l), 64));
    }
    put (1, std::make_unique<ParamPanel> (vts, "MACROS", "",
        std::vector<std::vector<S>> { { S { S::Knob, "macro1", "Macro 1", 120 }, S { S::Knob, "macro2", "Macro 2", 120 },
                                        S { S::Knob, "macro3", "Macro 3", 120 }, S { S::Knob, "macro4", "Macro 4", 120 } } },
        std::vector<S> {}, nullptr, 0, true));

    // ---- MATRIX page
    for (int s = 0; s < wax::numSlots; ++s)
        pages[2].addAndMakeVisible (matrixRows.add (new MatrixRow (vts, s)));

    // ---- FX page
    put (3, std::make_unique<ParamPanel> (vts, "HYPER", "hypOn", std::vector<std::vector<S>> { { K ("hypRate", "Rate"), K ("hypDepth", "Depth"), K ("hypMix", "Mix") } },
                                          std::vector<S> {}, nullptr, 0, true));
    put (3, std::make_unique<ParamPanel> (vts, "DISTORTION", "dstOn", std::vector<std::vector<S>> { { K ("dstDrive", "Drive"), K ("dstMix", "Mix") } },
                                          std::vector<S> { C ("dstType", "", 120) }, nullptr, 0, true));
    put (3, std::make_unique<ParamPanel> (vts, "FLANGER", "flgOn", std::vector<std::vector<S>> { { K ("flgRate", "Rate"), K ("flgDepth", "Depth"), B ("flgFb", "Feedback"), K ("flgMix", "Mix") } },
                                          std::vector<S> {}, nullptr, 0, true));
    put (3, std::make_unique<ParamPanel> (vts, "PHASER", "phsOn", std::vector<std::vector<S>> { { K ("phsRate", "Rate"), K ("phsDepth", "Depth"), K ("phsFreq", "Freq"), B ("phsFb", "Feedback"), K ("phsMix", "Mix") } },
                                          std::vector<S> {}, nullptr, 0, true));
    put (3, std::make_unique<ParamPanel> (vts, "CHORUS", "choOn", std::vector<std::vector<S>> { { K ("choRate", "Rate"), K ("choDepth", "Depth"), K ("choFb", "Feedback"), K ("choMix", "Mix") } },
                                          std::vector<S> {}, nullptr, 0, true));
    put (3, std::make_unique<ParamPanel> (vts, "DELAY", "dlyOn", std::vector<std::vector<S>> { { K ("dlyMs", "Time"), K ("dlyFb", "Feedback"), K ("dlyLo", "Low cut"), K ("dlyHi", "High cut"), K ("dlyMix", "Mix") } },
                                          std::vector<S> { C ("dlyDiv", "", 80), T ("dlyPing", "PING", 56), T ("dlySync", "SYNC", 56) }, nullptr, 0, true));
    put (3, std::make_unique<ParamPanel> (vts, "SQUASH", "cmpOn", std::vector<std::vector<S>> { { K ("cmpDepth", "Depth"), K ("cmpSpeed", "Speed"), B ("cmpGain", "Output") } },
                                          std::vector<S> { T ("cmpMulti", "MULTIBAND", 100) }, nullptr, 0, true));
    put (3, std::make_unique<ParamPanel> (vts, "REVERB", "revOn", std::vector<std::vector<S>> { { K ("revSize", "Size"), K ("revDamp", "Damping"), K ("revWidth", "Width"), K ("revMix", "Mix") } },
                                          std::vector<S> {}, nullptr, 0, true));
    put (3, std::make_unique<ParamPanel> (vts, "EQ", "eqOn", std::vector<std::vector<S>> { { S { S::Knob, "eqLoF", "Low", 52 }, S { S::Bipolar, "eqLoG", "Gain", 52 }, S { S::Knob, "eqMidF", "Mid", 52 }, S { S::Bipolar, "eqMidG", "Gain", 52 },
                                                                                              S { S::Knob, "eqMidQ", "Q", 52 }, S { S::Knob, "eqHiF", "High", 52 }, S { S::Bipolar, "eqHiG", "Gain", 52 } } },
                                          std::vector<S> {}, nullptr, 0, false));

    showPage (0);
    startTimerHz (30);
}

WaxXpertPanel::~WaxXpertPanel() { stopTimer(); }

ParamPanel* WaxXpertPanel::add (juce::Component& page, std::unique_ptr<ParamPanel> panel)
{
    auto* raw = panels.add (panel.release());
    page.addAndMakeVisible (raw);
    return raw;
}

void WaxXpertPanel::showPage (int page)
{
    currentPage = page;
    for (int i = 0; i < 4; ++i)
    {
        pages[(size_t) i].setVisible (i == page);
        tabs[(size_t) i].setToggleState (i == page, juce::dontSendNotification);
    }
}

void WaxXpertPanel::chooseWav (int osc)
{
    chooser = std::make_unique<juce::FileChooser> ("Load wavetable", juce::File(), "*.wav;*.aif;*.aiff");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, osc] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile() && ! processor.loadUserWavetable (osc, f))
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "WaxXpert", "Could not read " + f.getFileName());
                          });
}

void WaxXpertPanel::resized()
{
    for (int i = 0; i < 4; ++i)
        tabs[(size_t) i].setBounds (300 + i * 88, 15, 84, 34);
    presetBar.setBounds (670, 16, 330, 32);
    outMeter.setBounds (1014, 16, 252, 32);
    for (auto& pg : pages) pg.setBounds (0, 72, designWidth, designHeight - 72);

    auto at = [this] (int i, int x, int y, int w, int h) { if (auto* p = layoutSlots[(size_t) i]) p->setBounds (x, y, w, h); };
    // OSC page (y relative to page)
    at (0, 12, 4, 622, 326);
    at (1, 646, 4, 622, 326);
    at (2, 12, 340, 302, 196);
    at (3, 324, 340, 302, 196);
    at (4, 636, 340, 311, 196);
    at (5, 957, 340, 311, 196);
    at (6, 12, 546, 806, 196);
    at (7, 830, 546, 438, 196);
    // MOD page
    for (int e = 0; e < 4; ++e) at (8 + e, 12 + e * 316, 4, 306, 274);
    for (int l = 0; l < 4; ++l) at (12 + l, 12 + l * 316, 288, 306, 268);
    at (16, 12, 566, 1256, 174);
    // MATRIX page
    for (int s = 0; s < matrixRows.size(); ++s)
        matrixRows[s]->setBounds (s < 8 ? 12 : 646, 40 + (s % 8) * 52, 622, 46);
    // FX page: 3 x 3
    for (int i = 0; i < 9; ++i)
        at (17 + i, 12 + (i % 3) * 422, 4 + (i / 3) * 246, 412, 236);
}

void WaxXpertPanel::paint (juce::Graphics& g)
{
    g.fillAll (xui::colours::background);
    xui::drawHeader (g, getWidth(), "WaxXpert", [] (juce::Graphics& gg, juce::Rectangle<float> r)
    {
        // a wax drop
        juce::Path drop;
        const float cx = r.getCentreX(), top = r.getY() - 1.0f, bottom = r.getBottom() + 1.0f, w = r.getHeight() * 0.42f;
        drop.startNewSubPath (cx, top);
        drop.cubicTo (cx + w * 0.4f, top + w * 0.9f, cx + w, bottom - w * 1.1f, cx + w, bottom - w * 0.75f);
        drop.cubicTo (cx + w, bottom - w * 0.2f, cx + w * 0.5f, bottom, cx, bottom);
        drop.cubicTo (cx - w * 0.5f, bottom, cx - w, bottom - w * 0.2f, cx - w, bottom - w * 0.75f);
        drop.cubicTo (cx - w, bottom - w * 1.1f, cx - w * 0.4f, top + w * 0.9f, cx, top);
        drop.closeSubPath();
        gg.setGradientFill (juce::ColourGradient (honey, cx - w, top, honeyDeep, cx + w, bottom, false));
        gg.fillPath (drop);
        gg.setColour (juce::Colours::white.withAlpha (0.55f));
        gg.fillEllipse (cx - w * 0.5f, bottom - w * 1.1f, w * 0.35f, w * 0.5f);
    });

    if (currentPage == 2)
    {
        g.setColour (xui::colours::muted);
        g.setFont (xui::uiFont (11.0f));
        for (int c = 0; c < 2; ++c)
        {
            const int x = c == 0 ? 12 : 646;
            g.drawText ("#", x + 6, 90, 24, 16, juce::Justification::centredLeft, false);
            g.drawText ("SOURCE", x + 34, 90, 140, 16, juce::Justification::centredLeft, false);
            g.drawText ("VIA", x + 200, 90, 100, 16, juce::Justification::centredLeft, false);
            g.drawText ("AMOUNT", x + 326, 90, 100, 16, juce::Justification::centredLeft, false);
            g.drawText ("DESTINATION", x + 466, 90, 140, 16, juce::Justification::centredLeft, false);
        }
        auto box = juce::Rectangle<float> (12.0f, 72.0f + 40.0f + 8.0f * 52.0f + 16.0f, 1256.0f, 0.0f);
        box.setBottom ((float) designHeight - 14.0f);
        xui::panelBox (g, box, "HOW IT WORKS");
        g.setColour (xui::colours::text.withAlpha (0.8f));
        g.setFont (xui::uiFont (13.0f, false));
        g.drawFittedText (
            "Each row sends a SOURCE to a DESTINATION by AMOUNT (negative inverts). VIA multiplies the amount by a second source: "
            "e.g. LFO 1 > F1 Cutoff via Mod Wheel only moves the filter as you raise the wheel.\n"
            "Pitch destinations: 100 % = 48 semitones (Env 2 > Pitch (all) at 75 % = classic kick / zap sweep). "
            "Cutoff: 100 % = the whole 20 Hz - 20 kHz range. FX destinations follow the newest voice (or macros / free LFOs when nothing plays).\n"
            "Everything runs at control rate (every 16 samples), so 16 rows cost about the same as one.",
            box.reduced (18.0f, 36.0f).toNearestInt(), juce::Justification::topLeft, 6, 1.0f);
    }
}

void WaxXpertPanel::timerCallback()
{
    outMeter.pushPeak (processor.takeOutputPeak());
    presetBar.refresh();
    for (auto* p : panels)
        if (p->getParentComponent() != nullptr && p->getParentComponent()->isVisible()) p->refresh();
    if (currentPage == 2) {}
}
