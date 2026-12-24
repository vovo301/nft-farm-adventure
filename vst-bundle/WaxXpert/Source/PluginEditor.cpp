#include "PluginEditor.h"
#include <complex>

using namespace wui;

namespace
{
    float pv (juce::AudioProcessorValueTreeState& s, const juce::String& id) { return s.getRawParameterValue (id)->load(); }

    void screen (juce::Graphics& g, juce::Rectangle<float> r, bool grid = true) { blackWindow (g, r, 6.0f, grid); }

    void glowPath (juce::Graphics& g, const juce::Path& p, juce::Colour c, float w = 1.8f)
    {
        g.setColour (c.withAlpha (0.12f)); g.strokePath (p, juce::PathStrokeType (w * 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c.withAlpha (0.30f)); g.strokePath (p, juce::PathStrokeType (w * 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c);                   g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    struct PageBase : public juce::Component { virtual void refresh() {} };

    //==========================================================================
    class WavetableView final : public juce::Component
    {
    public:
        WavetableView (WaxXpertAudioProcessor& p, int o) : proc (p), osc (o), pre (o == 0 ? "a" : "b") { setOpaque (true); }

        void refresh()
        {
            auto& s = proc.getValueTreeState();
            const auto& live = proc.getLive();
            const int d0 = osc == 0 ? wax::DOscA : wax::DOscB;
            const bool act = live.active.load();
            auto lm = [&] (int d) { return act ? live.mod[(size_t) (d0 + d)].load() : 0.0f; };
            const auto* t = proc.getTable (osc);
            const std::array<float, 9> k { juce::jlimit (0.0f, 100.0f, pv (s, pre + "Pos") + lm (wax::DPos) * 100.0f), pv (s, pre + "WarpMode"),
                                           juce::jlimit (0.0f, 100.0f, pv (s, pre + "Warp") + lm (wax::DWarp) * 100.0f), pv (s, pre + "On"), pv (s, pre + "Uni"),
                                           juce::jlimit (0.0f, 100.0f, pv (s, pre + "Detune") + lm (wax::DDetune) * 100.0f),
                                           juce::jlimit (0.0f, 100.0f, pv (s, pre + "Blend") + lm (wax::DBlend) * 100.0f),
                                           juce::jlimit (0.0f, 100.0f, pv (s, pre + "Width") + lm (wax::DWidth) * 100.0f), act ? 1.0f : 0.0f };
            // a moving WT position (LFO / envelope) is drawn at 15 fps; any other change at once
            bool onlyPos = t == table;
            for (size_t i = 1; i < k.size() && onlyPos; ++i) onlyPos = k[i] == key[i];
            if (t != table || k != key)
                if (! onlyPos || (++tick & 1) == 0) { table = t; key = k; repaint(); }
        }

        template <typename PF>
        void paintStatic (juce::Graphics& g, juce::Rectangle<float> r, bool on, juce::Colour ac, int F, PF P, float floorV) const
        {
            g.fillAll (juce::Colour (0xff15181b));   // plate colour behind the rounded corners (the view is opaque)
            screen (g, r);
            for (int i = 0; i <= 10; ++i)
            {
                const float t = (float) i / 10.0f;
                g.setColour (ac.withAlpha (0.05f + 0.07f * (1.0f - t)));
                g.drawLine (juce::Line<float> (P (0.0f, floorV, t), P (1.0f, floorV, t)), 0.8f);
            }
            for (int i = 0; i <= 12; ++i)
            {
                const float ph = (float) i / 12.0f;
                g.setColour (ac.withAlpha (i % 3 == 0 ? 0.12f : 0.06f));
                g.drawLine (juce::Line<float> (P (ph, floorV, 0.0f), P (ph, floorV, 1.0f)), 0.8f);
            }
            auto wave = [&] (int frame, float t, bool closed)
            {
                juce::Path path;
                const float* d = table->get (frame, 0);
                for (int i = 0; i <= 128; ++i)
                {
                    const float ph = (float) i / 128.0f;
                    const auto pt = P (ph, d[(int) (ph * wax::tableSize) & wax::tableMask], t);
                    if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
                }
                if (closed) { path.lineTo (P (1.0f, floorV, t)); path.lineTo (P (0.0f, floorV, t)); path.closeSubPath(); }
                return path;
            };
            const int layers = juce::jmin (F, 30);
            for (int j = layers - 1; j >= 0; --j)
            {
                const float t = layers > 1 ? (float) j / (float) (layers - 1) : 0.0f;
                const int frame = juce::roundToInt (t * (float) (F - 1));
                const float near = 1.0f - t;
                g.setColour (col::bg0.withAlpha (0.82f));               // occlude the layers behind
                g.fillPath (wave (frame, t, true));
                g.setColour (ac.withAlpha ((on ? 0.10f : 0.05f) + 0.22f * near));
                g.strokePath (wave (frame, t, false), juce::PathStrokeType (0.9f + 0.4f * near));
            }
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
            if (table == nullptr) { g.fillAll (juce::Colour (0xff15181b)); screen (g, r); return; }
            const bool on = key[3] > 0.5f;
            const auto ac = on ? col::neon : col::muted;
            const int F = table->frames;

            // ---- perspective space: frames recede up and to the right toward a vanishing point
            auto area = r.reduced (12.0f, 10.0f);
            area.removeFromTop (16.0f);
            auto uniStrip = area.removeFromBottom (24.0f);
            const float depthX = area.getWidth() * 0.24f, depthY = area.getHeight() * 0.40f;
            const float fw = area.getWidth() - depthX - 8.0f;
            const float amp = area.getHeight() * 0.26f;
            const float fx0 = area.getX() + 4.0f, cy0 = area.getBottom() - amp * 1.15f;
            auto P = [&] (float ph, float v, float t)
            {
                const float s = 1.0f - 0.12f * t;
                return juce::Point<float> (fx0 + t * depthX + ph * fw * s,
                                           cy0 - t * depthY - v * amp * s);
            };

            // static part (screen, floor, frame stack) rendered once into an image
            const float floorV = -1.12f;
            const float sc = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
            if (cacheTable != table || cacheOn != on || cacheW != getWidth() || cacheH != getHeight() || std::abs (cacheScale - sc) > 0.01f)
            {
                cacheTable = table; cacheOn = on; cacheW = getWidth(); cacheH = getHeight(); cacheScale = sc;
                cache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * sc)), juce::jmax (1, juce::roundToInt ((float) getHeight() * sc)), true);
                juce::Graphics cg (cache);
                cg.addTransform (juce::AffineTransform::scale (sc));
                paintStatic (cg, r, on, ac, F, P, floorV);
            }
            g.drawImage (cache, r);

            auto wavePath = [&] (int frame, float t, bool warped, bool closed)
            {
                juce::Path path;
                const float* d = table->get (frame, 0);
                const int N = 128;
                for (int i = 0; i <= N; ++i)
                {
                    const float ph = (float) i / (float) N;
                    float v;
                    if (warped) { const float w = warpPhase (ph); v = w < 0 ? 0.0f : d[(int) (w * wax::tableSize) & wax::tableMask]; }
                    else v = d[(int) (ph * wax::tableSize) & wax::tableMask];
                    const auto pt = P (ph, v, t);
                    if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
                }
                if (closed) { path.lineTo (P (1.0f, floorV, t)); path.lineTo (P (0.0f, floorV, t)); path.closeSubPath(); }
                return path;
            };

            const float fpos = key[0] * 0.01f;
            const int cur = juce::roundToInt (fpos * (float) (F - 1));
            const float tCur = fpos;
            const int layers = juce::jmin (F, 30);
            bool curDrawn = false;
            auto drawCurrent = [&]
            {
                // read plane through the current frame
                juce::Path plane;
                plane.startNewSubPath (P (0.0f, 1.05f, tCur)); plane.lineTo (P (1.0f, 1.05f, tCur));
                plane.lineTo (P (1.0f, floorV, tCur)); plane.lineTo (P (0.0f, floorV, tCur)); plane.closeSubPath();
                g.setColour (ac.withAlpha (0.05f)); g.fillPath (plane);
                g.setColour (ac.withAlpha (0.22f)); g.strokePath (plane, juce::PathStrokeType (0.8f));
                auto solid = wavePath (cur, tCur, true, true);
                const auto top = P (0.0f, 1.0f, tCur), bot = P (0.0f, floorV, tCur);
                g.setGradientFill (juce::ColourGradient (ac.withAlpha (on ? 0.45f : 0.12f), top.x, top.y, col::bg0.withAlpha (0.95f), bot.x, bot.y, false));
                g.fillPath (solid);
                glowPath (g, wavePath (cur, tCur, true, false), on ? ac.brighter (0.2f) : ac, 2.2f);
                // reflection on the floor
                juce::Path refl = wavePath (cur, tCur, true, false);
                const float fy = P (0.0f, floorV, tCur).y;
                refl.applyTransform (juce::AffineTransform::verticalFlip (fy * 2.0f).scaled (1.0f, 0.35f, 0.0f, fy));
                g.setColour (ac.withAlpha (0.10f));
                g.strokePath (refl, juce::PathStrokeType (1.2f));
                curDrawn = true;
            };

            juce::ignoreUnused (layers);
            if (! curDrawn) drawCurrent();

            // frame ruler along the depth axis
            for (int i = 0; i < F; ++i)
            {
                const float t = F > 1 ? (float) i / (float) (F - 1) : 0.0f;
                const auto a = P (1.0f, floorV, t) + juce::Point<float> (6.0f, 0.0f);
                const bool major = i % 4 == 0;
                g.setColour (i == cur ? ac : col::muted.withAlpha (major ? 0.8f : 0.4f));
                g.drawLine (a.x, a.y, a.x + (major || i == cur ? 7.0f : 4.0f), a.y, i == cur ? 2.0f : 1.0f);
            }
            {
                const auto a = P (1.0f, floorV, tCur) + juce::Point<float> (16.0f, 0.0f);
                juce::Path tri; tri.addTriangle (a.x, a.y, a.x + 6.0f, a.y - 4.0f, a.x + 6.0f, a.y + 4.0f);
                g.setColour (ac); g.fillPath (tri);
            }

            g.setFont (font (9.5f, true, 0.2f));
            g.setColour (ac);
            g.drawText (table->name.toUpperCase(), r.reduced (14.0f, 8.0f), juce::Justification::topLeft, false);
            g.setFont (mono (10.5f));
            g.setColour (col::muted);
            const auto warpName = wax::warpNames()[(int) key[1]];
            g.drawText ("FRM " + juce::String (cur + 1).paddedLeft ('0', 2) + "/" + juce::String (F) + (key[1] > 0.5f ? "  " + warpName.toUpperCase() : juce::String()),
                        r.reduced (14.0f, 8.0f), juce::Justification::topRight, false);

            // unison spread: one bar per voice, placed by detune, height by blend, spread by width
            {
                auto u = uniStrip.reduced (2.0f, 3.0f);
                g.setColour (juce::Colours::white.withAlpha (0.03f));
                g.fillRoundedRectangle (u, 4.0f);
                const int n = juce::jmax (1, (int) key[4]);
                const float det = key[5] * 0.01f, blend = key[6] * 0.01f, width = key[7] * 0.01f;
                const float cx = u.getCentreX(), half = u.getWidth() * 0.5f - 46.0f;
                g.setColour (col::muted.withAlpha (0.35f));
                g.drawVerticalLine (juce::roundToInt (cx), u.getY() + 2.0f, u.getBottom() - 2.0f);
                for (int i = 0; i < n; ++i)
                {
                    const float pos = n == 1 ? 0.0f : (float) i / (float) (n - 1) * 2.0f - 1.0f;
                    const float x = cx + pos * half * (0.15f + 0.85f * det);
                    const bool centre = std::abs (pos) < 0.34f || n == 1;
                    const float h = (u.getHeight() - 6.0f) * (centre ? 1.0f - 0.6f * blend : 0.35f + 0.65f * blend);
                    const float pan = pos * width;
                    const auto c = ac.interpolatedWith (col::cyan, std::abs (pan) * 0.7f);
                    g.setColour (c.withAlpha (0.25f));
                    g.fillRect (x - 2.5f, u.getBottom() - 3.0f - h, 5.0f, h);
                    g.setColour (c);
                    g.fillRect (x - 0.75f, u.getBottom() - 3.0f - h, 1.5f, h);
                }
                g.setFont (mono (9.5f));
                g.setColour (col::muted);
                g.drawText ("UNI " + juce::String (n), u.withTrimmedLeft (6.0f), juce::Justification::centredLeft, false);
                g.drawText ("W " + juce::String ((int) key[7]) + "%", u.withTrimmedRight (6.0f), juce::Justification::centredRight, false);
            }
            if (key[8] > 0.5f && on)   // a note is sounding
            {
                g.setColour (ac);
                g.fillEllipse (r.getRight() - 14.0f, r.getBottom() - 40.0f, 5.0f, 5.0f);
            }
        }

    private:
        WaxXpertAudioProcessor& proc;
        int osc;
        juce::String pre;
        const wax::Wavetable* table = nullptr;
        juce::Image cache;
        unsigned tick = 0;
        const wax::Wavetable* cacheTable = nullptr;
        bool cacheOn = false;
        int cacheW = 0, cacheH = 0;
        float cacheScale = 0.0f;
        std::array<float, 9> key { -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    };

    //==========================================================================
    class FilterView final : public juce::Component
    {
    public:
        FilterView (WaxXpertAudioProcessor& p, int f) : proc (p), index (f), pre ("f" + juce::String (f + 1)) {}

        void refresh()
        {
            auto& s = proc.getValueTreeState();
            const auto& live = proc.getLive();
            const int d0 = index == 0 ? wax::DF1Cut : wax::DF2Cut;
            const float cutN = wax::normFromCutoff (pv (s, pre + "Cut"))
                               + (live.active.load() ? live.mod[(size_t) d0].load() + live.env[1].load() * pv (s, pre + "Env") * 0.01f : 0.0f);
            const std::array<float, 5> k { pv (s, pre + "Type"), wax::cutoffFromNorm (cutN), pv (s, pre + "Res"), pv (s, pre + "Mix"), pv (s, pre + "On") };
            if (k != key) { key = k; repaint(); }
        }

        float magnitudeDb (float hz) const
        {
            using C = std::complex<float>;
            const int type = (int) key[0];
            const float fc = key[1], res = key[2] * 0.01f, mix = key[3] * 0.01f;
            const C s (0.0f, hz / fc);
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
                case 9: case 10:
                {
                    const float fb = (type == 9 ? 1.0f : -1.0f) * res * 0.97f;
                    h = 0.6f / (C (1.0f) - fb * std::exp (C (0.0f, -juce::MathConstants<float>::twoPi * hz / fc)));
                    break;
                }
                case 11:
                {
                    static const float F[5][3] { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 2950 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
                    const float sp = juce::jlimit (0.0f, 0.9999f, wax::normFromCutoff (fc)) * 4.0f;
                    const int i = (int) sp; const float fr = sp - (float) i;
                    const float q = (2.0f - 1.9f * (0.4f + 0.6f * res)) * 0.35f;
                    h = 0.0f;
                    for (int j = 0; j < 3; ++j)
                    {
                        const C sj (0.0f, hz / (F[i][j] + fr * (F[i + 1][j] - F[i][j])));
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
            auto plot = r.reduced (8.0f, 8.0f);
            juce::Path path;
            for (int i = 0; i <= 160; ++i)
            {
                const float n = (float) i / 160.0f;
                const float db = juce::jlimit (-30.0f, 24.0f, magnitudeDb (wax::cutoffFromNorm (n)));
                const float x = plot.getX() + n * plot.getWidth(), y = plot.getY() + plot.getHeight() * (24.0f - db) / 54.0f;
                if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
            }
            const bool on = key[4] > 0.5f;
            auto fill = path;
            fill.lineTo (plot.getRight(), plot.getBottom()); fill.lineTo (plot.getX(), plot.getBottom()); fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (col::neon.withAlpha (on ? 0.26f : 0.05f), 0, plot.getY(), col::neon.withAlpha (0.0f), 0, plot.getBottom(), false));
            g.fillPath (fill);
            glowPath (g, path, on ? col::neon : col::muted, 1.7f);
            const float cx = plot.getX() + wax::normFromCutoff (key[1]) * plot.getWidth();
            g.setColour (col::neon.withAlpha (on ? 0.35f : 0.1f));
            g.drawVerticalLine (juce::roundToInt (cx), plot.getY(), plot.getBottom());
        }

    private:
        WaxXpertAudioProcessor& proc;
        int index;
        juce::String pre;
        std::array<float, 5> key { -1, -1, -1, -1, -1 };
    };

    //==========================================================================
    /** Sets a parameter from a plain value, inside a host gesture the caller opened. */
    void setPlain (juce::AudioProcessorValueTreeState& s, const juce::String& id, float v)
    {
        if (auto* p = s.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (v)));
    }
    void gesture (juce::AudioProcessorValueTreeState& s, const juce::String& id, bool begin)
    {
        if (auto* p = s.getParameter (id)) { if (begin) p->beginChangeGesture(); else p->endChangeGesture(); }
    }

    //==========================================================================
    /** Envelope with handles: drag the corners for times and sustain, drag the dots on the slopes to bend them. */
    class EnvView final : public juce::Component
    {
    public:
        EnvView (WaxXpertAudioProcessor& p, int e) : proc (p), state (p.getValueTreeState()), index (e), pre ("e" + juce::String (e + 1))
        {
            setRepaintsOnMouseActivity (true);
        }

        void refresh()
        {
            std::array<float, 9> k {};
            for (size_t i = 0; i < 8; ++i) k[i] = pv (state, pre + ids[i]);
            k[8] = proc.getLive().active.load() ? proc.getLive().env[(size_t) index].load() : -1.0f;
            if (k != key) { key = k; repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            screen (g, getLocalBounds().toFloat());
            const auto G = geo();
            const float ac = key[5] * 0.01f, dc = key[6] * 0.01f, rc = key[7] * 0.01f, sus = key[3] * 0.01f;
            juce::Path p;
            p.startNewSubPath (G.x[0], yOf (G, 0.0f));
            for (int i = 1; i <= 40; ++i) { const float t = (float) i / 40.0f; p.lineTo (G.x[0] + t * (G.x[1] - G.x[0]), yOf (G, wax::Env::curve (t, -ac))); }
            p.lineTo (G.x[2], yOf (G, 1.0f));
            for (int i = 1; i <= 40; ++i) { const float t = (float) i / 40.0f; p.lineTo (G.x[2] + t * (G.x[3] - G.x[2]), yOf (G, 1.0f - (1.0f - sus) * wax::Env::curve (t, dc))); }
            p.lineTo (G.x[4], yOf (G, sus));
            for (int i = 1; i <= 40; ++i) { const float t = (float) i / 40.0f; p.lineTo (G.x[4] + t * (G.x[5] - G.x[4]), yOf (G, sus * (1.0f - wax::Env::curve (t, rc)))); }
            auto fill = p;
            fill.lineTo (G.x[5], G.plot.getBottom()); fill.lineTo (G.x[0], G.plot.getBottom()); fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (col::neon.withAlpha (0.20f), 0, G.plot.getY(), col::neon.withAlpha (0.0f), 0, G.plot.getBottom(), false));
            g.fillPath (fill);
            // stage guides
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            for (int i = 1; i <= 4; ++i) g.drawVerticalLine (juce::roundToInt (G.x[i]), G.plot.getY(), G.plot.getBottom());
            glowPath (g, p, col::neon, 1.6f);

            // handles
            for (int h = NAtt; h <= CRel; ++h)
            {
                if (! usable (G, h)) continue;
                const auto pt = handlePos (G, h);
                const bool on = h == hover || h == dragging;
                if (h <= NRel)
                {
                    g.setColour (juce::Colours::black); g.fillEllipse (pt.x - 5.0f, pt.y - 5.0f, 10.0f, 10.0f);
                    g.setColour (on ? col::neon : col::neon.withAlpha (0.8f)); g.drawEllipse (pt.x - 4.5f, pt.y - 4.5f, 9.0f, 9.0f, 1.6f);
                    if (on) { g.setColour (col::neon.withAlpha (0.25f)); g.fillEllipse (pt.x - 9.0f, pt.y - 9.0f, 18.0f, 18.0f); }
                }
                else
                {
                    g.setColour (on ? col::neon : juce::Colour (0xffa9b0b6));
                    g.fillEllipse (pt.x - 3.0f, pt.y - 3.0f, 6.0f, 6.0f);
                }
            }
            if (key[8] >= 0.0f)   // live level of the newest voice
            {
                const float y = yOf (G, key[8]);
                g.setColour (juce::Colours::white.withAlpha (0.35f));
                g.drawHorizontalLine (juce::roundToInt (y), G.plot.getX(), G.plot.getRight());
            }
            // read-out of the handle under the mouse
            const int h = dragging != None ? dragging : hover;
            g.setFont (mono (10.5f));
            if (h != None)
            {
                auto ps = paramsFor (h);
                juce::String txt;
                for (auto& id : ps)
                    if (auto* prm = state.getParameter (pre + id)) txt << prm->getName (32).fromFirstOccurrenceOf (" ", false, false).toUpperCase() << " " << prm->getCurrentValueAsText() << "   ";
                g.setColour (col::neon);
                g.drawText (txt.trim(), getLocalBounds().reduced (10, 6), juce::Justification::topRight, false);
            }
            else
            {
                g.setColour (col::muted);
                g.drawText ("DRAG POINTS  -  DOTS BEND THE CURVE", getLocalBounds().reduced (10, 6), juce::Justification::topRight, false);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = hit (e.position);
            if (h != hover) { hover = h; setMouseCursor (h == None ? juce::MouseCursor::NormalCursor : juce::MouseCursor::DraggingHandCursor); repaint(); }
        }
        void mouseExit (const juce::MouseEvent&) override { hover = None; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragging = hit (e.position);
            if (dragging == None) return;
            for (auto& id : paramsFor (dragging)) gesture (state, pre + id, true);
            startY = e.position.y;
            startCurve = dragging == CAtt ? key[5] : (dragging == CDec ? key[6] : key[7]);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging == None) return;
            const auto G = geo();
            auto timeFrom = [&] (const char* id, float px, float frac)
            {
                const float tmax = visibleMax (id);
                const float n = juce::jlimit (0.0f, 1.0f, px / (frac * G.plot.getWidth()));
                setPlain (state, pre + id, tmax * n * n * n);
            };
            switch (dragging)
            {
                case NAtt: timeFrom ("Att", e.position.x - G.x[0], fA); break;
                case NHold: timeFrom ("Hold", e.position.x - G.x[1], fH); break;
                case NDec:
                    timeFrom ("Dec", e.position.x - G.x[2], fD);
                    setPlain (state, pre + "Sus", juce::jlimit (0.0f, 100.0f, (G.plot.getBottom() - e.position.y) / G.plot.getHeight() * 100.0f));
                    break;
                case NRel: timeFrom ("Rel", e.position.x - G.x[4], fR); break;
                case CAtt: case CDec: case CRel:
                {
                    const float v = juce::jlimit (-100.0f, 100.0f, startCurve + (e.position.y - startY) * 1.4f);
                    setPlain (state, pre + (dragging == CAtt ? "ACurve" : (dragging == CDec ? "DCurve" : "RCurve")), v);
                    break;
                }
                default: break;
            }
            refresh();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragging != None) for (auto& id : paramsFor (dragging)) gesture (state, pre + id, false);
            dragging = None;
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int h = hit (e.position);
            if (h >= CAtt)
            {
                const juce::String id = pre + (h == CAtt ? "ACurve" : (h == CDec ? "DCurve" : "RCurve"));
                gesture (state, id, true); setPlain (state, id, 0.0f); gesture (state, id, false);
                refresh();
            }
        }

    private:
        enum Handle { None = -1, NAtt, NHold, NDec, NRel, CAtt, CDec, CRel };
        static constexpr const char* ids[8] { "Att", "Hold", "Dec", "Sus", "Rel", "ACurve", "DCurve", "RCurve" };
        static constexpr float fA = 0.22f, fH = 0.12f, fD = 0.22f, fS = 0.10f, fR = 0.24f;
        struct Geo { juce::Rectangle<float> plot; float x[6]; };

        Geo geo() const
        {
            Geo G;
            G.plot = getLocalBounds().toFloat().reduced (14.0f, 22.0f).withTrimmedBottom (-10.0f);
            const float W = G.plot.getWidth();
            auto seg = [&] (const char* id, float t, float frac)
            {
                return frac * W * std::cbrt (juce::jlimit (0.0f, 1.0f, t / visibleMax (id)));
            };
            G.x[0] = G.plot.getX();
            G.x[1] = G.x[0] + seg ("Att", key[0], fA);
            G.x[2] = G.x[1] + seg ("Hold", key[1], fH);
            G.x[3] = G.x[2] + seg ("Dec", key[2], fD);
            G.x[4] = G.x[3] + fS * W;
            G.x[5] = G.x[4] + seg ("Rel", key[4], fR);
            return G;
        }
        static float yOf (const Geo& G, float lvl) { return G.plot.getBottom() - lvl * G.plot.getHeight(); }
        /** A bend dot only shows when its slope is wide enough to grab. */
        static bool usable (const Geo& G, int h)
        {
            if (h == CAtt) return G.x[1] - G.x[0] > 16.0f;
            if (h == CDec) return G.x[3] - G.x[2] > 16.0f;
            if (h == CRel) return G.x[5] - G.x[4] > 16.0f;
            return true;
        }
        /** Time shown at the full width of a stage: longer settings stay on the knobs. */
        static float visibleMax (const juce::String& id) { return id == "Hold" ? 2.0f : 4.0f; }

        juce::Point<float> handlePos (const Geo& G, int h) const
        {
            const float ac = key[5] * 0.01f, dc = key[6] * 0.01f, rc = key[7] * 0.01f, sus = key[3] * 0.01f;
            switch (h)
            {
                case NAtt: return { G.x[1], yOf (G, 1.0f) };
                case NHold: return { G.x[2], yOf (G, 1.0f) };
                case NDec: return { G.x[3], yOf (G, sus) };
                case NRel: return { G.x[5], yOf (G, 0.0f) };
                case CAtt: return { 0.5f * (G.x[0] + G.x[1]), yOf (G, wax::Env::curve (0.5f, -ac)) };
                case CDec: return { 0.5f * (G.x[2] + G.x[3]), yOf (G, 1.0f - (1.0f - sus) * wax::Env::curve (0.5f, dc)) };
                case CRel: return { 0.5f * (G.x[4] + G.x[5]), yOf (G, sus * (1.0f - wax::Env::curve (0.5f, rc))) };
                default: return {};
            }
        }

        int hit (juce::Point<float> m) const
        {
            const auto G = geo();
            int best = None; float bestD = 10.0f;
            for (int h = NAtt; h <= CRel; ++h)
            {
                if (! usable (G, h)) continue;
                const float d = handlePos (G, h).getDistanceFrom (m) + (h >= CAtt ? 2.0f : 0.0f);   // corners win ties
                if (d < bestD) { bestD = d; best = h; }
            }
            return best;
        }

        static juce::StringArray paramsFor (int h)
        {
            switch (h)
            {
                case NAtt: return { "Att" };
                case NHold: return { "Hold" };
                case NDec: return { "Dec", "Sus" };
                case NRel: return { "Rel" };
                case CAtt: return { "ACurve" };
                case CDec: return { "DCurve" };
                case CRel: return { "RCurve" };
                default: return {};
            }
        }

        WaxXpertAudioProcessor& proc;
        juce::AudioProcessorValueTreeState& state;
        int index;
        juce::String pre;
        std::array<float, 9> key {};
        int hover = None, dragging = None;
        float startY = 0.0f, startCurve = 0.0f;
    };

    //==========================================================================
    /** LFO cycle you can draw: click to add a point, drag points, drag the small dots to bend a segment,
        double-click a point to delete it, right-click for starting shapes and the grid. */
    class LfoView final : public juce::Component
    {
    public:
        LfoView (WaxXpertAudioProcessor& p, int l) : proc (p), state (p.getValueTreeState()), index (l), pre ("l" + juce::String (l + 1))
        {
            setRepaintsOnMouseActivity (true);
        }

        int grid = 8;

        void refresh()
        {
            const auto& live = proc.getLive();
            float shapeSum = 0.0f;
            for (auto& pt : proc.getLfoShape (index).pts) shapeSum += pt.x * 3.1f + pt.y * 7.7f + pt.curve * 13.3f;
            const std::array<float, 8> k { pv (state, pre + "Shape"), pv (state, pre + "Uni"), pv (state, pre + "Sync"), pv (state, pre + "Rate"),
                                           live.lfoPhase[(size_t) index].load(), live.lfo[(size_t) index].load(), shapeSum, (float) proc.getLfoShape (index).pts.size() };
            if (k != key) { key = k; repaint(); }
        }

        bool isCustom() const { return (int) key[0] == customShape; }

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            screen (g, r);
            const auto plot = plotRect();
            // grid
            for (int i = 1; i < juce::jmax (1, grid); ++i)
            {
                const float x = plot.getX() + plot.getWidth() * (float) i / (float) grid;
                g.setColour (col::neon.withAlpha (i * 4 % grid == 0 ? 0.10f : 0.05f));
                g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            }
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawHorizontalLine (juce::roundToInt (plot.getCentreY()), plot.getX(), plot.getRight());

            const auto& sh = proc.getLfoShape (index);
            static const float rnd[] { 0.3f, -0.7f, 0.9f, -0.2f, 0.5f, -0.9f, 0.1f, 0.7f, -0.4f };
            juce::Path p;
            for (int i = 0; i <= 300; ++i)
            {
                const float t = (float) i / 300.0f;
                const int seg = (int) (t * 8.0f);
                const float v = isCustom() ? sh.valueAt (t) : wax::Lfo::shape ((int) key[0], t, rnd[seg % 9], rnd[seg % 9], rnd[(seg + 1) % 9]);
                const juce::Point<float> pt (plot.getX() + t * plot.getWidth(), yOf (plot, v));
                if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            auto fill = p;
            fill.lineTo (plot.getRight(), plot.getCentreY()); fill.lineTo (plot.getX(), plot.getCentreY()); fill.closeSubPath();
            g.setColour (col::neon.withAlpha (0.10f)); g.fillPath (fill);
            glowPath (g, p, col::neon, 1.6f);

            if (isCustom())
            {
                for (size_t i = 0; i + 1 < sh.pts.size(); ++i)
                    if (auto c = curveHandle (plot, sh, (int) i); c.x > -1.0f)
                    {
                        const bool on = hoverCurve == (int) i || dragCurve == (int) i;
                        g.setColour (on ? col::neon : juce::Colour (0xffa9b0b6));
                        g.fillEllipse (c.x - 2.8f, c.y - 2.8f, 5.6f, 5.6f);
                    }
                for (size_t i = 0; i < sh.pts.size(); ++i)
                {
                    const auto pt = pointPos (plot, sh.pts[i]);
                    const bool on = hoverPoint == (int) i || dragPoint == (int) i;
                    g.setColour (juce::Colours::black); g.fillEllipse (pt.x - 5.0f, pt.y - 5.0f, 10.0f, 10.0f);
                    g.setColour (col::neon); g.drawEllipse (pt.x - 4.5f, pt.y - 4.5f, 9.0f, 9.0f, 1.6f);
                    if (on) { g.setColour (col::neon.withAlpha (0.25f)); g.fillEllipse (pt.x - 9.0f, pt.y - 9.0f, 18.0f, 18.0f); }
                }
            }
            // playhead
            const float ph = key[4] - std::floor (key[4]);
            const float px = plot.getX() + ph * plot.getWidth();
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            g.drawVerticalLine (juce::roundToInt (px), plot.getY(), plot.getBottom());
            const float lv = key[1] > 0.5f ? key[5] * 2.0f - 1.0f : key[5];
            const float py = yOf (plot, lv);
            g.setColour (col::neon.withAlpha (0.3f)); g.fillEllipse (px - 6.0f, py - 6.0f, 12.0f, 12.0f);
            g.setColour (juce::Colours::white); g.fillEllipse (px - 2.5f, py - 2.5f, 5.0f, 5.0f);

            g.setFont (mono (10.5f));
            g.setColour (col::muted);
            const int sync = (int) key[2];
            g.drawText ((sync == 0 ? juce::String (key[3], 2) + " Hz" : wax::syncNames()[sync]) + (key[1] > 0.5f ? "  UNI" : ""),
                        r.reduced (10.0f, 5.0f), juce::Justification::topRight, false);
            g.drawText (isCustom() ? "DRAW  -  CLICK ADDS  -  DBL-CLICK DELETES  -  RIGHT-CLICK: SHAPES / GRID"
                                   : wax::lfoShapeNames()[(int) key[0]].toUpperCase() + "  -  CLICK TO DRAW YOUR OWN",
                        r.reduced (10.0f, 5.0f), juce::Justification::topLeft, false);
            g.drawText (grid > 0 ? "GRID " + juce::String (grid) : "GRID OFF", r.reduced (10.0f, 5.0f), juce::Justification::bottomRight, false);
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            int hp = -1, hc = -1;
            if (isCustom()) { hp = hitPoint (e.position); if (hp < 0) hc = hitCurve (e.position); }
            if (hp != hoverPoint || hc != hoverCurve) { hoverPoint = hp; hoverCurve = hc; repaint(); }
            setMouseCursor (hp >= 0 || hc >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor);
        }
        void mouseExit (const juce::MouseEvent&) override { hoverPoint = hoverCurve = -1; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { showMenu(); return; }
            ensureCustom();
            edit = proc.getLfoShape (index);
            dragPoint = hitPoint (e.position);
            dragCurve = dragPoint < 0 ? hitCurve (e.position) : -1;
            if (dragPoint < 0 && dragCurve < 0)   // click on empty space: new point, then drag it
            {
                const auto plot = plotRect();
                const float x = snapX ((e.position.x - plot.getX()) / plot.getWidth(), e.mods);
                const float y = juce::jlimit (-1.0f, 1.0f, (plot.getCentreY() - e.position.y) / (plot.getHeight() * 0.5f));
                size_t at = 1;
                while (at < edit.pts.size() && edit.pts[at].x < x) ++at;
                edit.pts.insert (edit.pts.begin() + (long) at, { juce::jlimit (0.0005f, 0.9995f, x), y, 0.0f });
                dragPoint = (int) at;
                push();
            }
            if (dragCurve >= 0) { startY = e.position.y; startCurve = edit.pts[(size_t) dragCurve].curve; }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const auto plot = plotRect();
            if (dragPoint >= 0)
            {
                auto& pt = edit.pts[(size_t) dragPoint];
                pt.y = juce::jlimit (-1.0f, 1.0f, (plot.getCentreY() - e.position.y) / (plot.getHeight() * 0.5f));
                if (dragPoint > 0 && dragPoint < (int) edit.pts.size() - 1)
                {
                    const float lo = edit.pts[(size_t) dragPoint - 1].x, hi = edit.pts[(size_t) dragPoint + 1].x;
                    pt.x = juce::jlimit (lo + 0.0005f, hi - 0.0005f, snapX ((e.position.x - plot.getX()) / plot.getWidth(), e.mods));
                }
                push();
            }
            else if (dragCurve >= 0)
            {
                const auto& a = edit.pts[(size_t) dragCurve];
                const auto& b = edit.pts[(size_t) dragCurve + 1];
                const float dir = b.y >= a.y ? 1.0f : -1.0f;
                edit.pts[(size_t) dragCurve].curve = juce::jlimit (-1.0f, 1.0f, startCurve - (e.position.y - startY) / 70.0f * dir);
                push();
            }
        }

        void mouseUp (const juce::MouseEvent&) override { dragPoint = dragCurve = -1; repaint(); }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (! isCustom()) return;
            edit = proc.getLfoShape (index);
            const int hp = hitPoint (e.position);
            if (hp > 0 && hp < (int) edit.pts.size() - 1) { edit.pts.erase (edit.pts.begin() + hp); push(); return; }
            const int hc = hitCurve (e.position);
            if (hc >= 0) { edit.pts[(size_t) hc].curve = 0.0f; push(); }
        }

    private:
        static constexpr int customShape = 10;

        juce::Rectangle<float> plotRect() const { return getLocalBounds().toFloat().reduced (14.0f, 22.0f); }
        static float yOf (juce::Rectangle<float> plot, float v) { return plot.getCentreY() - v * plot.getHeight() * 0.5f; }
        static juce::Point<float> pointPos (juce::Rectangle<float> plot, const wax::LfoShape::Pt& p) { return { plot.getX() + p.x * plot.getWidth(), yOf (plot, p.y) }; }
        static juce::Point<float> curveHandle (juce::Rectangle<float> plot, const wax::LfoShape& sh, int i)
        {
            const auto& a = sh.pts[(size_t) i]; const auto& b = sh.pts[(size_t) i + 1];
            if ((b.x - a.x) * plot.getWidth() < 14.0f || std::abs (b.y - a.y) < 0.02f) return { -2.0f, -2.0f };
            const float y = a.y + (b.y - a.y) * wax::LfoShape::bend (0.5f, a.curve);
            return { plot.getX() + 0.5f * (a.x + b.x) * plot.getWidth(), yOf (plot, y) };
        }
        int hitPoint (juce::Point<float> m) const
        {
            const auto& sh = proc.getLfoShape (index);
            const auto plot = plotRect();
            for (size_t i = 0; i < sh.pts.size(); ++i) if (pointPos (plot, sh.pts[i]).getDistanceFrom (m) < 8.0f) return (int) i;
            return -1;
        }
        int hitCurve (juce::Point<float> m) const
        {
            const auto& sh = proc.getLfoShape (index);
            const auto plot = plotRect();
            for (size_t i = 0; i + 1 < sh.pts.size(); ++i)
                if (auto c = curveHandle (plot, sh, (int) i); c.x > -1.0f && c.getDistanceFrom (m) < 7.0f) return (int) i;
            return -1;
        }
        float snapX (float x, const juce::ModifierKeys& mods) const
        {
            x = juce::jlimit (0.0f, 1.0f, x);
            if (grid <= 0 || mods.isShiftDown()) return x;   // Shift: free placement
            return std::round (x * (float) grid) / (float) grid;
        }
        void ensureCustom()
        {
            if (isCustom()) return;
            const int s = (int) key[0];
            proc.setLfoShape (index, (s == 6 || s == 7) ? wax::LfoShape() : wax::LfoShape::preset (s));
            const auto id = pre + "Shape";
            gesture (state, id, true); setPlain (state, id, (float) customShape); gesture (state, id, false);
            key[0] = (float) customShape;
        }
        void push() { proc.setLfoShape (index, edit); refresh(); repaint(); }

        void showMenu()
        {
            juce::PopupMenu m, shapes, grids;
            const char* names[] { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Steps", "", "", "Exp Rise", "Exp Fall" };
            for (int i : { 0, 1, 2, 3, 4, 5, 8, 9 }) shapes.addItem (100 + i, names[i]);
            shapes.addItem (199, "Flat");
            for (int gv : { 0, 2, 3, 4, 6, 8, 12, 16, 32 }) grids.addItem (300 + gv, gv == 0 ? juce::String ("Off") : juce::String (gv), true, grid == gv);
            m.addSubMenu ("Start from", shapes);
            m.addSubMenu ("Grid", grids);
            m.addItem (400, "Mirror vertically", isCustom());
            m.addItem (401, "Reverse", isCustom());
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
            {
                if (r >= 300 && r < 400) { grid = r - 300; repaint(); return; }
                if (r == 0) return;
                ensureCustom();
                edit = proc.getLfoShape (index);
                if (r == 199) edit.pts = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } };
                else if (r >= 100 && r < 199) edit = wax::LfoShape::preset (r - 100);
                else if (r == 400) for (auto& pt : edit.pts) { pt.y = -pt.y; }
                else if (r == 401)
                {
                    std::vector<wax::LfoShape::Pt> rev;
                    for (size_t i = edit.pts.size(); i-- > 0;) rev.push_back ({ 1.0f - edit.pts[i].x, edit.pts[i].y, i > 0 ? -edit.pts[i - 1].curve : 0.0f });
                    edit.pts = rev;
                }
                push();
            });
        }

        WaxXpertAudioProcessor& proc;
        juce::AudioProcessorValueTreeState& state;
        int index;
        juce::String pre;
        std::array<float, 8> key {};
        wax::LfoShape edit;
        int hoverPoint = -1, hoverCurve = -1, dragPoint = -1, dragCurve = -1;
        float startY = 0.0f, startCurve = 0.0f;
    };

    //==========================================================================
    class NoiseView final : public juce::Component
    {
    public:
        explicit NoiseView (WaxXpertAudioProcessor& p) : state (p.getValueTreeState()) {}
        void refresh()
        {
            const std::array<float, 3> k { pv (state, "noiseType"), pv (state, "noiseColor"), pv (state, "noiseOn") };
            if (k != key) { key = k; repaint(); }
        }
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            screen (g, r, false);
            const auto plot = r.reduced (8.0f, 6.0f);
            juce::Random rnd (77 + (int) key[0]);
            const float smooth = 0.02f + 0.9f * key[1] * 0.01f;
            float y = 0.0f;
            juce::Path p;
            for (int i = 0; i <= 160; ++i)
            {
                const float target = rnd.nextFloat() * 2.0f - 1.0f;
                y += (target - y) * (1.0f - smooth);
                const juce::Point<float> pt (plot.getX() + plot.getWidth() * (float) i / 160.0f, plot.getCentreY() - y * plot.getHeight() * 0.45f);
                if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            glowPath (g, p, key[2] > 0.5f ? col::neon : col::muted, 1.0f);
        }
    private:
        juce::AudioProcessorValueTreeState& state;
        std::array<float, 3> key { -1, -1, -1 };
    };

    //==========================================================================
    class ScopeView final : public juce::Component
    {
    public:
        explicit ScopeView (WaxXpertAudioProcessor& p) : proc (p) { ring.assign (4096, 0.0f); setOpaque (true); }

        void refresh()
        {
            float tmp[2048];
            int got;
            bool fresh = false;
            while ((got = proc.getScopeFifo().pull (tmp, 2048)) > 0)
                for (int i = 0; i < got; ++i) { ring[(size_t) writePos] = tmp[i]; writePos = (writePos + 1) & 4095; fresh = true; }
            const int k = juce::roundToInt (proc.getCpuLoad() * 1000.0f) * 64 + proc.getActiveVoices();
            if (fresh || k != lastKey) { lastKey = k; repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.fillAll (juce::Colour (0xff0f1113));
            screen (g, r);
            auto plot = r.reduced (8.0f, 6.0f).withTrimmedRight (74.0f);
            const int span = 768;
            int start = (writePos - span - 1024 + 8192) & 4095;
            for (int i = 0; i < 1024; ++i)
                if (ring[(size_t) ((start + i) & 4095)] <= 0.0f && ring[(size_t) ((start + i + 1) & 4095)] > 0.0f) { start = (start + i + 1) & 4095; break; }
            juce::Path p;
            for (int i = 0; i < span; i += 3)
            {
                const float v = juce::jlimit (-1.0f, 1.0f, ring[(size_t) ((start + i) & 4095)]);
                const float x = plot.getX() + (float) i / (float) span * plot.getWidth(), y = plot.getCentreY() - v * plot.getHeight() * 0.48f;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            glowPath (g, p, col::neon, 1.3f);
            auto info = r.removeFromRight (78.0f).reduced (6.0f, 7.0f);
            const float cpu = proc.getCpuLoad() * 100.0f;
            auto top = info.removeFromTop (info.getHeight() * 0.5f);
            g.setFont (mono (10.0f));
            g.setColour (col::muted);
            g.drawText ("VOX", top, juce::Justification::centredLeft, false);
            g.drawText ("DSP", info, juce::Justification::centredLeft, false);
            g.setColour (col::text);
            g.drawText (juce::String (proc.getActiveVoices()), top, juce::Justification::centredRight, false);
            g.setColour (cpu > 60.0f ? col::hot : col::neon);
            g.drawText (juce::String (cpu, 1) + "%", info, juce::Justification::centredRight, false);
        }

    private:
        WaxXpertAudioProcessor& proc;
        std::vector<float> ring;
        int writePos = 0, lastKey = -1;
    };

    class OutMeter final : public juce::Component
    {
    public:
        OutMeter (WaxXpertAudioProcessor& p, bool follow = false) : proc (p), follower (follow) {}
        static inline float lastPeak = 0.0f;   // the header meter takes the peak; followers mirror it
        void refresh()
        {
            const float pk = follower ? lastPeak : (lastPeak = proc.takeOutputPeak());
            const float db = pk > 1.0e-5f ? 20.0f * std::log10 (pk) : -80.0f;
            level = juce::jmax (db, level - 1.5f);
            if (db > hold) { hold = db; holdFrames = 40; } else if (--holdFrames < 0) hold = juce::jmax (level, hold - 0.8f);
            const int k = juce::roundToInt (juce::jmax (-60.0f, level) * 2.0f) * 1000 + juce::roundToInt (juce::jmax (-60.0f, hold) * 2.0f);
            if (k != lastKey) { lastKey = k; repaint(); }
        }
        int lastKey = -99999;
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            screen (g, r);
            const bool vertical = r.getHeight() > r.getWidth() * 1.5f;
            auto bar = vertical ? r.reduced (8.0f, 8.0f).withTrimmedBottom (14.0f) : r.reduced (6.0f, 6.0f).withTrimmedBottom (14.0f);
            const int n = vertical ? 22 : 12;
            for (int i = 0; i < n; ++i)
            {
                const float segDb = -48.0f + 50.0f * (float) (i + 1) / (float) n;
                const auto c = segDb > -0.5f ? col::hot : (segDb > -9.0f ? col::lime : col::neon);
                g.setColour (level >= segDb - 50.0f / (float) n ? c : juce::Colours::white.withAlpha (0.05f));
                if (vertical)
                {
                    const float h = bar.getHeight() / (float) n;
                    g.fillRoundedRectangle (bar.getX(), bar.getBottom() - (float) (i + 1) * h + 1.0f, bar.getWidth(), h - 2.0f, 1.5f);
                }
                else
                {
                    const float w = bar.getWidth() / (float) n;
                    g.fillRoundedRectangle (bar.getX() + (float) i * w + 1.0f, bar.getY(), w - 2.0f, bar.getHeight(), 1.5f);
                }
            }
            g.setFont (mono (9.5f));
            g.setColour (hold > -0.5f ? col::hot : col::muted);
            g.drawText (hold <= -79.0f ? "-inf dB" : juce::String (hold, 1) + " dB", r.removeFromBottom (17.0f), juce::Justification::centred, false);
        }
    private:
        WaxXpertAudioProcessor& proc;
        bool follower = false;
        float level = -80.0f, hold = -80.0f;
        int holdFrames = 0;
    };

    //==========================================================================
    //  SYNTH PAGE SECTIONS
    //==========================================================================
    class OscSection final : public Section
    {
    public:
        OscSection (WaxXpertAudioProcessor& p, int o, std::function<void()> onLoad)
            : Section (p, o == 0 ? "OSC A" : "OSC B", o == 0 ? "aOn" : "bOn"), view (p, o)
        {
            const juce::String q = o == 0 ? "a" : "b";
            table = combo (q + "Table");
            warpMode = combo (q + "WarpMode");
            load.setButtonText ("WAV");
            load.getProperties().set ("small", true);
            load.setTooltip ("Load your own wavetable (.wav, frames of 2048 samples)");
            load.onClick = std::move (onLoad);
            addAndMakeVisible (load);
            addAndMakeVisible (view);
            for (auto [id, l, b] : { std::tuple<const char*, const char*, bool> { "Uni", "Unison", false }, { "Detune", "Detune", false }, { "Blend", "Blend", false },
                                     { "Width", "Width", false }, { "Phase", "Phase", false }, { "Rand", "Rand", false } })
                row1.push_back (knob (q + id, l, b));
            for (auto [id, l, b] : { std::tuple<const char*, const char*, bool> { "Pos", "WT Pos", false }, { "Warp", "Warp", false }, { "Oct", "Oct", true },
                                     { "Semi", "Semi", true }, { "Fine", "Fine", true }, { "Pan", "Pan", true }, { "Level", "Level", false } })
                row2.push_back (knob (q + id, l, b));
            f1 = toggle (q + "F1", "F1");
            f2 = toggle (q + "F2", "F2");
            f1->setTooltip ("Send to filter 1"); f2->setTooltip ("Send to filter 2");
        }
        void refresh() override { Section::refresh(); view.refresh(); }
        void resized() override
        {
            placeOn();
            const int w = getWidth();
            f2->setBounds (w - 50, 8, 38, 22);
            f1->setBounds (w - 92, 8, 38, 22);
            table->setBounds (12, 38, 190, 24);
            load.setBounds (206, 38, 46, 24);
            warpMode->setBounds (256, 38, w - 268, 24);
            view.setBounds (12, 68, w - 24, 168);
            int kw = (w - 24) / (int) row1.size();
            for (size_t i = 0; i < row1.size(); ++i) row1[i]->setBounds (12 + (int) i * kw, 242, kw, 60);
            kw = (w - 24) / (int) row2.size();
            for (size_t i = 0; i < row2.size(); ++i) row2[i]->setBounds (12 + (int) i * kw, 300, kw, 60);
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::inkSoft);
            g.setFont (font (8.6f, true, 0.18f));
            g.drawText ("TO FILTER", getWidth() - 160, 13, 64, 12, juce::Justification::centredRight, false);
        }

    private:
        WavetableView view;
        juce::TextButton load;
        juce::ComboBox* table = nullptr, *warpMode = nullptr;
        std::vector<ModKnob*> row1, row2;
        juce::TextButton* f1 = nullptr, *f2 = nullptr;
    };

    class SubSection final : public Section
    {
    public:
        explicit SubSection (WaxXpertAudioProcessor& p) : Section (p, "SUB", "subOn")
        {
            wave = choice ("subWave");
            oct = knob ("subOct", "Oct", true); level = knob ("subLevel", "Level"); pan = knob ("subPan", "Pan", true);
            f1 = toggle ("subF1", "F1"); f2 = toggle ("subF2", "F2");
        }
        void resized() override
        {
            placeOn();
            f2->setBounds (getWidth() - 50, 8, 38, 22); f1->setBounds (getWidth() - 92, 8, 38, 22);
            wave->setBounds (12, 38, getWidth() - 24, 24);
            row ({ oct, level, pan }, 12, 68, (getWidth() - 24) / 3, 76);
        }
    private:
        xui::ChoiceButtons* wave = nullptr;
        ModKnob* oct = nullptr, *level = nullptr, *pan = nullptr;
        juce::TextButton* f1 = nullptr, *f2 = nullptr;
    };

    class NoiseSection final : public Section
    {
    public:
        explicit NoiseSection (WaxXpertAudioProcessor& p) : Section (p, "NOISE", "noiseOn"), view (p)
        {
            type = combo ("noiseType");
            addAndMakeVisible (view);
            color = knob ("noiseColor", "Color"); level = knob ("noiseLevel", "Level"); pan = knob ("noisePan", "Pan", true);
            f1 = toggle ("noiseF1", "F1"); f2 = toggle ("noiseF2", "F2");
        }
        void refresh() override { Section::refresh(); view.refresh(); }
        void resized() override
        {
            placeOn();
            f2->setBounds (getWidth() - 50, 8, 38, 22); f1->setBounds (getWidth() - 92, 8, 38, 22);
            type->setBounds (12, 38, getWidth() - 24, 24);
            view.setBounds (12, 68, getWidth() - 24, 46);
            row ({ color, level, pan }, 12, 118, (getWidth() - 24) / 3, 76);
        }
    private:
        NoiseView view;
        juce::ComboBox* type = nullptr;
        ModKnob* color = nullptr, *level = nullptr, *pan = nullptr;
        juce::TextButton* f1 = nullptr, *f2 = nullptr;
    };

    /** Module with keys along its header that pick which page of controls is shown. */
    class TabbedModSection : public Section
    {
    public:
        TabbedModSection (WaxXpertAudioProcessor& p, juce::String title, juce::StringArray tabNames, bool darkBody, int tabW = 60)
            : Section (p, std::move (title), {}, col::neon, darkBody), chip (0), tabWidth (tabW)
        {
            for (int i = 0; i < tabNames.size(); ++i)
            {
                auto* b = tabs.add (new juce::TextButton (tabNames[i]));
                b->getProperties().set ("small", true);
                b->setRadioGroupId (77);
                b->setClickingTogglesState (true);
                b->onClick = [this, i] { select (i); };
                addAndMakeVisible (b);
            }
            addAndMakeVisible (chip);
        }
        void select (int i)
        {
            current = i;
            tabs[i]->setToggleState (true, juce::dontSendNotification);
            for (size_t s = 0; s < sets.size(); ++s)
                for (auto* c : sets[s]) c->setVisible ((int) s == i);
            chip.setSource (sourceFor (i));
            chip.setVisible (sourceFor (i) != wax::SNone);
            repaint();
        }
        void layoutTabs (int x)
        {
            for (int i = 0; i < tabs.size(); ++i) tabs[i]->setBounds (x + i * (tabWidth + 4), 7, tabWidth, 22);
            chip.setBounds (getWidth() - 100, 7, 88, 22);
        }
        virtual int sourceFor (int) const { return wax::SNone; }

    protected:
        juce::OwnedArray<juce::TextButton> tabs;
        std::vector<std::vector<juce::Component*>> sets;
        SourceChip chip;
        int current = 0, tabWidth;
    };

    /** Env 2 -> cutoff shortcut: a thin bipolar bar above the cutoff knob. Drag, double-click resets. */
    class EnvAmountBar final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        EnvAmountBar (WaxXpertAudioProcessor& p, const juce::String& id)
            : param (*p.getValueTreeState().getParameter (id)),
              att (param, [this] (float v) { value = v; repaint(); }, nullptr)
        {
            att.sendInitialUpdate();
            setTooltip ("Env 2 > Cutoff: how far the filter envelope opens (+) or closes (-) the cutoff");
            setRepaintsOnMouseActivity (true);
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setFont (font (8.4f, true, 0.16f));
            g.setColour (col::inkSoft);
            g.drawText ("ENV 2 > CUT", r.removeFromLeft (74.0f), juce::Justification::centredLeft, false);
            auto val = r.removeFromRight (46.0f);
            auto bar = r.reduced (2.0f, 5.0f);
            g.setColour (juce::Colour (0xff050607)); g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (isMouseOverOrDragging() ? 0.25f : 0.12f)); g.drawRoundedRectangle (bar, 3.0f, 1.0f);
            const float cx = bar.getCentreX(), amt = value / 100.0f;
            g.setColour (juce::Colours::white.withAlpha (0.3f)); g.drawVerticalLine ((int) cx, bar.getY() + 1.0f, bar.getBottom() - 1.0f);
            auto fill = amt >= 0 ? juce::Rectangle<float> (cx, bar.getY() + 2.0f, (bar.getWidth() * 0.5f - 2.0f) * amt, bar.getHeight() - 4.0f)
                                 : juce::Rectangle<float> (cx + (bar.getWidth() * 0.5f - 2.0f) * amt, bar.getY() + 2.0f, -(bar.getWidth() * 0.5f - 2.0f) * amt, bar.getHeight() - 4.0f);
            g.setColour (juce::Colour (0xffff8f3a)); g.fillRect (fill);   // envelope colour
            g.setFont (mono (10.0f));
            g.setColour (std::abs (value) > 0.05f ? juce::Colour (0xffff8f3a) : col::inkSoft);
            g.drawText ((value > 0.05f ? "+" : "") + juce::String (value, 0) + "%", val, juce::Justification::centredRight, false);
        }
        void mouseDown (const juce::MouseEvent& e) override { att.beginGesture(); startValue = value; startX = e.x; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            const float scale = e.mods.isShiftDown() ? 0.2f : 1.0f;
            att.setValueAsPartOfGesture (juce::jlimit (-100.0f, 100.0f, startValue + (float) (e.x - startX) * scale * 200.0f / juce::jmax (40.0f, (float) getWidth() - 120.0f)));
        }
        void mouseUp (const juce::MouseEvent&) override { att.endGesture(); }
        void mouseDoubleClick (const juce::MouseEvent&) override { att.setValueAsCompleteGesture (0.0f); }
    private:
        juce::RangedAudioParameter& param;
        juce::ParameterAttachment att;
        float value = 0.0f, startValue = 0.0f;
        int startX = 0;
    };

    class FilterWindow final : public TabbedModSection
    {
    public:
        explicit FilterWindow (WaxXpertAudioProcessor& p) : TabbedModSection (p, "FILTER", { "F1", "F2" }, false, 40)
        {
            serial = toggle ("fRoute", "SERIAL");
            serial->setTooltip ("Serial: filter 1 feeds filter 2. Off: the two filters run in parallel");
            for (int f = 0; f < 2; ++f)
            {
                const juce::String q = "f" + juce::String (f + 1);
                std::vector<juce::Component*> set;
                auto* on = toggle (q + "On", "ON");
                on->getProperties().set ("ledDot", true);
                set.push_back (on);
                set.push_back (combo (q + "Type"));
                auto* v = views.add (new FilterView (p, f));
                addAndMakeVisible (v);
                set.push_back (v);
                for (auto [id, l] : { std::pair<const char*, const char*> { "Cut", "Cutoff" }, { "Res", "Reso" }, { "Drive", "Drive" }, { "Key", "Key Track" }, { "Mix", "Mix" } })
                    set.push_back (knob (q + id, l));
                auto* envBar = bars.add (new EnvAmountBar (p, q + "Env"));
                addAndMakeVisible (envBar);
                set.push_back (envBar);
                sets.push_back (set);
            }
            select (0);
        }
        void refresh() override { Section::refresh(); views[current]->refresh(); }
        void resized() override
        {
            layoutTabs (90);
            serial->setBounds (getWidth() - 76, 7, 64, 22);
            const int w = getWidth(), kw = (w - 24) / 3;
            for (auto& set : sets)
            {
                set[0]->setBounds (12, 38, 52, 24);
                set[1]->setBounds (68, 38, w - 80, 24);
                set[2]->setBounds (12, 68, w - 24, 104);
                set[8]->setBounds (14, 176, w - 28, 22);   // Env 2 > cutoff shortcut, right above the cutoff knob
                for (int i = 0; i < 3; ++i) set[(size_t) i + 3]->setBounds (12 + i * kw, 200, kw, 80);
                for (int i = 0; i < 2; ++i) set[(size_t) i + 6]->setBounds (12 + kw / 2 + i * kw, 280, kw, 76);
            }
        }
    private:
        juce::TextButton* serial = nullptr;
        juce::OwnedArray<FilterView> views;
        juce::OwnedArray<EnvAmountBar> bars;
    };

    class MacroSection final : public Section
    {
    public:
        explicit MacroSection (WaxXpertAudioProcessor& p) : Section (p, "MACROS")
        {
            for (int m = 0; m < 4; ++m)
            {
                macros.push_back (knob ("macro" + juce::String (m + 1), "Macro " + juce::String (m + 1)));
                chips.add (new SourceChip (wax::SMac1 + m));
                addAndMakeVisible (chips.getLast());
            }
            for (int s : { (int) wax::SVel, (int) wax::SNote, (int) wax::SWheel, (int) wax::SAfter, (int) wax::SRandom })
            {
                chips.add (new SourceChip (s));
                addAndMakeVisible (chips.getLast());
            }
        }
        void resized() override
        {
            const int kw = (getWidth() - 24) / 2;
            for (int m = 0; m < 4; ++m)
            {
                const int x = 12 + (m % 2) * kw, y = m < 2 ? 34 : 152;
                macros[(size_t) m]->setBounds (x, y, kw, 92);
                chips[m]->setBounds (x + kw / 2 - 40, y + 94, 80, 20);
            }
            const int cw = (getWidth() - 24) / 3;
            for (int i = 0; i < 5; ++i) chips[4 + i]->setBounds (12 + (i % 3) * cw + 2, (i < 3 ? 272 : 294), cw - 4, 20);
        }
    private:
        std::vector<ModKnob*> macros;
        juce::OwnedArray<SourceChip> chips;
    };

    class EnvSection final : public TabbedModSection
    {
    public:
        explicit EnvSection (WaxXpertAudioProcessor& p)
            : TabbedModSection (p, "ENV", { "ENV 1", "ENV 2", "ENV 3", "ENV 4" }, true)
        {
            for (int e = 0; e < 4; ++e)
            {
                const juce::String q = "e" + juce::String (e + 1);
                std::vector<juce::Component*> set;
                auto* v = views.add (new EnvView (p, e));
                addAndMakeVisible (v);
                set.push_back (v);
                for (auto [id, l] : { std::pair<const char*, const char*> { "Att", "Attack" }, { "Hold", "Hold" }, { "Dec", "Decay" }, { "Sus", "Sustain" }, { "Rel", "Release" } })
                    set.push_back (knob (q + id, l));
                sets.push_back (set);
            }
            select (0);
        }
        int sourceFor (int i) const override { return wax::SEnv1 + i; }
        void refresh() override { Section::refresh(); views[current]->refresh(); }
        void resized() override
        {
            layoutTabs (64);
            const int kw = (getWidth() - 28) / 5;
            for (auto& set : sets)
            {
                set[0]->setBounds (12, 38, getWidth() - 24, 182);
                for (int i = 0; i < 5; ++i) set[(size_t) i + 1]->setBounds (14 + i * kw, 224, kw, 86);
            }
        }
        void paintOverlay (juce::Graphics& g) override
        {
            if (current != 0) return;
            g.setColour (col::inkSoft);
            g.setFont (font (8.6f, true, 0.18f));
            g.drawText ("ENV 1 = AMP", getWidth() - 190, 12, 80, 12, juce::Justification::centredRight, false);
        }
    private:
        juce::OwnedArray<EnvView> views;
    };

    class LfoSection final : public TabbedModSection
    {
    public:
        explicit LfoSection (WaxXpertAudioProcessor& p)
            : TabbedModSection (p, "LFO", { "LFO 1", "LFO 2", "LFO 3", "LFO 4" }, true)
        {
            for (int l = 0; l < 4; ++l)
            {
                const juce::String q = "l" + juce::String (l + 1);
                std::vector<juce::Component*> set;
                auto* v = views.add (new LfoView (p, l));
                addAndMakeVisible (v);
                set.push_back (v);
                for (auto [id, lb] : { std::pair<const char*, const char*> { "Rate", "Rate" }, { "Rise", "Rise" }, { "Phase", "Phase" }, { "Smooth", "Smooth" } })
                    set.push_back (knob (q + id, lb));
                set.push_back (combo (q + "Shape"));
                set.push_back (combo (q + "Sync"));
                set.push_back (combo (q + "Mode"));
                set.push_back (toggle (q + "Uni", "UNIPOLAR"));
                sets.push_back (set);
            }
            select (0);
        }
        int sourceFor (int i) const override { return wax::SLfo1 + i; }
        void refresh() override { Section::refresh(); views[current]->refresh(); }
        void resized() override
        {
            layoutTabs (64);
            for (auto& set : sets)
            {
                set[0]->setBounds (12, 38, getWidth() - 24, 172);
                for (int i = 0; i < 4; ++i) set[(size_t) i + 1]->setBounds (14 + i * 74, 216, 74, 92);
                const int cx = 14 + 4 * 74 + 8, cw = getWidth() - cx - 14;
                set[5]->setBounds (cx, 226, cw, 22);
                set[6]->setBounds (cx, 254, cw / 2 - 2, 22);
                set[7]->setBounds (cx + cw / 2 + 2, 254, cw / 2 - 2, 22);
                set[8]->setBounds (cx, 282, cw, 22);
            }
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::muted);
            g.setFont (font (8.6f, true, 0.18f));
            g.drawText ("SHAPE  /  SYNC  -  MODE", 14 + 4 * 74 + 10, 213, 180, 11, juce::Justification::centredLeft, false);
        }
    private:
        juce::OwnedArray<LfoView> views;
    };

    class VoicingMini final : public Section
    {
    public:
        explicit VoicingMini (WaxXpertAudioProcessor& p) : Section (p, "VOICING")
        {
            poly = knob ("poly", "Voices"); glide = knob ("glide", "Glide"); bend = knob ("bend", "Bend");
            mono = toggle ("mono", "MONO"); legato = toggle ("legato", "LEGATO");
        }
        void resized() override
        {
            const int w = getWidth() - 16;
            poly->setBounds (8, 34, w, 76); glide->setBounds (8, 112, w, 76); bend->setBounds (8, 190, w, 76);
            mono->setBounds (10, 272, w / 2 - 2, 24); legato->setBounds (12 + w / 2, 272, w / 2 - 2, 24);
        }
    private:
        ModKnob* poly = nullptr, *glide = nullptr, *bend = nullptr;
        juce::TextButton* mono = nullptr, *legato = nullptr;
    };

    void styleKeyboard (juce::MidiKeyboardComponent& k, float width)
    {
        k.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffc4c9cd));
        k.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff0d0f11));
        k.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff6d7379));
        k.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, col::neon.withAlpha (0.85f));
        k.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, col::neon.withAlpha (0.25f));
        k.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::black.withAlpha (0.6f));
        k.setColour (juce::MidiKeyboardComponent::textLabelColourId, col::pointer);
        k.setAvailableRange (24, 108);
        k.setLowestVisibleKey (24);
        k.setKeyWidth (width / 50.0f);
        k.setScrollButtonsVisible (false);
    }

    //==========================================================================
    class SynthPage final : public PageBase
    {
    public:
        SynthPage (WaxXpertAudioProcessor& p, std::function<void (int)> onLoad)
            : keyboard (p.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
        {
            add (new SubSection (p));
            add (new NoiseSection (p));
            for (int o = 0; o < 2; ++o) add (new OscSection (p, o, [onLoad, o] { onLoad (o); }));
            add (new FilterWindow (p));
            add (new MacroSection (p));
            add (new EnvSection (p));
            add (new LfoSection (p));
            add (new VoicingMini (p));
            styleKeyboard (keyboard, 1396.0f);
            addAndMakeVisible (keyboard);
            getProperties().set ("plate", true);
        }
        void refresh() override { for (auto* s : sections) s->refresh(); }
        void resized() override
        {
            sections[0]->setBounds (10, 6, 254, 152);
            sections[1]->setBounds (10, 162, 254, 208);
            sections[2]->setBounds (268, 6, 404, 364);
            sections[3]->setBounds (676, 6, 404, 364);
            sections[4]->setBounds (1084, 6, 346, 364);
            sections[5]->setBounds (10, 374, 254, 324);
            sections[6]->setBounds (268, 374, 504, 324);
            sections[7]->setBounds (776, 374, 504, 324);
            sections[8]->setBounds (1284, 374, 146, 324);
            keyboard.setBounds (22, 712, 1396, 102);
        }
        void paint (juce::Graphics& g) override
        {
            faceplate (g, getLocalBounds().toFloat());
            groove (g, { 12.0f, 702.0f, 1416.0f, 120.0f }, 7.0f);
            blackWindow (g, { 20.0f, 710.0f, 1400.0f, 106.0f }, 4.0f, false);
        }
    private:
        void add (Section* s) { sections.add (s); addAndMakeVisible (s); }
        juce::OwnedArray<Section> sections;
        juce::MidiKeyboardComponent keyboard;
    };

    //==========================================================================
    //  MIX / ROUTING PAGE
    //==========================================================================
    class MixStrip final : public Section
    {
    public:
        MixStrip (WaxXpertAudioProcessor& p, juce::String title, juce::String pre, juce::Colour c)
            : Section (p, std::move (title), pre + "On", c)
        {
            level = knob (pre + "Level", "Level", false, c);
            pan = knob (pre + "Pan", "Pan", true, c);
            f1 = toggle (pre + "F1", "F1");
            f2 = toggle (pre + "F2", "F2");
        }
        void resized() override
        {
            placeOn();
            level->setBounds (getWidth() - 236, 26, 76, 92);
            pan->setBounds (getWidth() - 156, 26, 76, 92);
            f1->setBounds (getWidth() - 70, 40, 54, 26);
            f2->setBounds (getWidth() - 70, 74, 54, 26);
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));
            g.setColour (col::inkSoft);
            g.drawText ("TO FILTER", getWidth() - 74, 24, 64, 12, juce::Justification::centredLeft, false);
        }
    private:
        ModKnob* level = nullptr, *pan = nullptr;
        juce::TextButton* f1 = nullptr, *f2 = nullptr;
    };

    class MixFilter final : public Section
    {
    public:
        MixFilter (WaxXpertAudioProcessor& p, int f) : Section (p, "FILTER " + juce::String (f + 1), "f" + juce::String (f + 1) + "On")
        {
            const juce::String q = "f" + juce::String (f + 1);
            type = combo (q + "Type");
            for (auto [id, l] : { std::pair<const char*, const char*> { "Cut", "Cutoff" }, { "Res", "Reso" }, { "Drive", "Drive" }, { "Mix", "Mix" } })
                ks.push_back (knob (q + id, l));
        }
        void resized() override
        {
            placeOn();
            type->setBounds (getWidth() - 132, 8, 120, 24);
            const int kw = (getWidth() - 24) / 4;
            for (size_t i = 0; i < ks.size(); ++i) ks[i]->setBounds (12 + (int) i * kw, 40, kw, 92);
        }
    private:
        juce::ComboBox* type = nullptr;
        std::vector<ModKnob*> ks;
    };

    class MixPage final : public PageBase
    {
    public:
        explicit MixPage (WaxXpertAudioProcessor& p) : state (p.getValueTreeState())
        {
            const juce::Colour cs[] { col::neon, col::neon, col::neon, col::neon };
            strips.add (new MixStrip (p, "OSC A", "a", cs[0]));
            strips.add (new MixStrip (p, "OSC B", "b", cs[1]));
            strips.add (new MixStrip (p, "SUB", "sub", cs[2]));
            strips.add (new MixStrip (p, "NOISE", "noise", cs[3]));
            for (auto* s : strips) addAndMakeVisible (s);
            filters.add (new MixFilter (p, 0));
            filters.add (new MixFilter (p, 1));
            for (auto* f : filters) addAndMakeVisible (f);
            route = std::make_unique<xui::ChoiceButtons> (state, "fRoute");
            addAndMakeVisible (*route);

            const char* fxIds[] { "hyp", "dst", "flg", "phs", "cho", "dly", "cmp", "rev", "eq" };
            const char* fxNames[] { "HYPER", "DISTORTION", "FLANGER", "PHASER", "CHORUS", "DELAY", "SQUASH", "REVERB", "EQ" };
            for (int i = 0; i < 9; ++i)
            {
                auto* b = fxButtons.add (new juce::TextButton (fxNames[i]));
                b->setClickingTogglesState (true);
                b->getProperties().set ("small", true);
                b->getProperties().set ("ledDot", true);
                addAndMakeVisible (b);
                fxAtt.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, juce::String (fxIds[i]) + "On", *b));
            }
            master = std::make_unique<ModKnob> (p, "master", "Master", false);
            addAndMakeVisible (*master);   // (no level meter here: routing only; the header has the meter)
        }

        void refresh() override
        {
            for (auto* s : strips) s->refresh();
            for (auto* f : filters) f->refresh();
            master->refresh();
            // the cables only change with the routing: no per-frame page repaint
            int k = pv (state, "fRoute") > 0.5f ? 1 : 0;
            for (auto* pre : { "a", "b", "sub", "noise" })
                for (auto* suf : { "On", "F1", "F2" })
                    k = k * 2 + (pv (state, juce::String (pre) + suf) > 0.5f ? 1 : 0);
            if (k != routeKey) { routeKey = k; repaint(); }
        }

        void resized() override
        {
            for (int i = 0; i < 4; ++i) strips[i]->setBounds (24, 40 + i * 182, 420, 150);
            filters[0]->setBounds (560, 120, 380, 144);
            filters[1]->setBounds (560, 440, 380, 144);
            route->setBounds (600, 334, 300, 28);
            for (int i = 0; i < 9; ++i) fxButtons[i]->setBounds (1042, 84 + i * 64, 150, 38);
            master->setBounds (1262, 250, 120, 130);
        }

        void paint (juce::Graphics& g) override
        {
            auto card = [&] (juce::Rectangle<float> r, const juce::String& t, juce::Colour)
            {
                silverPanel (g, r, 9.0f);
                g.setColour (col::ink);
                g.setFont (font (11.5f, true, 0.20f));
                g.drawText (t, (int) r.getX() + 16, (int) r.getY() + 9, 200, 18, juce::Justification::centredLeft, false);
            };
            card ({ 1020.0f, 40.0f, 194.0f, 660.0f }, "FX CHAIN", col::neon);
            card ({ 1240.0f, 200.0f, 164.0f, 500.0f }, "OUTPUT", col::neon);
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));
            g.drawText ("FILTER ROUTING", 600, 318, 300, 12, juce::Justification::centred, false);
            g.drawText ("SIGNAL FLOW  -  SOURCES > FILTERS > FX > OUT", 24, 14, 600, 14, juce::Justification::centredLeft, false);
            g.setColour (col::inkSoft);
            g.drawText ("CLICK TO BYPASS", 1036, 66, 160, 12, juce::Justification::centredLeft, false);
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            const juce::Colour cs[] { col::neon, col::neon, col::neon, col::neon };
            const bool serial = pv (state, "fRoute") > 0.5f;
            const juce::Point<float> f1In (560, 192), f2In (560, 512), f1Out (940, 192), f2Out (940, 512), fxIn (1020, 370), fxOut (1214, 370), outIn (1240, 370);
            auto cable = [&] (juce::Point<float> a, juce::Point<float> b, juce::Colour c, bool active, float offset, float detourY = -1.0f)
            {
                juce::Path p;
                p.startNewSubPath (a);
                if (detourY > 0.0f)   // bypasses the filters: run under them
                {
                    const juce::Point<float> m1 (520.0f, detourY), m2 (980.0f, detourY);
                    p.cubicTo (a.x + 50.0f, a.y, m1.x - 50.0f, m1.y, m1.x, m1.y);
                    p.lineTo (m2);
                    p.cubicTo (m2.x + 30.0f, m2.y, b.x - 30.0f, b.y, b.x, b.y);
                }
                else
                {
                    const float dx = std::abs (b.x - a.x) * 0.5f + 30.0f;
                    p.cubicTo (a.x + dx, a.y, b.x - dx, b.y, b.x, b.y);
                }
                juce::ignoreUnused (offset);
                g.setColour (active ? c.withAlpha (0.8f) : c.withAlpha (0.14f));   // plain routing line, no animation
                g.strokePath (p, juce::PathStrokeType (1.4f));
            };
            const char* pre[] { "a", "b", "sub", "noise" };
            bool anyF1 = false, anyF2 = false, anyFx = false;
            for (int i = 0; i < 4; ++i)
            {
                const bool on = pv (state, juce::String (pre[i]) + "On") > 0.5f;
                const bool r1 = pv (state, juce::String (pre[i]) + "F1") > 0.5f, r2 = pv (state, juce::String (pre[i]) + "F2") > 0.5f;
                const juce::Point<float> out (444.0f, 40.0f + (float) i * 182.0f + 75.0f);
                if (r1) cable (out, f1In, cs[i], on, (float) i * 0.13f);
                if (r2) cable (out, f2In, cs[i], on, (float) i * 0.13f + 0.05f);
                if (! r1 && ! r2) cable (out, fxIn, cs[i], on, (float) i * 0.13f, 640.0f + (float) i * 8.0f);
                anyF1 |= on && r1; anyF2 |= on && (r2 || (r1 && serial)); anyFx |= on;
                g.setColour (on ? cs[i] : col::muted); g.fillEllipse (out.x - 4.0f, out.y - 4.0f, 8.0f, 8.0f);
            }
            if (serial) cable (f1Out, f2In, col::text, anyF1, 0.3f);
            else        cable (f1Out, fxIn, col::text, anyF1, 0.3f);
            cable (f2Out, fxIn, col::text, anyF2, 0.6f);
            cable (fxOut, outIn, col::neon, anyFx, 0.1f);
            for (auto pt : { f1In, f2In, f1Out, f2Out, fxIn, fxOut, outIn })
            {
                g.setColour (col::bg0); g.fillEllipse (pt.x - 5.0f, pt.y - 5.0f, 10.0f, 10.0f);
                g.setColour (col::neon.withAlpha (0.8f)); g.drawEllipse (pt.x - 5.0f, pt.y - 5.0f, 10.0f, 10.0f, 1.4f);
            }
        }

    private:
        juce::AudioProcessorValueTreeState& state;
        juce::OwnedArray<MixStrip> strips;
        juce::OwnedArray<MixFilter> filters;
        std::unique_ptr<xui::ChoiceButtons> route;
        juce::OwnedArray<juce::TextButton> fxButtons;
        std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> fxAtt;
        std::unique_ptr<ModKnob> master;
        int routeKey = -1;
    };

    //==========================================================================
    //  ARP / MIDI PAGE
    //==========================================================================
    /** Vertical bar for a step value (bipolar for transpose). */
    class StepBar final : public juce::Slider
    {
    public:
        StepBar (juce::AudioProcessorValueTreeState& s, const juce::String& id, bool bipolar, juce::Colour c) : bip (bipolar), colour (c)
        {
            setSliderStyle (juce::Slider::LinearBarVertical);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, *this);
            setDoubleClickReturnValue (true, bip ? 0.0 : 100.0);
        }
        bool dim = false, current = false;
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            g.setColour (juce::Colours::white.withAlpha (current ? 0.09f : 0.04f));
            g.fillRoundedRectangle (r, 5.0f);
            const float n = (float) valueToProportionOfLength (getValue());
            const float y0 = bip ? r.getCentreY() : r.getBottom();
            const float y1 = r.getBottom() - n * r.getHeight();
            auto bar = juce::Rectangle<float> (r.getX() + 3.0f, juce::jmin (y0, y1), r.getWidth() - 6.0f, std::abs (y1 - y0));
            const auto c = dim ? col::muted : colour;
            g.setColour (c.withAlpha (current ? 0.32f : 0.14f));
            g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (c);
            g.fillRect (bar.getX(), y1 - 1.0f, bar.getWidth(), 2.0f);
            if (bip) { g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawHorizontalLine (juce::roundToInt (r.getCentreY()), r.getX(), r.getRight()); }
            g.setFont (mono (10.5f));
            g.setColour (dim ? col::muted : col::text);
            const int v = juce::roundToInt (getValue());
            g.drawText (bip ? (v > 0 ? "+" : "") + juce::String (v) : juce::String (v), r.removeFromTop (16.0f), juce::Justification::centred, false);
        }
    private:
        bool bip;
        juce::Colour colour;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    class ArpSection final : public Section
    {
    public:
        explicit ArpSection (WaxXpertAudioProcessor& p) : Section (p, "ARPEGGIATOR", "arpOn", col::neon)
        {
            mode = combo ("arpMode"); rate = combo ("arpRate");
            latch = toggle ("arpLatch", "LATCH");
            oct = knob ("arpOct", "Octaves", false, col::neon); gate = knob ("arpGate", "Gate", false, col::neon);
            swing = knob ("arpSwing", "Swing", false, col::neon); steps = knob ("arpSteps", "Steps", false, col::neon);
        }
        void resized() override
        {
            placeOn();
            latch->setBounds (getWidth() - 88, 8, 76, 24);
            mode->setBounds (20, 62, 170, 28);
            rate->setBounds (204, 62, 110, 28);
            row ({ oct, gate, swing, steps }, 16, 112, 92, 104, 2);
        }
        void paintOverlay (juce::Graphics& g) override { label (g, mode, "Mode"); label (g, rate, "Rate"); }
    private:
        juce::ComboBox* mode = nullptr, *rate = nullptr;
        juce::TextButton* latch = nullptr;
        ModKnob* oct = nullptr, *gate = nullptr, *swing = nullptr, *steps = nullptr;
    };

    class NoteSection final : public Section
    {
    public:
        explicit NoteSection (WaxXpertAudioProcessor& p) : Section (p, "MIDI NOTE INPUT", {}, col::neon)
        {
            for (auto [id, l, b] : { std::tuple<const char*, const char*, bool> { "transpose", "Transpose", true }, { "noteLo", "Low Note", false },
                                     { "noteHi", "High Note", false }, { "velCurve", "Vel Curve", true }, { "velAmp", "Vel > Amp", false },
                                     { "bend", "Bend Range", false }, { "glide", "Glide", false } })
                ks.push_back (knob (id, l, b, col::neon));
            mono = toggle ("mono", "MONO"); legato = toggle ("legato", "LEGATO");
        }
        void resized() override
        {
            const int kw = 104;
            for (size_t i = 0; i < ks.size(); ++i) ks[i]->setBounds (16 + (int) i * kw, 40, kw - 4, 110);
            mono->setBounds (24, getHeight() - 60, 100, 28);
            legato->setBounds (132, getHeight() - 60, 100, 28);
        }
        void refresh() override
        {
            Section::refresh();
            const float vc = pv (state, "velCurve");
            if (vc != lastCurve) { lastCurve = vc; repaint(); }
        }
        void paintOverlay (juce::Graphics& g) override
        {
            auto r = juce::Rectangle<float> ((float) getWidth() - 214.0f, 40.0f, 196.0f, (float) getHeight() - 56.0f);
            screen (g, r);
            const float e = std::pow (2.0f, pv (state, "velCurve") * 0.015f);
            juce::Path p;
            auto plot = r.reduced (12.0f).withTrimmedTop (10.0f);
            for (int i = 0; i <= 40; ++i)
            {
                const float x = (float) i / 40.0f, y = std::pow (x, e);
                const juce::Point<float> pt (plot.getX() + x * plot.getWidth(), plot.getBottom() - y * plot.getHeight());
                if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            glowPath (g, p, col::neon, 1.6f);
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));
            g.drawText ("VELOCITY IN > OUT", r.reduced (10.0f, 6.0f), juce::Justification::topLeft, false);
        }
    private:
        std::vector<ModKnob*> ks;
        juce::TextButton* mono = nullptr, *legato = nullptr;
        float lastCurve = -999.0f;
    };

    class StepSection final : public Section
    {
    public:
        explicit StepSection (WaxXpertAudioProcessor& p) : Section (p, "STEP PATTERN", {}, col::neon, true)
        {
            for (int i = 0; i < wax::P::numSteps; ++i)
            {
                const juce::String q = "st" + juce::String (i + 1);
                auto* b = toggle (q + "On", juce::String (i + 1));
                ons.push_back (b);
                notes.add (new StepBar (state, q + "Note", true, col::neon));
                vels.add (new StepBar (state, q + "Vel", false, col::neon.withAlpha (0.75f)));
                addAndMakeVisible (notes.getLast());
                addAndMakeVisible (vels.getLast());
            }
        }
        void refresh() override
        {
            const int cur = proc.getArpStep();
            const int steps = (int) pv (state, "arpSteps");
            if (cur != lastStep || steps != lastSteps)
            {
                lastStep = cur; lastSteps = steps;
                for (int i = 0; i < wax::P::numSteps; ++i)
                {
                    notes[i]->dim = vels[i]->dim = i >= steps;
                    notes[i]->current = vels[i]->current = i == cur;
                    ons[(size_t) i]->getProperties().set ("led", i == cur);
                    ons[(size_t) i]->repaint(); notes[i]->repaint(); vels[i]->repaint();
                }
                repaint();
            }
        }
        void resized() override
        {
            const int cw = (getWidth() - 84) / wax::P::numSteps;
            for (int i = 0; i < wax::P::numSteps; ++i)
            {
                const int x = 72 + i * cw;
                ons[(size_t) i]->setBounds (x + 3, 38, cw - 6, 26);
                notes[i]->setBounds (x, 70, cw, 96);
                vels[i]->setBounds (x, 172, cw, 62);
            }
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));
            g.drawText ("STEP ON", 14, 44, 56, 14, juce::Justification::centredLeft, false);
            g.drawText ("NOTE +/-", 14, 110, 56, 14, juce::Justification::centredLeft, false);
            g.drawText ("VELOCITY", 14, 196, 56, 14, juce::Justification::centredLeft, false);
            g.drawText ("ON / TRANSPOSE / VELOCITY PER STEP  -  STEPS KNOB SETS THE LENGTH", 200, 10, 600, 20, juce::Justification::centredLeft, false);
            if (lastStep >= 0)
            {
                const int cw = (getWidth() - 84) / wax::P::numSteps;
                g.setColour (col::neon.withAlpha (0.08f));
                g.fillRoundedRectangle ((float) (72 + lastStep * cw), 34.0f, (float) cw, (float) getHeight() - 42.0f, 6.0f);
            }
        }
    private:
        std::vector<juce::TextButton*> ons;
        juce::OwnedArray<StepBar> notes, vels;
        int lastStep = -2, lastSteps = -1;
    };

    class ArpPage final : public PageBase
    {
    public:
        explicit ArpPage (WaxXpertAudioProcessor& p)
            : arp (p), note (p), steps (p),
              keyboard (p.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
        {
            addAndMakeVisible (arp); addAndMakeVisible (note); addAndMakeVisible (steps);
            styleKeyboard (keyboard, 1408.0f);
            addAndMakeVisible (keyboard);
            getProperties().set ("plate", true);
        }
        void refresh() override { arp.refresh(); note.refresh(); steps.refresh(); }
        void resized() override
        {
            arp.setBounds (12, 8, 404, 236);
            note.setBounds (424, 8, 1004, 236);
            steps.setBounds (12, 252, 1416, 246);
            keyboard.setBounds (16, 530, 1408, 270);
        }
        void paint (juce::Graphics& g) override
        {
            faceplate (g, getLocalBounds().toFloat());
            groove (g, { 8.0f, 520.0f, 1424.0f, 290.0f }, 7.0f);
            blackWindow (g, { 12.0f, 525.0f, 1416.0f, 280.0f }, 4.0f, false);
            g.setColour (col::inkSoft);
            g.setFont (font (8.8f, true, 0.18f));
            g.drawText ("KEYBOARD  -  CLICK TO PLAY. HELD NOTES ARE ARPEGGIATED WHEN THE ARP IS ON; IT FOLLOWS THE HOST TEMPO",
                        14, 510, 1400, 14, juce::Justification::centredLeft, false);
        }
    private:
        ArpSection arp;
        NoteSection note;
        StepSection steps;
        juce::MidiKeyboardComponent keyboard;
    };

    //==========================================================================
    //  MATRIX PAGE
    //==========================================================================
    class AmountBar final : public juce::Slider
    {
    public:
        AmountBar() { setSliderStyle (juce::Slider::LinearBar); setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0); setDoubleClickReturnValue (true, 0.0); }
        juce::Colour colour = col::neon;
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.04f));
            g.fillRoundedRectangle (r, 7.0f);
            const float n = (float) valueToProportionOfLength (getValue());
            const float x0 = r.getCentreX(), x1 = r.getX() + n * r.getWidth();
            auto bar = juce::Rectangle<float> (juce::jmin (x0, x1), r.getY() + 3.0f, std::abs (x1 - x0), r.getHeight() - 6.0f);
            g.setColour (colour.withAlpha (0.5f)); g.fillRoundedRectangle (bar, 4.0f);
            g.setColour (colour); g.fillRect (x1 - 1.0f, r.getY() + 3.0f, 2.0f, r.getHeight() - 6.0f);
            g.setColour (juce::Colours::white.withAlpha (0.15f)); g.drawVerticalLine (juce::roundToInt (x0), r.getY() + 2.0f, r.getBottom() - 2.0f);
            g.setColour (col::text);
            g.setFont (mono (11.5f));
            const float v = (float) getValue();
            g.drawText ((v > 0.05f ? "+" : "") + juce::String (v, 1) + " %", r, juce::Justification::centred, false);
        }
    };

    class MatrixRow final : public juce::Component
    {
    public:
        MatrixRow (juce::AudioProcessorValueTreeState& vts, int s) : state (vts), slot (s)
        {
            const juce::String p = "m" + juce::String (s + 1);
            for (auto* cb : { &src, &via, &dst }) addAndMakeVisible (cb);
            src.addItemList (wax::srcNames(), 1);
            via.addItemList (wax::srcNames(), 1);
            dst.addItemList (wax::dstNames(), 1);
            via.setTooltip ("Via: scales the amount by a second source");
            addAndMakeVisible (amount);
            clear.setButtonText ("X");
            clear.getProperties().set ("small", true);
            clear.setTooltip ("Clear this route");
            clear.onClick = [this] { mod::clear (state, slot); };
            addAndMakeVisible (clear);
            srcA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (vts, p + "Src", src);
            viaA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (vts, p + "Via", via);
            dstA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (vts, p + "Dst", dst);
            amtA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (vts, p + "Amt", amount);
        }
        void refresh()
        {
            const int s = src.getSelectedItemIndex();
            if (s != lastSrc) { lastSrc = s; amount.colour = s > 0 ? sourceColour (s) : col::muted; amount.repaint(); repaint(); }
        }
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            const bool used = lastSrc > 0;
            g.setColour (juce::Colours::white.withAlpha (used ? 0.045f : 0.02f));
            g.fillRoundedRectangle (r, 9.0f);
            if (used) { g.setColour (sourceColour (lastSrc)); g.fillRoundedRectangle (r.getX(), r.getY() + 8.0f, 3.0f, r.getHeight() - 16.0f, 1.5f); }
            g.setColour (used ? col::text : col::muted);
            g.setFont (mono (12.0f));
            g.drawText (juce::String (slot + 1).paddedLeft ('0', 2), 8, 0, 26, getHeight(), juce::Justification::centred, false);
            g.setColour (col::muted);
            g.drawText ("x", via.getX() - 14, 0, 12, getHeight(), juce::Justification::centred, false);
            g.drawText (">", dst.getX() - 14, 0, 12, getHeight(), juce::Justification::centred, false);
        }
        void resized() override
        {
            const int h = getHeight() - 12, y = 6;
            src.setBounds (40, y, 150, h);
            via.setBounds (206, y, 118, h);
            amount.setBounds (332, y, 150, h);
            dst.setBounds (498, y, getWidth() - 540, h);
            clear.setBounds (getWidth() - 36, y + 2, 28, h - 4);
        }
    private:
        juce::AudioProcessorValueTreeState& state;
        int slot, lastSrc = -1;
        juce::ComboBox src, via, dst;
        AmountBar amount;
        juce::TextButton clear;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> srcA, viaA, dstA;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amtA;
    };

    class MatrixPage final : public PageBase
    {
    public:
        explicit MatrixPage (WaxXpertAudioProcessor& p)
        {
            for (int s = 0; s < wax::numSlots; ++s) addAndMakeVisible (rows.add (new MatrixRow (p.getValueTreeState(), s)));
        }
        void refresh() override { for (auto* r : rows) r->refresh(); }
        void resized() override
        {
            for (int s = 0; s < rows.size(); ++s) rows[s]->setBounds (s < 8 ? 12 : 726, 36 + (s % 8) * 54, 702, 48);
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));
            for (int x : { 12, 726 })
            {
                g.drawText ("SOURCE", x + 42, 14, 140, 14, juce::Justification::centredLeft, false);
                g.drawText ("VIA", x + 208, 14, 100, 14, juce::Justification::centredLeft, false);
                g.drawText ("AMOUNT", x + 334, 14, 100, 14, juce::Justification::centredLeft, false);
                g.drawText ("DESTINATION", x + 500, 14, 140, 14, juce::Justification::centredLeft, false);
            }
            auto box = juce::Rectangle<float> (12.0f, 482.0f, 1416.0f, 100.0f);
            g.setColour (col::glass); g.fillRoundedRectangle (box, 12.0f);
            g.setColour (col::edge); g.drawRoundedRectangle (box.reduced (0.5f), 12.0f, 1.0f);
            g.setColour (col::text.withAlpha (0.85f));
            g.setFont (font (13.0f, false, 0.02f));
            g.drawFittedText ("Faster: on the SYNTH page drag an ENV / LFO / MACRO chip onto any knob - the route appears here and as a coloured ring on the knob. "
                              "Right-click a knob to change or remove its routes.\n"
                              "VIA scales a route by a second source (LFO 1 > F1 Cutoff via Mod Wheel only moves the filter as the wheel goes up). "
                              "Pitch: 100 % = 48 semitones. Cutoff: 100 % = the whole 20 Hz - 20 kHz range. "
                              "Everything is computed every 16 samples, so 16 routes cost about the same as one.",
                              box.reduced (20.0f, 18.0f).toNearestInt(), juce::Justification::topLeft, 6, 1.0f);
        }
    private:
        juce::OwnedArray<MatrixRow> rows;
    };

    //==========================================================================
    //  FX + OPTIONS PAGES
    //==========================================================================
    //==========================================================================
    //  FX PAGE: a vertical rack (chain list on the left, one row per effect)
    //==========================================================================
    namespace hud
    {
        void brackets (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float len = 8.0f)
        {
            const float x0 = r.getX(), y0 = r.getY(), x1 = r.getRight(), y1 = r.getBottom();
            juce::Path p;
            p.startNewSubPath (x0, y0 + len); p.lineTo (x0, y0); p.lineTo (x0 + len, y0);
            p.startNewSubPath (x1 - len, y0); p.lineTo (x1, y0); p.lineTo (x1, y0 + len);
            p.startNewSubPath (x1, y1 - len); p.lineTo (x1, y1); p.lineTo (x1 - len, y1);
            p.startNewSubPath (x0 + len, y1); p.lineTo (x0, y1); p.lineTo (x0, y1 - len);
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (1.2f));
        }
        float fx (float hz, juce::Rectangle<float> r) { return r.getX() + r.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }
        void freqGrid (juce::Graphics& g, juce::Rectangle<float> r, bool labels = true)
        {
            for (int dec : { 10, 100, 1000 })
                for (int k = 1; k <= 9; ++k)
                {
                    const int hz = dec * k;
                    if (hz < 20 || hz > 20000) continue;
                    const bool major = k == 1;
                    g.setColour (juce::Colours::white.withAlpha (major ? 0.14f : 0.045f));
                    g.drawVerticalLine (juce::roundToInt (fx ((float) hz, r)), r.getY(), r.getBottom());
                }
            if (! labels) return;
            g.setFont (mono (8.0f));
            g.setColour (col::muted);
            for (auto [hz, t] : { std::pair<int, const char*> { 100, "100" }, { 1000, "1k" }, { 10000, "10k" } })
                g.drawText (t, (int) fx ((float) hz, r) + 3, (int) r.getBottom() - 11, 30, 10, juce::Justification::left, false);
        }
        void hLines (juce::Graphics& g, juce::Rectangle<float> r, int n)
        {
            for (int i = 1; i < n; ++i)
            {
                g.setColour (juce::Colours::white.withAlpha (i * 2 == n ? 0.12f : 0.045f));
                g.drawHorizontalLine (juce::roundToInt (r.getY() + r.getHeight() * (float) i / (float) n), r.getX(), r.getRight());
            }
        }
        void vLines (juce::Graphics& g, juce::Rectangle<float> r, int n)
        {
            for (int i = 1; i < n; ++i)
            {
                g.setColour (juce::Colours::white.withAlpha (0.045f));
                g.drawVerticalLine (juce::roundToInt (r.getX() + r.getWidth() * (float) i / (float) n), r.getY(), r.getBottom());
            }
        }
        void frame (juce::Graphics& g, juce::Rectangle<float> r)
        {
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawRect (r, 1.0f);
        }
        void scan (juce::Graphics& g, juce::Rectangle<float> r)
        {
            g.setColour (juce::Colours::white.withAlpha (0.014f));
            for (float y = r.getY(); y < r.getBottom(); y += 3.0f) g.drawHorizontalLine (juce::roundToInt (y), r.getX(), r.getRight());
        }
        void dot (juce::Graphics& g, juce::Point<float> c, juce::Colour col, float rad = 2.6f)
        {
            g.setColour (col.withAlpha (0.18f)); g.fillEllipse (c.x - rad * 3.0f, c.y - rad * 3.0f, rad * 6.0f, rad * 6.0f);
            g.setColour (col.withAlpha (0.45f)); g.fillEllipse (c.x - rad * 1.8f, c.y - rad * 1.8f, rad * 3.6f, rad * 3.6f);
            g.setColour (juce::Colours::white);   g.fillEllipse (c.x - rad * 0.8f, c.y - rad * 0.8f, rad * 1.6f, rad * 1.6f);
        }
        void dashed (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour c, float w = 1.0f)
        {
            const float len[] { 3.0f, 3.0f };
            g.setColour (c);
            g.drawDashedLine ({ a, b }, len, 2, w);
        }
        /** A polar field (semicircle, listener at the bottom centre): voices as dots. */
        void radar (juce::Graphics& g, juce::Rectangle<float> r, const std::vector<std::pair<float, float>>& voices, juce::Colour col)   // (pan -1..1, level 0..1)
        {
            const float R = juce::jmin (r.getWidth() * 0.5f, r.getHeight()) - 4.0f;
            const juce::Point<float> c (r.getCentreX(), r.getBottom() - 2.0f);
            for (float k : { 0.33f, 0.66f, 1.0f })
            {
                juce::Path arc; arc.addCentredArc (c.x, c.y, R * k, R * k, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                g.setColour (juce::Colours::white.withAlpha (k > 0.9f ? 0.16f : 0.07f));
                g.strokePath (arc, juce::PathStrokeType (1.0f));
            }
            for (int a = -60; a <= 60; a += 30)
            {
                const float an = juce::degreesToRadians ((float) a);
                g.setColour (juce::Colours::white.withAlpha (a == 0 ? 0.12f : 0.05f));
                g.drawLine (c.x, c.y, c.x + std::sin (an) * R, c.y - std::cos (an) * R, 1.0f);
            }
            g.setFont (mono (8.0f)); g.setColour (col::muted);
            g.drawText ("L", (int) (c.x - R) - 2, (int) c.y - 11, 10, 10, juce::Justification::left, false);
            g.drawText ("R", (int) (c.x + R) - 8, (int) c.y - 11, 10, 10, juce::Justification::right, false);
            for (auto [pan, lvl] : voices)
            {
                const float an = pan * juce::degreesToRadians (80.0f);
                const auto p = juce::Point<float> (c.x + std::sin (an) * R * (0.35f + 0.6f * lvl), c.y - std::cos (an) * R * (0.35f + 0.6f * lvl));
                g.setColour (col.withAlpha (0.25f)); g.drawLine ({ c, p }, 1.0f);
                dot (g, p, col, 2.2f);
            }
        }
    }

    /** The analysis screen of one effect, drawn from its current settings. */
    class FxDisplay final : public juce::Component
    {
    public:
        enum Kind { Hyper, Dist, Flanger, Phaser, Chorus, Delay, Squash, Reverb, Eq };
        FxDisplay (WaxXpertAudioProcessor& p, Kind k, juce::String onParam) : st (p.getValueTreeState()), kind (k), onId (std::move (onParam))
        {
            setOpaque (true);
            for (auto* prm : p.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    params.push_back (st.getRawParameterValue (rp->getParameterID()));
        }

        /** Repaints when a parameter moved; animated pictures run at 15 fps and only while the effect is on. */
        void refresh()
        {
            double k = 0.0;
            for (int i = wax::P::Fx; i < wax::P::Fx + wax::P::fxN && i < (int) params.size(); ++i)
                k = k * 1.000003 + (double) params[(size_t) i]->load() * (double) (i + 1);
            const bool isOn = st.getRawParameterValue (onId)->load() > 0.5f;
            const bool animated = isOn && kind != Eq && kind != Squash;
            if (k != lastKey || isOn != lastOn) { lastKey = k; lastOn = isOn; repaint(); return; }
            if (animated && (++tick & 1) == 0) repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto full = getLocalBounds().toFloat();
            g.fillAll (juce::Colour (0xff121417));
            screen (g, full, false);
            hud::scan (g, full.reduced (2.0f));
            on = v (onId) > 0.5f;
            t = (float) (juce::Time::getMillisecondCounterHiRes() * 0.001);
            col = on ? col::neon : juce::Colour (0xff6d747b);
            auto r = full.reduced (12.0f, 8.0f).withTrimmedTop (14.0f).withTrimmedBottom (12.0f);
            info.clear();
            switch (kind)
            {
                case Hyper:   hyper (g, r); break;
                case Dist:    dist (g, r); break;
                case Flanger: comb (g, r, false); break;
                case Phaser:  comb (g, r, true); break;
                case Chorus:  chorus (g, r); break;
                case Delay:   delay (g, r); break;
                case Squash:  squash (g, r); break;
                case Reverb:  reverb (g, r); break;
                case Eq:      eq (g, r); break;
            }
            static const char* captions[] { "UNISON FIELD", "TRANSFER  /  WAVE  /  HARMONICS", "COMB RESPONSE", "ALL-PASS NOTCHES", "MODULATED DELAY  /  FIELD",
                                            "ECHO TAPS  /  FEEDBACK FILTER", "GAIN COMPUTER  /  REDUCTION", "DECAY SPECTROGRAM", "PARAMETRIC RESPONSE" };
            g.setFont (mono (8.5f));
            g.setColour (col.withAlpha (0.9f));
            g.fillRect (full.getX() + 12.0f, full.getY() + 9.0f, 4.0f, 4.0f);
            g.setColour (col::muted);
            g.drawText (captions[kind], (int) full.getX() + 20, (int) full.getY() + 5, 300, 12, juce::Justification::centredLeft, false);
            g.setColour (on ? col::neon.withAlpha (0.85f) : col::muted);
            g.drawText (info, (int) full.getRight() - 312, (int) full.getY() + 5, 300, 12, juce::Justification::centredRight, false);
            hud::brackets (g, full.reduced (4.0f), juce::Colour (0xff59616a));
            if (! on)
            {
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.fillRoundedRectangle (full.reduced (2.0f), 5.0f);
                g.setFont (font (9.0f, true, 0.3f));
                g.setColour (col::muted);
                g.drawText ("BYPASSED", full.toNearestInt(), juce::Justification::centred, false);
            }
        }

    private:
        float v (const juce::String& id) const { return pv (st, id); }
        float tw () const { return juce::MathConstants<float>::twoPi; }

        void stroke (juce::Graphics& g, const juce::Path& p, float w = 1.5f) const
        {
            if (on) glowPath (g, p, col, w);
            else { g.setColour (col); g.strokePath (p, juce::PathStrokeType (w)); }
        }
        void fillTo (juce::Graphics& g, juce::Path p, juce::Rectangle<float> r, float baseY) const
        {
            p.lineTo (r.getRight(), baseY); p.lineTo (r.getX(), baseY); p.closeSubPath();
            g.setGradientFill (juce::ColourGradient (col.withAlpha (on ? 0.28f : 0.08f), 0, r.getY(), col.withAlpha (0.02f), 0, baseY, false));
            g.fillPath (p);
        }

        //---------------------------------------------------------------- HYPER
        void hyper (juce::Graphics& g, juce::Rectangle<float> r)
        {
            const float depth = v ("hypDepth") * 0.01f, rate = v ("hypRate"), mix = v ("hypMix") * 0.01f;
            auto field = r.removeFromRight (juce::jmin (r.getHeight() * 2.0f, r.getWidth() * 0.38f));
            r.removeFromRight (14.0f);
            hud::frame (g, r); hud::vLines (g, r, 8); hud::hLines (g, r, 4);
            const int n = 7;
            std::vector<std::pair<float, float>> voices;
            juce::Path env;
            for (int k = 0; k < n; ++k)
            {
                const float off = ((float) k - 3.0f) / 3.0f;
                const float wob = std::sin (tw() * rate * t * 0.5f + (float) k * 1.7f) * depth * 0.05f;
                const float x = r.getCentreX() + (off * depth * 0.42f + wob) * r.getWidth();
                const float lvl = k == 3 ? 1.0f : (0.45f + 0.4f * (1.0f - std::abs (off))) * (0.35f + 0.65f * mix);
                const float top = r.getBottom() - lvl * r.getHeight() * 0.92f;
                g.setColour (col.withAlpha (0.1f)); g.fillRect (x - 5.0f, top, 10.0f, r.getBottom() - top);
                juce::Path stem; stem.startNewSubPath (x, r.getBottom()); stem.lineTo (x, top);
                stroke (g, stem, k == 3 ? 1.8f : 1.2f);
                hud::dot (g, { x, top }, col, k == 3 ? 2.6f : 2.0f);
                voices.push_back ({ off * depth + wob * 4.0f, lvl });
            }
            for (int i = 0; i <= 80; ++i)
            {
                const float u = (float) i / 80.0f * 2.0f - 1.0f;
                const float y = r.getBottom() - r.getHeight() * 0.92f * std::exp (-u * u / (0.05f + 0.25f * depth));
                const float x = r.getCentreX() + u * r.getWidth() * 0.5f;
                if (i == 0) env.startNewSubPath (x, y); else env.lineTo (x, y);
            }
            g.setColour (col.withAlpha (0.35f)); g.strokePath (env, juce::PathStrokeType (1.0f));
            g.setFont (mono (8.0f)); g.setColour (col::muted);
            g.drawText ("-50 ct", r.toNearestInt().removeFromBottom (11).withTrimmedLeft (3), juce::Justification::left, false);
            g.drawText ("+50 ct", r.toNearestInt().removeFromBottom (11).withTrimmedRight (3), juce::Justification::right, false);
            hud::radar (g, field, voices, col);
            info = "7 VOICES   DEPTH " + juce::String (juce::roundToInt (depth * 100)) + "%   " + juce::String (rate, 2) + " HZ";
        }

        //----------------------------------------------------------- DISTORTION
        static float shape (int type, float s)
        {
            switch (type)
            {
                case 0: return std::tanh (s);
                case 1: return s / (1.0f + std::abs (s));
                case 2: return juce::jlimit (-1.0f, 1.0f, s);
                case 3: return s > 0 ? std::tanh (s) : std::tanh (s * 0.3f) * 0.6f;
                case 4: return std::sin (s * 1.2f);
                case 5: return std::abs (std::tanh (s)) * 1.5f - 0.5f;
                default: return s;
            }
        }
        void dist (juce::Graphics& g, juce::Rectangle<float> r)
        {
            const int type = (int) v ("dstType");
            const float drive = v ("dstDrive") * 0.01f;
            const float gain = juce::Decibels::decibelsToGain (drive * 36.0f);
            auto f = [&] (float x)
            {
                if (type == 6) { const float q = juce::jmin (std::pow (2.0f, 16.0f - drive * 13.0f), 32.0f); return std::round (x * q) / q; }
                return juce::jlimit (-1.0f, 1.0f, shape (type, x * gain));
            };
            // transfer
            auto box = r.removeFromLeft (r.getHeight());
            r.removeFromLeft (12.0f);
            hud::frame (g, box); hud::hLines (g, box, 4); hud::vLines (g, box, 4);
            hud::dashed (g, box.getBottomLeft(), box.getTopRight(), juce::Colours::white.withAlpha (0.2f));
            juce::Path tr;
            for (int i = 0; i <= 120; ++i)
            {
                const float x = -1.0f + 2.0f * (float) i / 120.0f;
                const auto pt = juce::Point<float> (box.getCentreX() + x * box.getWidth() * 0.5f, box.getCentreY() - f (x) * box.getHeight() * 0.5f);
                if (i == 0) tr.startNewSubPath (pt); else tr.lineTo (pt);
            }
            stroke (g, tr);
            const float xin = std::sin (t * 1.7f) * 0.95f;
            const auto pin = juce::Point<float> (box.getCentreX() + xin * box.getWidth() * 0.5f, box.getCentreY() - f (xin) * box.getHeight() * 0.5f);
            hud::dashed (g, { pin.x, box.getBottom() }, pin, col.withAlpha (0.4f));
            hud::dashed (g, { box.getX(), pin.y }, pin, col.withAlpha (0.4f));
            hud::dot (g, pin, col);
            // harmonics
            auto harm = r.removeFromRight (r.getWidth() * 0.42f);
            r.removeFromRight (12.0f);
            constexpr int N = 256;
            std::array<float, N> y {};
            for (int i = 0; i < N; ++i) y[(size_t) i] = f (0.9f * std::sin (tw() * (float) i / (float) N));
            hud::frame (g, harm);
            const int H = 12;
            const float bw = harm.getWidth() / (float) H;
            float fund = 1.0e-6f;
            std::array<float, H + 1> mag {};
            for (int h = 1; h <= H; ++h)
            {
                double re = 0, im = 0;
                for (int i = 0; i < N; ++i) { re += y[(size_t) i] * std::cos (tw() * (float) (h * i) / (float) N); im += y[(size_t) i] * std::sin (tw() * (float) (h * i) / (float) N); }
                mag[(size_t) h] = (float) std::sqrt (re * re + im * im);
                if (h == 1) fund = juce::jmax (fund, mag[1]);
            }
            for (int h = 1; h <= H; ++h)
            {
                const float db = juce::Decibels::gainToDecibels (mag[(size_t) h] / fund, -60.0f);
                const float hgt = (harm.getHeight() - 12.0f) * (db + 60.0f) / 60.0f;
                const float x = harm.getX() + (float) (h - 1) * bw + 2.0f;
                for (float yy = harm.getBottom() - 12.0f; yy > harm.getBottom() - 12.0f - hgt; yy -= 4.0f)   // LED segments
                {
                    g.setColour (col.withAlpha (on ? 0.85f : 0.4f));
                    g.fillRect (x, yy - 3.0f, bw - 4.0f, 3.0f);
                }
                g.setFont (mono (7.5f)); g.setColour (col::muted);
                if (h % 2 == 1) g.drawText (juce::String (h), (int) x, (int) harm.getBottom() - 11, (int) bw, 10, juce::Justification::centred, false);
            }
            // waveform
            hud::frame (g, r); hud::hLines (g, r, 4);
            juce::Path in, out;
            for (int i = 0; i <= 200; ++i)
            {
                const float x = (float) i / 200.0f;
                const float s = 0.9f * std::sin (tw() * 2.0f * x + t * 2.0f);
                const float px = r.getX() + x * r.getWidth();
                const auto a = juce::Point<float> (px, r.getCentreY() - s * r.getHeight() * 0.45f);
                const auto b = juce::Point<float> (px, r.getCentreY() - f (s) * r.getHeight() * 0.45f);
                if (i == 0) { in.startNewSubPath (a); out.startNewSubPath (b); } else { in.lineTo (a); out.lineTo (b); }
            }
            g.setColour (juce::Colours::white.withAlpha (0.2f));
            g.strokePath (in, juce::PathStrokeType (1.0f));
            stroke (g, out);
            info = wax::distNames()[type].toUpperCase() + "   +" + juce::String (drive * 36.0f, 1) + " DB";
        }

        //------------------------------------------------------ FLANGER / PHASER
        void comb (juce::Graphics& g, juce::Rectangle<float> r, bool phaser)
        {
            const float rate = v (phaser ? "phsRate" : "flgRate"), depth = v (phaser ? "phsDepth" : "flgDepth") * 0.01f;
            const float fb = v (phaser ? "phsFb" : "flgFb") * 0.01f, mix = v (phaser ? "phsMix" : "flgMix") * 0.01f;
            const float lfo = std::sin (tw() * rate * t);
            hud::frame (g, r); hud::freqGrid (g, r); hud::hLines (g, r, 4);
            auto centreOf = [&] (float sweep) { return v ("phsFreq") * std::pow (2.0f, sweep * depth * 2.0f); };
            auto delayOf = [&] (float sweep) { return 0.0006f + 0.0025f * (0.5f + 0.5f * sweep) * depth; };
            auto response = [&] (float sweep)
            {
                juce::Path p;
                for (int i = 0; i <= 600; ++i)
                {
                    const float x = (float) i / 600.0f;
                    const float hz = 20.0f * std::pow (1000.0f, x);
                    float mag;
                    if (phaser)
                    {
                        float m = 1.0f;
                        for (int k = 0; k < 4; ++k)
                        {
                            const float d = std::log2 (hz / (centreOf (sweep) * std::pow (2.4f, (float) k))) * (3.0f + 4.0f * std::abs (fb));
                            m *= 1.0f - mix * 0.95f * std::exp (-d * d);
                        }
                        mag = m;
                    }
                    else
                    {
                        const std::complex<float> z = std::polar (1.0f, -tw() * hz * delayOf (sweep));
                        mag = std::abs (1.0f + mix * z / (1.0f - 0.9f * fb * z)) / (1.0f + mix / (1.0f - 0.9f * std::abs (fb)));
                    }
                    const auto pt = juce::Point<float> (r.getX() + x * r.getWidth(), r.getBottom() - juce::jlimit (0.0f, 1.0f, mag) * r.getHeight() * 0.9f);
                    if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
                }
                return p;
            };
            for (float s : { -1.0f, 1.0f })
            {
                g.setColour (col.withAlpha (0.18f));
                g.strokePath (response (s), juce::PathStrokeType (0.8f));
            }
            auto p = response (lfo);
            fillTo (g, p, r, r.getBottom());
            stroke (g, p);
            if (phaser)
                for (int k = 0; k < 4; ++k)
                {
                    const float hz = centreOf (lfo) * std::pow (2.4f, (float) k);
                    if (hz > 20000.0f) break;
                    const float x = hud::fx (hz, r);
                    juce::Path tri; tri.addTriangle (x - 4.0f, r.getY() + 2.0f, x + 4.0f, r.getY() + 2.0f, x, r.getY() + 8.0f);
                    g.setColour (col); g.fillPath (tri);
                    hud::dashed (g, { x, r.getY() + 9.0f }, { x, r.getBottom() }, col.withAlpha (0.25f));
                }
            else
            {
                const float hz = 0.5f / delayOf (lfo);
                const float x = hud::fx (hz, r);
                hud::dashed (g, { x, r.getY() }, { x, r.getBottom() }, col.withAlpha (0.5f));
                hud::dot (g, { x, r.getY() + 4.0f }, col, 2.0f);
            }
            // LFO phase dial
            const auto c = juce::Point<float> (r.getRight() - 16.0f, r.getY() + 16.0f);
            g.setColour (juce::Colours::white.withAlpha (0.15f)); g.drawEllipse (c.x - 11.0f, c.y - 11.0f, 22.0f, 22.0f, 1.0f);
            const float a = tw() * rate * t;
            g.setColour (col); g.drawLine (c.x, c.y, c.x + std::sin (a) * 10.0f, c.y - std::cos (a) * 10.0f, 1.4f);
            info = phaser ? "4 STAGES   CENTRE " + juce::String (juce::roundToInt (centreOf (lfo))) + " HZ"
                          : "DELAY " + juce::String (delayOf (lfo) * 1000.0f, 2) + " MS   FB " + juce::String (juce::roundToInt (fb * 100)) + "%";
        }

        //--------------------------------------------------------------- CHORUS
        void chorus (juce::Graphics& g, juce::Rectangle<float> r)
        {
            const float rate = v ("choRate"), depth = v ("choDepth") * 0.01f, mix = v ("choMix") * 0.01f;
            auto field = r.removeFromRight (juce::jmin (r.getHeight() * 2.0f, r.getWidth() * 0.38f));
            r.removeFromRight (14.0f);
            hud::frame (g, r); hud::hLines (g, r, 4); hud::vLines (g, r, 10);
            std::vector<std::pair<float, float>> voices;
            for (int k = 0; k < 3; ++k)
            {
                juce::Path p;
                for (int i = 0; i <= 160; ++i)
                {
                    const float x = (float) i / 160.0f;
                    const float d = std::sin (tw() * rate * (t - (1.0f - x) * 2.0f) + (float) k * 2.09f);
                    const auto pt = juce::Point<float> (r.getX() + x * r.getWidth(), r.getCentreY() - d * depth * r.getHeight() * 0.42f + ((float) k - 1.0f) * 6.0f);
                    if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
                }
                if (k == 1) stroke (g, p); else { g.setColour (col.withAlpha (0.5f)); g.strokePath (p, juce::PathStrokeType (1.1f)); }
                const float now = std::sin (tw() * rate * t + (float) k * 2.09f);
                hud::dot (g, { r.getRight(), r.getCentreY() - now * depth * r.getHeight() * 0.42f + ((float) k - 1.0f) * 6.0f }, col, 2.0f);
                voices.push_back ({ ((float) k - 1.0f) * 0.7f + now * 0.15f, 0.5f + 0.45f * mix });
            }
            g.setFont (mono (8.0f)); g.setColour (col::muted);
            g.drawText ("-2 S", r.toNearestInt().removeFromBottom (11).withTrimmedLeft (3), juce::Justification::left, false);
            g.drawText ("NOW", r.toNearestInt().removeFromBottom (11).withTrimmedRight (6), juce::Justification::right, false);
            hud::radar (g, field, voices, col);
            info = "3 VOICES   " + juce::String (rate, 2) + " HZ   DEPTH " + juce::String (juce::roundToInt (depth * 100)) + "%";
        }

        //---------------------------------------------------------------- DELAY
        void delay (juce::Graphics& g, juce::Rectangle<float> r)
        {
            const float fb = v ("dlyFb") * 0.01f, mix = v ("dlyMix") * 0.01f;
            const bool ping = v ("dlyPing") > 0.5f, sync = v ("dlySync") > 0.5f;
            const float ms = sync ? 500.0f * (float) wax::syncBeats ((int) v ("dlyDiv")) : v ("dlyMs");
            auto filt = r.removeFromRight (r.getWidth() * 0.28f);
            r.removeFromRight (12.0f);
            const float span = juce::jmax (1200.0f, ms * 7.0f);
            hud::frame (g, r);
            const float mid = r.getCentreY();
            for (float m = 0.0f; m <= span; m += 100.0f)   // time ruler
            {
                const float x = r.getX() + m / span * r.getWidth();
                const bool major = std::fmod (m, 500.0f) < 1.0f;
                g.setColour (juce::Colours::white.withAlpha (major ? 0.2f : 0.08f));
                g.drawVerticalLine (juce::roundToInt (x), r.getY(), r.getY() + (major ? 6.0f : 3.0f));
                if (major) { g.setColour (juce::Colours::white.withAlpha (0.04f)); g.drawVerticalLine (juce::roundToInt (x), r.getY() + 6.0f, r.getBottom()); }
                if (major && m > 0.0f) { g.setFont (mono (7.5f)); g.setColour (col::muted); g.drawText (juce::String (m / 1000.0f, 1) + "s", (int) x + 2, (int) r.getY() + 1, 30, 9, juce::Justification::left, false); }
            }
            g.setColour (juce::Colours::white.withAlpha (0.14f));
            g.drawHorizontalLine (juce::roundToInt (mid), r.getX(), r.getRight());
            g.setFont (mono (8.0f)); g.setColour (col::muted);
            g.drawText ("L", (int) r.getX() + 3, (int) r.getY() + 10, 10, 10, juce::Justification::left, false);
            g.drawText ("R", (int) r.getX() + 3, (int) r.getBottom() - 12, 10, 10, juce::Justification::left, false);
            juce::Path envL, envR;
            float level = 0.5f + 0.45f * mix;
            const float hMax = r.getHeight() * 0.42f;
            for (int k = 0; k < 32; ++k)
            {
                const float x = r.getX() + 14.0f + (float) k * ms / span * (r.getWidth() - 14.0f);
                if (x > r.getRight() - 2.0f || (k > 0 && level < 0.015f)) break;
                const bool up = k == 0 || ! ping || (k % 2 == 1);
                const float h = hMax * (k == 0 ? 1.0f : level);
                const float yTip = up ? mid - h : mid + h;
                g.setColour (col.withAlpha (0.12f)); g.fillRect (x - 4.0f, juce::jmin (mid, yTip), 8.0f, h);
                juce::Path s; s.startNewSubPath (x, mid); s.lineTo (x, yTip);
                stroke (g, s, k == 0 ? 2.0f : 1.4f);
                hud::dot (g, { x, yTip }, col, k == 0 ? 2.4f : 1.8f);
                if (! ping || k == 0)
                {
                    juce::Path s2; s2.startNewSubPath (x, mid); s2.lineTo (x, mid + h);
                    g.setColour (col.withAlpha (0.5f)); g.strokePath (s2, juce::PathStrokeType (1.0f));
                }
                if (k > 0) level *= juce::jmax (0.0f, fb);
            }
            for (int i = 0; i <= 80; ++i)   // feedback decay envelope
            {
                const float x = (float) i / 80.0f;
                const float steps = x * (r.getWidth() - 14.0f) * span / ms / r.getWidth();
                const float e = (0.5f + 0.45f * mix) * std::pow (juce::jmax (0.001f, fb), steps);
                const auto pt = juce::Point<float> (r.getX() + 14.0f + x * (r.getWidth() - 14.0f), mid - hMax * e);
                if (i == 0) envL.startNewSubPath (pt); else envL.lineTo (pt);
            }
            const float dl[] { 2.0f, 3.0f };
            g.setColour (col.withAlpha (0.35f));
            juce::Path dashedEnv; juce::PathStrokeType (1.0f).createDashedStroke (dashedEnv, envL, dl, 2);
            g.fillPath (dashedEnv);
            // feedback filter
            hud::frame (g, filt); hud::freqGrid (g, filt, false); hud::hLines (g, filt, 4);
            const float lo = v ("dlyLo"), hi = v ("dlyHi");
            juce::Path fr;
            for (int i = 0; i <= 120; ++i)
            {
                const float x = (float) i / 120.0f, hz = 20.0f * std::pow (1000.0f, x);
                const float m = 1.0f / std::sqrt (1.0f + std::pow (lo / hz, 4.0f)) / std::sqrt (1.0f + std::pow (hz / hi, 4.0f));
                const auto pt = juce::Point<float> (filt.getX() + x * filt.getWidth(), filt.getBottom() - m * filt.getHeight() * 0.85f);
                if (i == 0) fr.startNewSubPath (pt); else fr.lineTo (pt);
            }
            fillTo (g, fr, filt, filt.getBottom());
            stroke (g, fr, 1.2f);
            g.setFont (mono (7.5f)); g.setColour (col::muted);
            g.drawText ("FB FILTER", filt.toNearestInt().reduced (3, 2), juce::Justification::topLeft, false);
            info = (sync ? wax::syncNames()[(int) v ("dlyDiv")] + " = " : juce::String()) + juce::String (juce::roundToInt (ms)) + " MS   FB "
                   + juce::String (juce::roundToInt (fb * 100)) + "%" + (ping ? "   PING-PONG" : "");
        }

        //--------------------------------------------------------------- SQUASH
        void squash (juce::Graphics& g, juce::Rectangle<float> r)
        {
            const float depth = v ("cmpDepth") * 0.01f, out = v ("cmpGain"), speed = v ("cmpSpeed") * 0.01f;
            const bool multi = v ("cmpMulti") > 0.5f;
            auto box = r.removeFromLeft (r.getHeight());
            r.removeFromLeft (14.0f);
            hud::frame (g, box); hud::hLines (g, box, 6); hud::vLines (g, box, 6);
            hud::dashed (g, box.getBottomLeft(), box.getTopRight(), juce::Colours::white.withAlpha (0.2f));
            const float thr = -6.0f - 30.0f * depth, ratio = 1.0f + 9.0f * depth, up = 12.0f * depth;
            auto px = [&] (float db) { return box.getX() + box.getWidth() * (db + 60.0f) / 60.0f; };
            auto py = [&] (float db) { return box.getBottom() - box.getHeight() * (db + 60.0f) / 60.0f; };
            hud::dashed (g, { px (thr), box.getY() }, { px (thr), box.getBottom() }, col.withAlpha (0.35f));
            juce::Path p;
            for (int i = 0; i <= 120; ++i)
            {
                const float inDb = -60.0f + 60.0f * (float) i / 120.0f;
                float o = inDb > thr ? thr + (inDb - thr) / ratio : inDb + juce::jmin (up, (thr - inDb) * 0.5f);
                o = juce::jlimit (-60.0f, 0.0f, o + out);
                if (i == 0) p.startNewSubPath (px (inDb), py (o)); else p.lineTo (px (inDb), py (o));
            }
            stroke (g, p);
            hud::dot (g, { px (thr), py (juce::jlimit (-60.0f, 0.0f, thr + out)) }, col, 2.2f);
            // reduction meters
            auto scale = r.removeFromLeft (24.0f);
            g.setFont (mono (7.5f)); g.setColour (col::muted);
            for (int db = 0; db <= 24; db += 6)
                g.drawText (db == 0 ? "0" : "-" + juce::String (db), scale.toNearestInt().withY ((int) (r.getY() + (r.getHeight() - 12.0f) * (float) db / 24.0f) - 4).withHeight (9),
                            juce::Justification::right, false);
            const char* names[] { "LOW", "MID", "HIGH" };
            const int bands = multi ? 3 : 1;
            const float bw = (r.getWidth() - 10.0f * (float) (bands - 1)) / (float) bands;
            for (int b = 0; b < bands; ++b)
            {
                auto m = juce::Rectangle<float> (r.getX() + 4.0f + (float) b * (bw + 10.0f), r.getY(), bw - 4.0f, r.getHeight() - 12.0f);
                const float gr = juce::jlimit (0.0f, 1.0f, depth * (0.5f + 0.3f * std::sin (t * (1.0f + 2.0f * speed) * (1.3f + (float) b) + (float) b * 1.3f)));
                hud::frame (g, m);
                const int segs = (int) (m.getHeight() / 4.0f);
                for (int s = 0; s < segs; ++s)
                {
                    const float frac = (float) s / (float) segs;
                    const bool lit = frac < gr;
                    g.setColour (lit ? col.withAlpha (on ? 0.9f : 0.4f) : juce::Colours::white.withAlpha (0.04f));
                    g.fillRect (m.getX() + 2.0f, m.getY() + 2.0f + (float) s * 4.0f, m.getWidth() - 4.0f, 2.5f);
                }
                g.setFont (mono (8.0f)); g.setColour (col::muted);
                g.drawText (juce::String (multi ? names[b] : "FULL") + "  -" + juce::String (gr * 24.0f, 1), m.withY (m.getBottom() + 1.0f).withHeight (11.0f).toNearestInt(),
                            juce::Justification::centred, false);
            }
            info = "THR " + juce::String (juce::roundToInt (thr)) + " DB   " + juce::String (ratio, 1) + ":1   UP +" + juce::String (juce::roundToInt (up)) + " DB";
        }

        //--------------------------------------------------------------- REVERB
        void reverb (juce::Graphics& g, juce::Rectangle<float> r)
        {
            const float size = v ("revSize") * 0.01f, damp = v ("revDamp") * 0.01f, mix = v ("revMix") * 0.01f, width = v ("revWidth") * 0.01f;
            const float rt = 0.3f + size * 4.5f;
            const float span = rt * 1.15f;
            hud::frame (g, r);
            const int rows = 12, cols = 56;
            const float cw = r.getWidth() / (float) cols, ch = (r.getHeight() - 11.0f) / (float) rows;
            juce::Random rnd (11);
            for (int c = 0; c < cols; ++c)
            {
                const float tm = ((float) c + 0.5f) / (float) cols * span;
                for (int b = 0; b < rows; ++b)
                {
                    const float bandHi = (float) b / (float) (rows - 1);                     // 0 = low, 1 = high
                    const float decay = rt * (1.0f - damp * 0.85f * bandHi);
                    float e = std::exp (-6.9f * tm / juce::jmax (0.05f, decay));
                    if (tm < 0.08f * (0.5f + size)) e *= rnd.nextFloat() < 0.35f ? 1.0f : 0.35f;   // early reflections
                    e *= 0.4f + 0.6f * mix;
                    if (e < 0.02f) continue;
                    g.setColour (col.withAlpha (std::pow (juce::jlimit (0.0f, 1.0f, e), 0.5f) * (on ? 0.8f : 0.3f)));
                    g.fillRect (r.getX() + (float) c * cw + 0.5f, r.getY() + (float) (rows - 1 - b) * ch + 0.5f, cw - 1.0f, ch - 1.0f);
                }
            }
            juce::Path envp;
            for (int i = 0; i <= 100; ++i)
            {
                const float x = (float) i / 100.0f;
                const float e = std::exp (-6.9f * x * span / rt);
                const auto pt = juce::Point<float> (r.getX() + x * r.getWidth(), r.getBottom() - 11.0f - e * (r.getHeight() - 11.0f));
                if (i == 0) envp.startNewSubPath (pt); else envp.lineTo (pt);
            }
            stroke (g, envp, 1.3f);
            g.setFont (mono (7.5f)); g.setColour (col::muted);
            for (float s = 0.5f; s < span; s += 0.5f)
                g.drawText (juce::String (s, 1) + "s", (int) (r.getX() + s / span * r.getWidth()) - 12, (int) r.getBottom() - 10, 24, 10, juce::Justification::centred, false);
            g.drawText ("HI", r.toNearestInt().reduced (3, 1), juce::Justification::topLeft, false);
            g.drawText ("LO", r.toNearestInt().withTrimmedBottom (12).reduced (3, 1), juce::Justification::bottomLeft, false);
            info = "RT60 " + juce::String (rt, 2) + " S   DAMP " + juce::String (juce::roundToInt (damp * 100)) + "%   WIDTH " + juce::String (juce::roundToInt (width * 100)) + "%";
        }

        //------------------------------------------------------------------- EQ
        void eq (juce::Graphics& g, juce::Rectangle<float> r)
        {
            const float lf = v ("eqLoF"), lg = v ("eqLoG"), mf = v ("eqMidF"), mg = v ("eqMidG"), mq = v ("eqMidQ"), hf = v ("eqHiF"), hg = v ("eqHiG");
            auto lo = [&] (float hz) { return lg / (1.0f + std::pow (hz / lf, 2.0f)); };
            auto hi = [&] (float hz) { return hg / (1.0f + std::pow (hf / hz, 2.0f)); };
            auto md = [&] (float hz) { const float d = std::log2 (hz / mf) * mq * 1.4f; return mg * std::exp (-d * d); };
            auto y = [&] (float d) { return r.getCentreY() - d / 20.0f * r.getHeight() * 0.48f; };
            hud::frame (g, r); hud::freqGrid (g, r);
            for (int d : { -12, -6, 6, 12 })
            {
                g.setColour (juce::Colours::white.withAlpha (0.05f));
                g.drawHorizontalLine (juce::roundToInt (y ((float) d)), r.getX(), r.getRight());
                g.setFont (mono (7.5f)); g.setColour (col::muted);
                g.drawText ((d > 0 ? "+" : "") + juce::String (d), (int) r.getRight() - 22, (int) y ((float) d) - 5, 20, 10, juce::Justification::right, false);
            }
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            g.drawHorizontalLine (juce::roundToInt (r.getCentreY()), r.getX(), r.getRight());
            auto curve = [&] (auto fn)
            {
                juce::Path p;
                for (int i = 0; i <= 240; ++i)
                {
                    const float x = (float) i / 240.0f;
                    const auto pt = juce::Point<float> (r.getX() + x * r.getWidth(), y (fn (20.0f * std::pow (1000.0f, x))));
                    if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
                }
                return p;
            };
            g.setColour (col.withAlpha (0.3f));
            g.strokePath (curve (lo), juce::PathStrokeType (0.8f));
            g.strokePath (curve (md), juce::PathStrokeType (0.8f));
            g.strokePath (curve (hi), juce::PathStrokeType (0.8f));
            auto total = curve ([&] (float hz) { return lo (hz) + md (hz) + hi (hz); });
            fillTo (g, total, r, r.getCentreY());
            stroke (g, total);
            int n = 1;
            for (auto [hz, gn] : { std::pair<float, float> { lf, lg }, { mf, mg }, { hf, hg } })
            {
                const auto c = juce::Point<float> (hud::fx (hz, r), y (lo (hz) + md (hz) + hi (hz)));
                g.setColour (juce::Colours::black); g.fillEllipse (c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f);
                g.setColour (col); g.drawEllipse (c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f, 1.4f);
                g.setFont (mono (8.5f));
                g.drawText (juce::String (n++), juce::Rectangle<float> (c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f).toNearestInt(), juce::Justification::centred, false);
                g.setColour (col::muted); g.setFont (mono (7.5f));
                g.drawText ((gn >= 0 ? "+" : "") + juce::String (gn, 1), (int) c.x - 20, (int) c.y + 8, 40, 10, juce::Justification::centred, false);
            }
            info = "LO " + juce::String (juce::roundToInt (lf)) + "   MID " + juce::String (juce::roundToInt (mf)) + "   HI " + juce::String (juce::roundToInt (hf)) + " HZ";
        }

        juce::AudioProcessorValueTreeState& st;
        Kind kind;
        juce::String onId, info;
        std::vector<std::atomic<float>*> params;
        double lastKey = -1.0;
        bool lastOn = false;
        unsigned tick = 0;
        bool on = true;
        float t = 0.0f;
        juce::Colour col = col::neon;
    };

    /** Line-art badge for an effect (the label block of each rack row). */
    void fxIcon (juce::Graphics& g, FxDisplay::Kind k, juce::Rectangle<float> r, juce::Colour c)
    {
        const float tw = juce::MathConstants<float>::twoPi;
        juce::Path p;
        auto wave = [&] (float amp, float cyc, float ph, float dy, std::function<float (float)> f = nullptr)
        {
            juce::Path w;
            for (int i = 0; i <= 60; ++i)
            {
                const float x = (float) i / 60.0f;
                float s = std::sin (tw * cyc * x + ph);
                if (f) s = f (s);
                const auto pt = juce::Point<float> (r.getX() + x * r.getWidth(), r.getCentreY() + dy - s * amp * r.getHeight() * 0.5f);
                if (i == 0) w.startNewSubPath (pt); else w.lineTo (pt);
            }
            return w;
        };
        switch (k)
        {
            case FxDisplay::Hyper:
                for (int i = -2; i <= 2; ++i) { g.setColour (c.withAlpha (i == 0 ? 1.0f : 0.35f)); g.strokePath (wave (0.6f, 1.5f + 0.08f * (float) i, (float) i * 0.4f, 0), juce::PathStrokeType (i == 0 ? 1.6f : 1.0f)); }
                return;
            case FxDisplay::Dist:
                g.setColour (c.withAlpha (0.3f)); g.strokePath (wave (0.8f, 1.5f, 0, 0), juce::PathStrokeType (1.0f));
                glowPath (g, wave (0.8f, 1.5f, 0, 0, [] (float s) { return std::tanh (s * 4.0f); }), c, 1.5f);
                return;
            case FxDisplay::Flanger:
            {
                juce::Path w;
                for (int i = 0; i <= 80; ++i)
                {
                    const float x = (float) i / 80.0f;
                    const float m = 0.5f + 0.5f * std::cos (tw * x * 4.0f * (0.6f + x));
                    const auto pt = juce::Point<float> (r.getX() + x * r.getWidth(), r.getBottom() - m * r.getHeight());
                    if (i == 0) w.startNewSubPath (pt); else w.lineTo (pt);
                }
                glowPath (g, w, c, 1.4f);
                return;
            }
            case FxDisplay::Phaser:
            {
                const auto cc = r.getCentre();
                for (int i = 0; i < 3; ++i)
                {
                    const float rad = r.getHeight() * (0.18f + 0.14f * (float) i);
                    juce::Path a; a.addCentredArc (cc.x, cc.y, rad, rad, 0.0f, (float) i * 1.1f, (float) i * 1.1f + 4.4f, true);
                    g.setColour (c.withAlpha (0.4f + 0.3f * (float) i)); g.strokePath (a, juce::PathStrokeType (1.4f));
                }
                return;
            }
            case FxDisplay::Chorus:
                for (int i = 0; i < 3; ++i) { g.setColour (c.withAlpha (i == 1 ? 1.0f : 0.45f)); g.strokePath (wave (0.55f, 2.0f, (float) i * 0.6f, ((float) i - 1.0f) * 3.0f), juce::PathStrokeType (i == 1 ? 1.5f : 1.0f)); }
                return;
            case FxDisplay::Delay:
                for (int i = 0; i < 6; ++i)
                {
                    const float x = r.getX() + r.getWidth() * (0.06f + 0.17f * (float) i), h = r.getHeight() * std::pow (0.68f, (float) i);
                    g.setColour (c.withAlpha (1.0f - 0.13f * (float) i)); g.fillRect (x, r.getBottom() - h, 3.0f, h);
                }
                return;
            case FxDisplay::Squash:
            {
                juce::Path w; w.startNewSubPath (r.getX(), r.getBottom()); w.lineTo (r.getCentreX(), r.getCentreY()); w.lineTo (r.getRight(), r.getCentreY() - r.getHeight() * 0.12f);
                glowPath (g, w, c, 1.5f);
                g.setColour (c.withAlpha (0.35f));
                g.drawLine (r.getX(), r.getBottom(), r.getRight(), r.getY(), 1.0f);
                return;
            }
            case FxDisplay::Reverb:
                for (int i = 0; i < 5; ++i)
                {
                    const float rad = r.getHeight() * (0.12f + 0.16f * (float) i);
                    juce::Path a; a.addCentredArc (r.getX() + 6.0f, r.getCentreY(), rad, rad, 0.0f, 0.6f, juce::MathConstants<float>::pi - 0.6f, true);
                    g.setColour (c.withAlpha (1.0f - 0.17f * (float) i)); g.strokePath (a, juce::PathStrokeType (1.3f));
                }
                return;
            case FxDisplay::Eq:
            {
                juce::Path w;
                for (int i = 0; i <= 60; ++i)
                {
                    const float x = (float) i / 60.0f;
                    const float d = (x - 0.55f) * 6.0f;
                    const float yv = 0.35f * std::exp (-d * d) - 0.25f / (1.0f + std::pow (x / 0.15f, 3.0f)) + 0.2f / (1.0f + std::pow (0.85f / juce::jmax (0.01f, x), 6.0f));
                    const auto pt = juce::Point<float> (r.getX() + x * r.getWidth(), r.getCentreY() - yv * r.getHeight());
                    if (i == 0) w.startNewSubPath (pt); else w.lineTo (pt);
                }
                glowPath (g, w, c, 1.4f);
                return;
            }
        }
        juce::ignoreUnused (p);
    }

    /** One effect in the rack: label block, analysis screen, controls. */
    class FxRow final : public Section
    {
    public:
        static constexpr int rowH = 158, labelW = 170, screenW = 470;

        FxRow (WaxXpertAudioProcessor& p, juce::String title, juce::String onId, FxDisplay::Kind k, std::vector<std::tuple<juce::String, juce::String, bool>> ks,
               std::vector<juce::String> combos_ = {}, std::vector<std::pair<juce::String, juce::String>> toggles = {})
            : Section (p, std::move (title), onId), kind (k), display (p, k, onId)
        {
            addAndMakeVisible (display);
            for (auto& [id, l, b] : ks) knobsList.push_back (knob (id, l, b));
            for (auto& id : combos_) boxes.push_back (combo (id));
            for (auto& [id, txt] : toggles) keys.push_back (toggle (id, txt));
        }
        void refresh (bool visible)
        {
            Section::refresh();
            if (visible) display.refresh();
        }
        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (2.0f);
            module (g, r, 6.0f, 0.0f);
            auto lb = juce::Rectangle<float> (r.getX() + 1.0f, r.getY() + 1.0f, (float) labelW - 4.0f, r.getHeight() - 2.0f);
            juce::Path lp; lp.addRoundedRectangle (lb.getX(), lb.getY(), lb.getWidth(), lb.getHeight(), 5.0f, 5.0f, true, false, true, false);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff262a30), 0, lb.getY(), juce::Colour (0xff17191d), 0, lb.getBottom(), false));
            g.fillPath (lp);
            g.setColour (juce::Colours::black); g.drawVerticalLine (juce::roundToInt (lb.getRight()), lb.getY(), lb.getBottom());
            g.setColour (juce::Colour (0xff3a4047)); g.drawVerticalLine (juce::roundToInt (lb.getRight()) + 1, lb.getY(), lb.getBottom());
            const bool on = onButton == nullptr || onButton->getToggleState();
            g.setColour (on ? col::neon : juce::Colour (0xff3a4047));
            g.fillRect (lb.getX(), lb.getY() + 8.0f, 2.0f, lb.getHeight() - 16.0f);   // status rail
            g.setFont (font (14.0f, true, 0.22f));
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawText (title, 40, 12, labelW - 46, 20, juce::Justification::centredLeft, false);
            g.setColour (on ? col::text : col::muted);
            g.drawText (title, 40, 11, labelW - 46, 20, juce::Justification::centredLeft, false);
            const bool hasControls = ! boxes.empty() || ! keys.empty();
            auto ir = juce::Rectangle<float> (18.0f, 42.0f, (float) labelW - 36.0f, hasControls ? 44.0f : 84.0f);
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (ir.expanded (4.0f).toNearestInt());
                fxIcon (g, kind, ir, on ? col::neon : col::muted);
            }
            if (keys.empty())
            {
                g.setFont (mono (8.0f)); g.setColour (col::muted);
                g.drawText (juce::String::formatted ("FX %02d", (int) kind + 1), labelW - 52, getHeight() - 18, 40, 10, juce::Justification::right, false);
            }
        }
        void resized() override
        {
            if (onButton) onButton->setBounds (12, 10, 24, 22);
            int y = getHeight() - 62;
            for (auto* b : boxes) { b->setBounds (14, y, labelW - 28, 22); y += 28; }
            int x = 14;
            const int kw = keys.empty() ? 0 : (labelW - 28 - 6 * ((int) keys.size() - 1)) / (int) keys.size();
            for (auto* k : keys) { k->setBounds (x, boxes.empty() ? getHeight() - 48 : y, kw, 22); x += kw + 6; }
            const int n = (int) knobsList.size();
            const int sw = juce::jlimit (screenW, 640, getWidth() - labelW - 34 - n * 84);
            display.setBounds (labelW + 8, 10, sw, getHeight() - 20);
            const int area = getWidth() - (labelW + 8 + sw + 14) - 12;
            const int kwid = juce::jmin (96, area / juce::jmax (1, n));
            const int x0 = labelW + 8 + sw + 14 + (area - kwid * n) / 2;
            for (int i = 0; i < n; ++i) knobsList[(size_t) i]->setBounds (x0 + i * kwid, 22, kwid, getHeight() - 40);
        }
    private:
        FxDisplay::Kind kind;
        FxDisplay display;
        std::vector<ModKnob*> knobsList;
        std::vector<juce::ComboBox*> boxes;
        std::vector<juce::TextButton*> keys;
    };

    /** The chain list: order, on / off, click to jump to the effect. */
    class FxChainList final : public Section
    {
    public:
        FxChainList (WaxXpertAudioProcessor& p, std::vector<std::pair<juce::String, juce::String>> fx, std::function<void (int)> jump)
            : Section (p, "FX CHAIN"), entries (std::move (fx)), onJump (std::move (jump))
        {
            for (size_t i = 0; i < entries.size(); ++i)
            {
                auto* led = toggle (entries[i].second, "");
                led->getProperties().set ("ledDot", true);
                leds.push_back (led);
                auto* b = names.add (new juce::TextButton (entries[i].first));
                b->getProperties().set ("small", true);
                b->onClick = [this, i] { onJump ((int) i); };
                b->setTooltip ("Show " + entries[i].first);
                addAndMakeVisible (b);
            }
        }
        void refresh() override
        {
            Section::refresh();
            juce::String mask;
            for (auto* l : leds) mask << (l->getToggleState() ? "1" : "0");
            if (mask != lastMask) { lastMask = mask; repaint(); }
        }
        void resized() override
        {
            for (size_t i = 0; i < leds.size(); ++i)
            {
                const int y = 60 + (int) i * 50;
                leds[i]->setBounds (34, y + 6, 24, 22);
                names[(int) i]->setBounds (64, y + 4, getWidth() - 80, 26);
            }
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setFont (mono (8.5f)); g.setColour (col::muted);
            g.drawText ("SIGNAL  >  OUT", 14, 40, getWidth() - 28, 12, juce::Justification::centredLeft, false);
            for (size_t i = 0; i < leds.size(); ++i)
            {
                const int y = 60 + (int) i * 50;
                g.setColour (col::muted);
                g.drawText (juce::String::formatted ("%02d", (int) i + 1), 12, y + 11, 20, 12, juce::Justification::left, false);
                if (i + 1 < leds.size())   // signal line to the next slot
                {
                    const bool lit = leds[i]->getToggleState();
                    g.setColour (lit ? col::neon.withAlpha (0.7f) : juce::Colour (0xff30353b));
                    g.fillRect (45.0f, (float) y + 29.0f, 2.0f, 27.0f);
                }
            }
            const int yEnd = 60 + (int) leds.size() * 50;
            g.setColour (col::muted);
            g.setFont (font (10.0f, false, 0.03f));
            g.drawFittedText ("Click a name to jump to it. Scroll the rack with the wheel over the screens.",
                              14, yEnd + 6, getWidth() - 28, 60, juce::Justification::topLeft, 4, 1.0f);
        }
    private:
        std::vector<std::pair<juce::String, juce::String>> entries;
        std::function<void (int)> onJump;
        std::vector<juce::TextButton*> leds;
        juce::OwnedArray<juce::TextButton> names;
        juce::String lastMask;
    };

    class FxPage final : public PageBase
    {
    public:
        explicit FxPage (WaxXpertAudioProcessor& p)
            : chain (p, { { "HYPER", "hypOn" }, { "DISTORTION", "dstOn" }, { "FLANGER", "flgOn" }, { "PHASER", "phsOn" }, { "CHORUS", "choOn" },
                          { "DELAY", "dlyOn" }, { "SQUASH", "cmpOn" }, { "REVERB", "revOn" }, { "EQ", "eqOn" } },
                     [this] (int i) { view.setViewPosition (0, juce::jmin (rows[i]->getY(), rack.getHeight() - view.getHeight())); })
        {
            using K = std::tuple<juce::String, juce::String, bool>;
            using D = FxDisplay;
            getProperties().set ("plate", true);
            add (new FxRow (p, "HYPER", "hypOn", D::Hyper, { K { "hypRate", "Rate", false }, K { "hypDepth", "Depth", false }, K { "hypMix", "Mix", false } }));
            add (new FxRow (p, "DISTORTION", "dstOn", D::Dist, { K { "dstDrive", "Drive", false }, K { "dstMix", "Mix", false } }, { "dstType" }));
            add (new FxRow (p, "FLANGER", "flgOn", D::Flanger, { K { "flgRate", "Rate", false }, K { "flgDepth", "Depth", false }, K { "flgFb", "Feedback", true }, K { "flgMix", "Mix", false } }));
            add (new FxRow (p, "PHASER", "phsOn", D::Phaser, { K { "phsRate", "Rate", false }, K { "phsDepth", "Depth", false }, K { "phsFreq", "Freq", false }, K { "phsFb", "Feedback", true }, K { "phsMix", "Mix", false } }));
            add (new FxRow (p, "CHORUS", "choOn", D::Chorus, { K { "choRate", "Rate", false }, K { "choDepth", "Depth", false }, K { "choFb", "Feedback", false }, K { "choMix", "Mix", false } }));
            add (new FxRow (p, "DELAY", "dlyOn", D::Delay, { K { "dlyMs", "Time", false }, K { "dlyFb", "Feedback", false }, K { "dlyLo", "Low cut", false }, K { "dlyHi", "High cut", false }, K { "dlyMix", "Mix", false } },
                            { "dlyDiv" }, { { "dlySync", "SYNC" }, { "dlyPing", "PING" } }));
            add (new FxRow (p, "SQUASH", "cmpOn", D::Squash, { K { "cmpDepth", "Depth", false }, K { "cmpSpeed", "Speed", false }, K { "cmpGain", "Output", true } }, {}, { { "cmpMulti", "MULTI" } }));
            add (new FxRow (p, "REVERB", "revOn", D::Reverb, { K { "revSize", "Size", false }, K { "revDamp", "Damping", false }, K { "revWidth", "Width", false }, K { "revMix", "Mix", false } }));
            add (new FxRow (p, "EQ", "eqOn", D::Eq, { K { "eqLoF", "Low", false }, K { "eqLoG", "Gain", true }, K { "eqMidF", "Mid", false }, K { "eqMidG", "Gain", true },
                                                   K { "eqMidQ", "Q", false }, K { "eqHiF", "High", false }, K { "eqHiG", "Gain", true } }));
            addAndMakeVisible (chain);
            view.setViewedComponent (&rack, false);
            view.setScrollBarsShown (true, false);
            view.setScrollBarThickness (8);
            view.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff4a5158));
            view.setSingleStepSizes (0, 40);
            view.setComponentID ("fxView");
            addAndMakeVisible (view);
        }
        void refresh() override
        {
            chain.refresh();
            const auto area = view.getViewArea();
            for (auto* r : rows) r->refresh (area.intersects (r->getBounds()));
        }
        void resized() override
        {
            chain.setBounds (10, 6, 220, 816);
            view.setBounds (238, 6, getWidth() - 248, 816);
            const int w = view.getWidth() - 12;
            rack.setSize (w, rows.size() * (FxRow::rowH + 6));
            for (int i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, i * (FxRow::rowH + 6), w, FxRow::rowH);
        }
        void paint (juce::Graphics& g) override { faceplate (g, getLocalBounds().toFloat()); }
    private:
        void add (FxRow* r) { rows.add (r); rack.addAndMakeVisible (r); }
        FxChainList chain;
        juce::Viewport view;
        juce::Component rack;
        juce::OwnedArray<FxRow> rows;
    };

    //==========================================================================
    //  GEN PAGE: prompt engine + voice engine
    //==========================================================================
    void styleEditor (juce::TextEditor& e, const juce::String& hint)
    {
        e.setFont (font (16.0f, false, 0.02f));
        e.setIndents (14, 12);
        e.setTextToShowWhenEmpty (hint, col::muted);
        e.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff050607));
        e.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff3a4047));
        e.setColour (juce::TextEditor::focusedOutlineColourId, col::neon);
        e.setColour (juce::TextEditor::textColourId, col::text);
    }

    void primary (juce::TextButton& b)   // a lit key: the main action of a panel
    {
        b.setClickingTogglesState (false);
        b.setToggleState (true, juce::dontSendNotification);
    }

    class PromptPanel final : public Section
    {
    public:
        explicit PromptPanel (WaxXpertAudioProcessor& p) : Section (p, "PROMPT ENGINE  -  DESCRIBE A SOUND"), view (p, 0)
        {
            styleEditor (input, "ex: som de lazer, corda organica, pad escuro evoluindo, acid bass...");
            input.onReturnKey = [this] { run (0); };
            addAndMakeVisible (input);
            go.setButtonText ("GENERATE"); primary (go);
            go.onClick = [this] { run (0); };
            again.setButtonText ("VARIATE");
            again.setTooltip ("Same description, different details");
            again.onClick = [this] { run (++variation); };
            addAndMakeVisible (go); addAndMakeVisible (again);
            engine.setTooltip ("Who designs the sound. OFFLINE: built-in generator. OLLAMA: free AI running on your computer. CLAUDE: online, needs an Anthropic API key.");
            engine.onClick = [this]
            {
                juce::PopupMenu m;
                const int cur = proc.getAiEngine();
                m.addItem (1, "OFFLINE - built-in generator", true, cur == 0);
                m.addItem (2, "OLLAMA - free AI on this computer", true, cur == 1);
                m.addItem (3, "CLAUDE - online (API key)", true, cur == 2);
                juce::Component::SafePointer<PromptPanel> safe (this);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&engine), [safe] (int r)
                {
                    if (safe == nullptr || r == 0) return;
                    safe->proc.setAiEngine (r - 1);
                    if (r == 3 && ! safe->proc.hasAiKey()) safe->askKey();
                    if (r == 2) safe->checkOllama (false);
                    safe->updateEngine();
                });
            };
            keyBtn.onClick = [this] { if (proc.getAiEngine() == 1) checkOllama (true); else askKey(); };
            addAndMakeVisible (engine); addAndMakeVisible (keyBtn);
            updateEngine();
            for (auto* t : { "laser zap", "corda organica", "dark evolving pad", "acid bass", "glass bells", "wobble growl",
                             "ocean wind", "8-bit lead", "warm keys", "riser sweep", "robot glitch", "choir huge" })
            {
                auto* b = chips.add (new juce::TextButton (t));
                b->getProperties().set ("small", true);
                b->onClick = [this, b] { input.setText (b->getButtonText(), false); run (0); };
                addAndMakeVisible (b);
            }
            addAndMakeVisible (view);
        }
        void refresh() override
        {
            Section::refresh(); view.refresh();
            const auto st = proc.getAiStatus();
            const int aiKey = st.state * 100000 + (st.state == 1 ? (int) st.seconds : 0) + st.message.hashCode() % 997;
            if (aiKey != lastAi)
            {
                lastAi = aiKey;
                go.setEnabled (st.state != 1); again.setEnabled (st.state != 1);
                repaint();
            }
            const auto& last = proc.getLastPrompt();
            if (last.preset.name != shownName)
            {
                shownName = last.preset.name; sound = last.sound; tags = last.tags;
                if (! input.hasKeyboardFocus (true)) input.setText (proc.getLastPromptText(), false);
                repaint();
            }
        }
        void resized() override
        {
            input.setBounds (20, 70, getWidth() - 40, 46);
            go.setBounds (20, 126, 170, 34);
            again.setBounds (198, 126, 120, 34);
            engine.setBounds (334, 126, 190, 34);
            keyBtn.setBounds (getWidth() - 20 - 150, 126, 150, 34);
            const int cw = (getWidth() - 40 - 5 * 8) / 6;
            for (int i = 0; i < chips.size(); ++i)
                chips[i]->setBounds (20 + (i % 6) * (cw + 8), 196 + (i / 6) * 32, cw, 26);
            view.setBounds (20, 498, getWidth() - 40, getHeight() - 518);
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::muted);
            g.setFont (font (10.0f, false, 0.04f));
            g.drawText (useAI() ? "Portuguese or English. The AI designs the whole patch and new wavetables from your words; VARIATE asks for a different design."
                                : "Portuguese or English. Words pick the sound family; every press also builds a new wavetable. VARIATE = new seed each time.",
                        20, 44, getWidth() - 40, 18, juce::Justification::centredLeft, true);
            g.setFont (font (9.0f, true, 0.2f));
            g.drawText ("TRY", 20, 178, 100, 14, juce::Justification::centredLeft, false);

            auto res = juce::Rectangle<float> (20.0f, 270.0f, (float) getWidth() - 40.0f, 214.0f);
            screen (g, res, true);
            g.setFont (font (9.0f, true, 0.2f));
            g.setColour (col::muted);
            g.drawText ("RESULT", (int) res.getX() + 14, (int) res.getY() + 10, 200, 12, juce::Justification::centredLeft, false);
            const auto st = proc.getAiStatus();
            if (st.state != 0)
            {
                g.setFont (mono (10.0f));
                g.setColour (st.state == 3 ? col::magenta : st.state == 1 ? col::lime : col::neon);
                g.drawText ((st.state == 3 && st.message.length() > 60 ? juce::String ("ERROR") : st.message.toUpperCase()) + (st.seconds > 0.0 ? "  " + juce::String (st.seconds, st.state == 1 ? 0 : 1) + " s" : juce::String()),
                            (int) res.getX() + 90, (int) res.getY() + 9, (int) res.getWidth() - 104, 14, juce::Justification::centredRight, false);
            }
            if (st.state == 1)
            {
                g.setColour (col::lime);
                g.setFont (font (20.0f, true, 0.12f));
                const bool local = proc.getAiEngine() == 1;
                g.drawText (local ? "DESIGNING ON YOUR COMPUTER..." : "DESIGNING WITH CLAUDE...", res.reduced (14.0f).toNearestInt(), juce::Justification::centred, false);
                g.setFont (font (11.0f, false, 0.03f)); g.setColour (col::muted);
                g.drawText (local ? "a local model can take 1-5 minutes - you can keep playing" : "usually 20-60 s - you can keep playing", res.reduced (14.0f).withTrimmedTop (60.0f).toNearestInt(), juce::Justification::centred, false);
                return;
            }
            if (st.state == 3 && st.message.length() > 60)   // a long error: show all of it, wrapped
            {
                g.setColour (col::magenta);
                g.setFont (font (13.0f, false, 0.02f));
                g.drawFittedText (st.message, res.reduced (24.0f).withTrimmedTop (16.0f).toNearestInt(), juce::Justification::centred, 6, 1.0f);
                return;
            }
            if (sound.isEmpty())
            {
                g.setFont (font (13.0f, false, 0.02f));
                g.drawText ("Type a description and press GENERATE. The patch replaces the current one; save it from the preset bar.",
                            res.reduced (14.0f).toNearestInt(), juce::Justification::centred, true);
                return;
            }
            g.setColour (col::neon);
            g.setFont (font (24.0f, true, 0.12f));
            g.drawText (sound.toUpperCase(), (int) res.getX() + 14, (int) res.getY() + 26, 420, 30, juce::Justification::centredLeft, false);
            float x = res.getX() + 14.0f;
            if (tags.contains ("claude"))
            {
                g.setColour (col::text.withAlpha (0.9f));
                g.setFont (font (11.0f, false, 0.02f));
                g.drawFittedText (st.description, juce::Rectangle<int> ((int) x, (int) res.getY() + 58, (int) res.getWidth() - 28, 34), juce::Justification::topLeft, 2, 0.9f);
            }
            else
            {
                g.setFont (font (9.5f, true, 0.16f));
                for (auto& t : tags)
                {
                    const float w = (float) t.length() * 8.0f + 20.0f;
                    auto pill = juce::Rectangle<float> (x, res.getY() + 62.0f, w, 20.0f);
                    g.setColour (col::neon.withAlpha (0.12f)); g.fillRoundedRectangle (pill, 10.0f);
                    g.setColour (col::neon.withAlpha (0.7f)); g.drawRoundedRectangle (pill, 10.0f, 1.0f);
                    g.setColour (col::text); g.drawText (t.toUpperCase(), pill.toNearestInt(), juce::Justification::centred, false);
                    x += w + 6.0f;
                }
            }
            g.setFont (mono (11.5f));
            int y = (int) res.getY() + 94;
            for (auto& line : summary())
            {
                g.setColour (col::text.withAlpha (0.85f));
                g.drawText (line, (int) res.getX() + 14, y, (int) res.getWidth() - 28, 16, juce::Justification::centredLeft, false);
                y += 18;
            }
        }

    private:
        bool useAI() const { const int e = proc.getAiEngine(); return e == 1 || (e == 2 && proc.hasAiKey()); }
        void updateEngine()
        {
            const int e = proc.getAiEngine();
            engine.setButtonText (e == 1 ? "ENGINE: OLLAMA" : e == 2 && proc.hasAiKey() ? "ENGINE: CLAUDE" : "ENGINE: OFFLINE");
            keyBtn.setVisible (e != 0);
            if (e == 1)
            {
                keyBtn.setButtonText ("MODEL " + proc.getOllamaModel());
                keyBtn.setTooltip ("The Ollama model that designs the sound. Click to pick one of the models installed on this computer.");
            }
            else
            {
                keyBtn.setButtonText (proc.hasAiKey() ? "AI KEY " + proc.getAiKeyMasked() : "SET AI KEY");
                keyBtn.setTooltip ("Anthropic API key for the CLAUDE engine. Stored in your user settings, never in the project or presets.");
            }
            repaint();
        }
        /** Looks for Ollama in the background; then offers the installed models (or explains what is missing). */
        void checkOllama (bool pick)
        {
            juce::Component::SafePointer<PromptPanel> safe (this);
            const auto host = wax::ai::Settings::ollamaHost();
            keyBtn.setButtonText ("SEARCHING OLLAMA...");
            juce::Thread::launch ([safe, host, pick]
            {
                const auto probe = wax::ai::probeOllama (host);
                juce::MessageManager::callAsync ([safe, probe, pick]
                {
                    if (safe == nullptr) return;
                    if (probe.reachable && probe.host != wax::ai::Settings::ollamaHost()) wax::ai::Settings::setOllamaHost (probe.host);
                    safe->ollamaDialog (probe, pick);
                    safe->updateEngine();
                });
            });
        }
        void ollamaDialog (const wax::ai::OllamaProbe& probe, bool pick)
        {
            const auto current = proc.getOllamaModel();
            const auto& models = probe.models;
            if (! probe.reachable)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Ollama not found",
                    "WaxXpert could not reach Ollama on this computer.\n\n"
                    "1. Check that Ollama is open (llama icon next to the clock). If not, open it from the Start menu.\n"
                    "2. Test it: open http://127.0.0.1:11434 in your browser. It should say \"Ollama is running\".\n"
                    "3. Then choose ENGINE > OLLAMA again.\n\n"
                    "Not installed yet? Get it at ollama.com, then in cmd run:\n      ollama pull " + current, "OK", this);
                return;
            }
            if (models.isEmpty())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Ollama has no model",
                    "Ollama is running, but no model is installed yet.\n\nIn cmd run:\n      ollama pull " + current
                    + "\n\nWhen it says success, press GENERATE.", "OK", this);
                return;
            }
            if (! models.contains (current) && models.size() == 1)   // only one model: just use it
            {
                proc.setOllamaModel (models[0]);
                updateEngine();
                if (! pick) return;
            }
            if (! pick && models.contains (proc.getOllamaModel())) return;   // all set
            auto* w = new juce::AlertWindow ("Ollama model",
                                             models.contains (proc.getOllamaModel()) ? "Choose the model that designs the sound."
                                                                                     : current + " is not installed. Pick one of your installed models.",
                                             juce::MessageBoxIconType::NoIcon, this);
            w->addComboBox ("model", models, "Installed models");
            if (auto* c = w->getComboBoxComponent ("model")) c->setSelectedItemIndex (juce::jmax (0, models.indexOf (proc.getOllamaModel())));
            w->addButton ("USE", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<PromptPanel> safe (this);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
            {
                if (safe == nullptr || r != 1) return;
                if (auto* c = w->getComboBoxComponent ("model")) safe->proc.setOllamaModel (c->getText());
                safe->updateEngine();
            }), true);
        }
        void askKey()
        {
            auto* w = new juce::AlertWindow ("Anthropic API key",
                                             "Paste your key from console.anthropic.com. It is saved in your user settings on this computer "
                                             "(not in projects or presets) and only shown as its last 4 characters.",
                                             juce::MessageBoxIconType::NoIcon, this);
            w->addTextEditor ("key", {}, "API key", true);
            w->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
            if (proc.hasAiKey()) w->addButton ("REMOVE KEY", 2);
            w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<PromptPanel> safe (this);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
            {
                if (safe == nullptr) return;
                if (r == 1 && w->getTextEditorContents ("key").trim().isNotEmpty()) safe->proc.setAiKey (w->getTextEditorContents ("key"));
                if (r == 2) safe->proc.setAiKey ({});
                if (! safe->proc.hasAiKey() && safe->proc.getAiEngine() == 2) safe->proc.setAiEngine (0);
                safe->updateEngine();
            }), true);
        }
        void run (int var)
        {
            if (input.getText().trim().isEmpty()) return;
            if (var == 0) variation = 0;
            if (useAI()) proc.generateWithAI (input.getText(), var > 0);
            else proc.generateFromPrompt (input.getText(), variation);
            repaint();
        }

        juce::StringArray summary() const
        {
            auto& s = state;
            auto txt = [&] (const char* id) { auto* q = s.getParameter (id); return q->getCurrentValueAsText(); };
            auto on = [&] (const char* id) { return pv (s, id) > 0.5f; };
            juce::StringArray out;
            auto table = [&] (int o)
            {
                const auto id = o == 0 ? "aTable" : "bTable";
                return (int) pv (s, id) >= wax::numBuiltinTables ? proc.getUserWavetableName (o) : txt (id);
            };
            out.add ("OSC A   " + table (0) + "  pos " + txt ("aPos") + "  unison " + txt ("aUni") + (on ("bOn") ? "   |   OSC B " + table (1) : juce::String()));
            out.add ("FILTER  " + (on ("f1On") ? txt ("f1Type") + "  " + txt ("f1Cut") + "  reso " + txt ("f1Res") : juce::String ("off"))
                     + (on ("noiseOn") ? "   |   NOISE " + txt ("noiseType") : juce::String()) + (on ("subOn") ? "   |   SUB" : ""));
            out.add ("AMP     A " + txt ("e1Att") + "  D " + txt ("e1Dec") + "  S " + txt ("e1Sus") + "  R " + txt ("e1Rel"));
            juce::StringArray fx;
            for (auto [id, n] : { std::pair<const char*, const char*> { "hypOn", "hyper" }, { "dstOn", "dist" }, { "flgOn", "flanger" }, { "phsOn", "phaser" },
                                  { "choOn", "chorus" }, { "dlyOn", "delay" }, { "cmpOn", "squash" }, { "revOn", "reverb" }, { "eqOn", "eq" } })
                if (on (id)) fx.add (n);
            out.add ("FX      " + (fx.isEmpty() ? juce::String ("none") : fx.joinIntoString (" > ")));
            int routes = 0;
            for (int m = 1; m <= wax::numSlots; ++m) if ((int) pv (s, "m" + juce::String (m) + "Src") != wax::SNone) ++routes;
            out.add ("MOD     " + juce::String (routes) + " routes in the matrix" + (on ("mono") ? "   |   mono" : ""));
            return out;
        }

        juce::TextEditor input;
        juce::TextButton go, again, engine, keyBtn;
        int lastAi = -1;
        juce::OwnedArray<juce::TextButton> chips;
        WavetableView view;
        juce::String sound, shownName;
        juce::StringArray tags;
        int variation = 0;
    };

    class PhonemeStrip final : public juce::Component
    {
    public:
        PhonemeStrip() { setOpaque (true); }
        void setPhones (const juce::StringArray& p) { if (p != phones) { phones = p; repaint(); } }
        void setPosition (float pos01) { if (std::abs (pos01 - pos) > 0.002f) { pos = pos01; repaint(); } }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.fillAll (juce::Colour (0xff15181b));
            screen (g, r, false);
            r = r.withTrimmedTop (40.0f).withTrimmedBottom (10.0f).reduced (10.0f, 0.0f);
            g.setFont (font (9.0f, true, 0.2f)); g.setColour (col::muted);
            g.drawText ("PHONEMES ALONG WT POS  0 -> 100 %", getLocalBounds().reduced (12, 6).removeFromTop (12), juce::Justification::centredLeft, false);
            if (phones.isEmpty())
            {
                g.setFont (font (12.0f, false, 0.02f));
                g.drawText ("No voice yet", r.toNearestInt(), juce::Justification::centred, false);
                return;
            }
            float total = 0;
            for (auto& p : phones) total += wax::gen::phone (p).dur;
            float x = r.getX();
            for (auto& p : phones)
            {
                const auto& ph = wax::gen::phone (p);
                const float w = r.getWidth() * ph.dur / total;
                auto box = juce::Rectangle<float> (x + 1.0f, r.getY(), w - 2.0f, r.getHeight());
                const float h = box.getHeight() * juce::jlimit (0.06f, 1.0f, ph.loud);
                auto bar = box.withTrimmedTop (box.getHeight() - h);
                const bool vowel = ph.voiced > 0.9f && ph.noise <= 0.0f && ph.dur > 2.5f;
                g.setColour ((vowel ? col::neon : col::neon.withSaturation (0.3f)).withAlpha (ph.noise > 0 ? 0.25f : 0.35f));
                g.fillRect (bar);
                g.setColour (col::neon.withAlpha (0.8f));
                g.drawHorizontalLine (juce::roundToInt (bar.getY()), bar.getX(), bar.getRight());
                g.setColour (col::text);
                g.setFont (mono (10.0f));
                const auto label = p == " " ? juce::String ("|") : p.startsWith ("_") ? juce::String (".") : p;
                g.drawText (label, box.withHeight (14.0f).translated (0.0f, -14.0f).toNearestInt(), juce::Justification::centred, false);
                x += w;
            }
            const float px = r.getX() + pos * r.getWidth();
            g.setColour (juce::Colours::white.withAlpha (0.8f));
            g.drawVerticalLine (juce::roundToInt (px), r.getY() - 4.0f, r.getBottom() + 4.0f);
        }
    private:
        juce::StringArray phones;
        float pos = 0.0f;
    };

    class VoicePanel final : public Section
    {
    public:
        explicit VoicePanel (WaxXpertAudioProcessor& p) : Section (p, "VOICE ENGINE  -  TEXT TO WAVETABLE"), viewA (p, 0), viewB (p, 1)
        {
            styleEditor (input, "type words to speak, ex: wax expert, ola mundo, yeah...");
            input.onReturnKey = [this] { run(); };
            addAndMakeVisible (input);
            go.setButtonText ("GENERATE VOICE"); primary (go);
            go.onClick = [this] { run(); };
            addAndMakeVisible (go);
            for (int o = 0; o < 2; ++o)
            {
                auto& b = target[(size_t) o];
                b.setButtonText (o == 0 ? "OSC A" : "OSC B");
                b.setRadioGroupId (7781);
                b.setClickingTogglesState (true);
                b.getProperties().set ("small", true);
                b.onClick = [this] { showTarget(); };
                addAndMakeVisible (b);
            }
            target[0].setToggleState (true, juce::dontSendNotification);
            speak.setButtonText ("AUTO-SPEAK");
            speak.setClickingTogglesState (true);
            speak.setToggleState (true, juce::dontSendNotification);
            speak.getProperties().set ("small", true);
            speak.setTooltip ("Route Env 3 to WT Pos so each note speaks the text");
            addAndMakeVisible (speak);
            addAndMakeVisible (strip);
            addChildComponent (viewA); addChildComponent (viewB);
            showTarget();
        }
        void refresh() override
        {
            Section::refresh();
            const int o = osc();
            (o == 0 ? viewA : viewB).refresh();
            strip.setPhones (proc.getVoicePhones (o));
            const auto vt = proc.getVoiceText (o);
            if (vt != shownText) { shownText = vt; if (vt.isNotEmpty() && ! input.hasKeyboardFocus (true)) input.setText (vt, false); repaint(); }
            const auto& live = proc.getLive();
            const int d0 = o == 0 ? wax::DOscA : wax::DOscB;
            const float mod = live.active.load() ? live.mod[(size_t) (d0 + wax::DPos)].load() : 0.0f;
            strip.setPosition (juce::jlimit (0.0f, 1.0f, pv (state, o == 0 ? "aPos" : "bPos") * 0.01f + mod));
        }
        void resized() override
        {
            input.setBounds (20, 70, getWidth() - 40, 46);
            go.setBounds (20, 126, 200, 34);
            target[0].setBounds (238, 130, 80, 26);
            target[1].setBounds (322, 130, 80, 26);
            speak.setBounds (420, 130, 120, 26);
            strip.setBounds (20, 176, getWidth() - 40, 130);
            viewA.setBounds (20, 316, getWidth() - 40, getHeight() - 400);
            viewB.setBounds (viewA.getBounds());
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::muted);
            g.setFont (font (10.0f, false, 0.04f));
            g.drawText ("Each sound of the text becomes wavetable frames (formants). Sweep WT Pos to make the oscillator talk. Runs offline.",
                        20, 44, getWidth() - 40, 18, juce::Justification::centredLeft, true);
            const auto txt = proc.getVoiceText (osc());
            g.setFont (font (10.5f, false, 0.03f));
            g.drawFittedText (txt.isEmpty() ? juce::String ("Play a note after generating: with AUTO-SPEAK on, Env 3 sweeps WT Pos and the oscillator says the text. Raise Env 3 attack to speak slower.")
                                            : "Loaded on " + juce::String (osc() == 0 ? "OSC A" : "OSC B") + ": \"" + txt + "\".  Env 3 sweeps WT Pos; raise its attack to speak slower, or route an LFO to WT Pos to loop it.",
                              20, getHeight() - 76, getWidth() - 40, 60, juce::Justification::topLeft, 3, 1.0f);
        }
    private:
        int osc() const { return target[1].getToggleState() ? 1 : 0; }
        void showTarget()
        {
            viewA.setVisible (osc() == 0); viewB.setVisible (osc() == 1);
            const auto t = proc.getVoiceText (osc());
            if (t.isNotEmpty()) input.setText (t, false);
            refresh(); repaint();
        }
        void run()
        {
            if (proc.loadVoiceWavetable (osc(), input.getText(), speak.getToggleState())) refresh();
            repaint();
        }

        juce::TextEditor input;
        juce::TextButton go, speak;
        std::array<juce::TextButton, 2> target;
        PhonemeStrip strip;
        WavetableView viewA, viewB;
        juce::String shownText;
    };

    class GenPage final : public PageBase
    {
    public:
        explicit GenPage (WaxXpertAudioProcessor& p) : prompt (p), voice (p)
        {
            getProperties().set ("plate", true);
            addAndMakeVisible (prompt); addAndMakeVisible (voice);
        }
        void refresh() override { prompt.refresh(); voice.refresh(); }
        void resized() override
        {
            prompt.setBounds (10, 6, 706, 816);
            voice.setBounds (724, 6, 706, 816);
        }
        void paint (juce::Graphics& g) override { faceplate (g, getLocalBounds().toFloat()); }
        PromptPanel& getPrompt() { return prompt; }
    private:
        PromptPanel prompt;
        VoicePanel voice;
    };

    //==========================================================================
    // KICK LOCK page
    //==========================================================================
    bool isAudioFile (const juce::String& path)
    {
        return juce::File (path).hasFileExtension ("wav;aif;aiff;flac");
    }

    void readout (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, const juce::String& value, juce::Colour c)
    {
        g.setColour (juce::Colour (0xff070809));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (c.withAlpha (0.9f));
        g.fillRect (r.getX(), r.getY() + 6.0f, 2.0f, r.getHeight() - 12.0f);
        g.setFont (font (8.4f, true, 0.2f));
        g.setColour (col::muted);
        g.drawText (label.toUpperCase(), r.reduced (10.0f, 5.0f).withHeight (12.0f).toNearestInt(), juce::Justification::centredLeft, false);
        g.setFont (mono (r.getHeight() > 50.0f ? 20.0f : 15.0f));
        g.setColour (c);
        g.drawText (value, r.reduced (10.0f, 4.0f).withTrimmedTop (14.0f).toNearestInt(), juce::Justification::centredLeft, true);
    }

    class KickLoopPanel final : public Section, public juce::FileDragAndDropTarget
    {
    public:
        explicit KickLoopPanel (WaxXpertAudioProcessor& p) : Section (p, "KICK LOOP  -  8 BEATS")
        {
            load.setButtonText ("LOAD KICK LOOP"); primary (load);
            load.onClick = [this] { choose(); };
            addAndMakeVisible (load);
            clear.setButtonText ("CLEAR");
            clear.getProperties().set ("small", true);
            clear.onClick = [this] { proc.clearKickLoop(); repaint(); };
            addAndMakeVisible (clear);
        }
        void resized() override
        {
            load.setBounds (getWidth() - 340, 6, 190, 24);
            clear.setBounds (getWidth() - 142, 6, 120, 24);
        }
        void refresh() override
        {
            Section::refresh();
            const auto* r = proc.getKickRef();
            const float lp = proc.getKickLive().loopPos.load(), bpm = proc.getKickLive().bpm.load();
            if (r != shown || std::abs (lp - lastPos) > 0.004f || bpm != lastBpm) { shown = r; lastPos = lp; lastBpm = bpm; repaint(); }
        }

        bool isInterestedInFileDrag (const juce::StringArray& files) override
        {
            for (auto& f : files) if (isAudioFile (f)) return true;
            return false;
        }
        void fileDragEnter (const juce::StringArray&, int, int) override { hover = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override              { hover = false; repaint(); }
        void filesDropped (const juce::StringArray& files, int, int) override
        {
            hover = false;
            for (auto& f : files)
                if (isAudioFile (f)) { open (juce::File (f)); break; }
            repaint();
        }

        void paintOverlay (juce::Graphics& g) override
        {
            const auto* ref = proc.getKickRef();
            const auto& live = proc.getKickLive();
            auto view = juce::Rectangle<float> (16.0f, 44.0f, (float) getWidth() - 32.0f, (float) getHeight() - 44.0f - 74.0f);
            screen (g, view, false);
            auto plot = view.reduced (14.0f, 10.0f).withTrimmedTop (18.0f).withTrimmedBottom (14.0f);

            if (ref == nullptr)
            {
                const float dl[] { 6.0f, 5.0f };
                auto box = view.reduced (26.0f, 22.0f);
                g.setColour ((hover ? col::neon : juce::Colours::white).withAlpha (hover ? 0.9f : 0.22f));
                juce::Path rr; rr.addRoundedRectangle (box, 10.0f);
                juce::Path dash; juce::PathStrokeType (1.4f).createDashedStroke (dash, rr, dl, 2);
                g.fillPath (dash);
                // tray + arrow icon
                const float cx = box.getCentreX(), cy = box.getCentreY() - 34.0f;
                juce::Path ic;
                ic.startNewSubPath (cx, cy - 26.0f); ic.lineTo (cx, cy + 8.0f);
                ic.startNewSubPath (cx - 12.0f, cy - 4.0f); ic.lineTo (cx, cy + 8.0f); ic.lineTo (cx + 12.0f, cy - 4.0f);
                ic.startNewSubPath (cx - 30.0f, cy + 4.0f); ic.lineTo (cx - 30.0f, cy + 20.0f); ic.lineTo (cx + 30.0f, cy + 20.0f); ic.lineTo (cx + 30.0f, cy + 4.0f);
                glowPath (g, ic, col::neon, 2.0f);
                g.setColour (col::text);
                g.setFont (font (17.0f, true, 0.16f));
                g.drawText ("DROP A KICK LOOP HERE", box.withTrimmedTop (box.getHeight() * 0.5f + 6.0f).withHeight (24.0f).toNearestInt(), juce::Justification::centred, false);
                g.setColour (col::muted);
                g.setFont (font (11.5f, false, 0.03f));
                g.drawText ("WAV / AIFF / FLAC  -  8 hits, one per beat, trimmed to the 2 bars  -  or click LOAD KICK LOOP",
                            box.withTrimmedTop (box.getHeight() * 0.5f + 34.0f).withHeight (18.0f).toNearestInt(), juce::Justification::centred, false);
                g.drawText ("The 8 hits are averaged into one clean reference kick. Its tail phase drives every bass note.",
                            box.withTrimmedTop (box.getHeight() * 0.5f + 54.0f).withHeight (18.0f).toNearestInt(), juce::Justification::centred, false);
                paintStats (g, nullptr);
                return;
            }

            // header line
            g.setFont (mono (11.0f));
            g.setColour (col::text);
            g.drawText (ref->name.toUpperCase(), (int) view.getX() + 14, (int) view.getY() + 6, 400, 14, juce::Justification::centredLeft, true);
            g.setColour (col::muted);
            g.drawText (juce::String (ref->hits()) + " HITS  |  LOOP " + juce::String (ref->loopBpm, 2) + " BPM  |  PROJECT " + juce::String (live.bpm.load(), 2)
                        + " BPM  |  " + juce::String (ref->loopSeconds, 3) + " s",
                        (int) view.getRight() - 470, (int) view.getY() + 6, 456, 14, juce::Justification::centredRight, false);

            // beat grid
            const int L = ref->loopBeats;
            for (int b = 0; b <= L * 4; ++b)
            {
                const float x = plot.getX() + plot.getWidth() * (float) b / (float) (L * 4);
                const bool beat = b % 4 == 0, bar = b % 16 == 0;
                g.setColour (juce::Colours::white.withAlpha (bar ? 0.2f : (beat ? 0.11f : 0.035f)));
                g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
                if (beat && b < L * 4)
                {
                    g.setFont (mono (9.0f)); g.setColour (col::muted);
                    g.drawText (juce::String (b / 16 + 1) + "." + juce::String ((b / 4) % 4 + 1), (int) x + 3, (int) plot.getBottom() + 1, 40, 12, juce::Justification::left, false);
                }
            }
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawHorizontalLine (juce::roundToInt (plot.getCentreY()), plot.getX(), plot.getRight());

            // waveform (scaled by the loop length vs the grid)
            const float span = (float) (ref->loopSeconds / (ref->beatSeconds * L));
            juce::Path wave;
            const int nb = (int) ref->overMax.size();
            for (int i = 0; i < nb; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * span * (float) i / (float) nb;
                const float y = plot.getCentreY() - ref->overMax[(size_t) i] * plot.getHeight() * 0.46f;
                if (i == 0) wave.startNewSubPath (x, y); else wave.lineTo (x, y);
            }
            for (int i = nb - 1; i >= 0; --i)
                wave.lineTo (plot.getX() + plot.getWidth() * span * (float) i / (float) nb, plot.getCentreY() - ref->overMin[(size_t) i] * plot.getHeight() * 0.46f);
            wave.closeSubPath();
            g.setGradientFill (juce::ColourGradient (col::neon.withAlpha (0.55f), 0, plot.getY(), col::neonDeep.withAlpha (0.35f), 0, plot.getCentreY(), true));
            g.fillPath (wave);
            g.setColour (col::neon.withAlpha (0.9f));
            g.strokePath (wave, juce::PathStrokeType (0.8f));

            // detected hits
            for (int i = 0; i < ref->hits(); ++i)
            {
                const float x = plot.getX() + plot.getWidth() * (float) (ref->onsetBeats[(size_t) i] / L);
                g.setColour (juce::Colours::white.withAlpha (0.55f));
                g.drawVerticalLine (juce::roundToInt (x), plot.getY() + 12.0f, plot.getBottom());
                juce::Path d; d.addTriangle (x - 6.0f, plot.getY() - 1.0f, x + 6.0f, plot.getY() - 1.0f, x, plot.getY() + 8.0f);
                g.setColour (col::neon); g.fillPath (d);
                g.setFont (mono (9.5f)); g.setColour (col::text);
                g.drawText (juce::String (i + 1), (int) x + 6, (int) plot.getY() - 2, 20, 12, juce::Justification::left, false);
            }

            // host playhead
            if (live.loopPos.load() >= 0.0f)
            {
                const float x = plot.getX() + plot.getWidth() * live.loopPos.load() / (float) L;
                g.setColour (juce::Colours::white.withAlpha (0.12f));
                g.fillRect (x - 6.0f, plot.getY(), 6.0f, plot.getHeight());
                g.setColour (juce::Colours::white);
                g.drawVerticalLine (juce::roundToInt (x), plot.getY() - 6.0f, plot.getBottom() + 2.0f);
            }
            hud::brackets (g, view.reduced (4.0f), juce::Colours::white.withAlpha (0.25f), 10.0f);
            if (hover)
            {
                g.setColour (col::neon.withAlpha (0.12f)); g.fillRoundedRectangle (view, 6.0f);
                g.setColour (col::neon); g.drawRoundedRectangle (view, 6.0f, 1.5f);
            }
            paintStats (g, ref);
        }

    private:
        void paintStats (juce::Graphics& g, const wax::kick::Reference* ref)
        {
            const float y = (float) getHeight() - 64.0f, w = ((float) getWidth() - 32.0f - 7.0f * 6.0f) / 8.0f;
            for (int i = 0; i < 8; ++i)
            {
                const auto r = juce::Rectangle<float> (16.0f + (float) i * (w + 6.0f), y, w, 50.0f);
                juce::String v = "--";
                juce::Colour c = col::muted;
                if (ref != nullptr && i < ref->hits())
                {
                    const double b = ref->onsetBeats[(size_t) i];
                    const double ms = (b - std::round (b)) * ref->beatSeconds * 1000.0;
                    v = (ms >= 0 ? "+" : "") + juce::String (ms, 1) + " ms";
                    c = std::abs (ms) < 3.0 ? col::neon : col::lime;
                }
                readout (g, r, "HIT " + juce::String (i + 1) + "  vs grid", v, c);
            }
        }
        void choose()
        {
            chooser = std::make_unique<juce::FileChooser> ("Load a kick loop (8 beats)", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) open (fc.getResult()); });
        }
        void open (const juce::File& f)
        {
            if (! proc.loadKickLoop (f))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "WaxXpert", "No kick hits found in " + f.getFileName());
            repaint();
        }

        juce::TextButton load, clear;
        std::unique_ptr<juce::FileChooser> chooser;
        const wax::kick::Reference* shown = nullptr;
        float lastPos = -2.0f, lastBpm = 0.0f;
        bool hover = false;
    };

    class KickRefPanel final : public Section
    {
    public:
        explicit KickRefPanel (WaxXpertAudioProcessor& p) : Section (p, "REFERENCE KICK  -  DRAG THE WINDOW: THE PIECE THE BASS IS ALIGNED TO")
        {
            setMouseCursor (juce::MouseCursor::NormalCursor);
        }
        void refresh() override
        {
            Section::refresh();
            const auto* r = proc.getKickRef();
            const float tb = proc.getKickLive().sinceHit.load();
            const float key = pv (state, "kickFrom") * 7.0f + pv (state, "kickLen") * 13.0f + proc.getKickLive().noteHz.load();
            if (r != shown || tb != lastTb || key != lastKey) { shown = r; lastTb = tb; lastKey = key; repaint(); }
        }

        // window handles: drag the edges or the middle; Shift = fine (x0.1); double-click = default
        void mouseMove (const juce::MouseEvent& e) override
        {
            const int h = hit (e.position);
            setMouseCursor (h == 0 ? juce::MouseCursor::NormalCursor : h == 3 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            drag = hit (e.position);
            if (drag == 0) return;
            startFrom = pv (state, "kickFrom"); startLen = pv (state, "kickLen");
            lastX = e.position.x; accMs = 0.0f;
            for (auto* id : { "kickFrom", "kickLen" }) if (auto* q = state.getParameter (id)) q->beginChangeGesture();
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (drag == 0 || plotW <= 0.0f) return;
            accMs += (e.position.x - lastX) * maxT * 1000.0f / plotW * (e.mods.isShiftDown() ? 0.1f : 1.0f);
            lastX = e.position.x;
            float from = startFrom, len = startLen;
            if (drag == 1) { from = juce::jlimit (0.0f, startFrom + startLen - 10.0f, startFrom + accMs); len = startLen - (from - startFrom); }
            else if (drag == 2) len = startLen + accMs;
            else from = startFrom + accMs;
            setP ("kickFrom", juce::jlimit (0.0f, 300.0f, from));
            setP ("kickLen", juce::jlimit (10.0f, 500.0f, len));
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (drag != 0) for (auto* id : { "kickFrom", "kickLen" }) if (auto* q = state.getParameter (id)) q->endChangeGesture();
            drag = 0;
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (hit (e.position) == 0) return;
            for (auto* id : { "kickFrom", "kickLen" })
                if (auto* q = state.getParameter (id)) q->setValueNotifyingHost (q->getDefaultValue());
        }
        void paintOverlay (juce::Graphics& g) override
        {
            const auto* ref = proc.getKickRef();
            const float side = 230.0f;
            auto view = juce::Rectangle<float> (16.0f, 44.0f, (float) getWidth() - 32.0f - side - 10.0f, (float) getHeight() - 60.0f);
            screen (g, view, false);
            auto plot = view.reduced (40.0f, 16.0f).withTrimmedBottom (10.0f).withTrimmedTop (10.0f);
            maxT = ref != nullptr ? (float) juce::jmin (0.6, ref->lengthSeconds()) : 0.5f;
            plotX = plot.getX(); plotW = plot.getWidth(); plotY0 = plot.getY(); plotY1 = plot.getBottom();

            // grid: time in ms
            hud::hLines (g, plot, 4);
            for (int ms = 0; ms <= (int) (maxT * 1000.0f); ms += 50)
            {
                const float x = plot.getX() + plot.getWidth() * (float) ms * 0.001f / maxT;
                g.setColour (juce::Colours::white.withAlpha (ms % 100 == 0 ? 0.10f : 0.04f));
                g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
                if (ms % 100 == 0) { g.setFont (mono (8.5f)); g.setColour (col::muted); g.drawText (juce::String (ms) + " ms", (int) x + 3, (int) plot.getBottom() + 2, 50, 10, juce::Justification::left, false); }
            }
            // pitch axis (right, log 30..300 Hz)
            auto hzY = [&] (float hz) { return plot.getBottom() - plot.getHeight() * std::log (juce::jlimit (30.0f, 300.0f, hz) / 30.0f) / std::log (10.0f); };
            g.setFont (mono (8.5f));
            for (int hz : { 40, 60, 100, 200 })
            {
                g.setColour (col::cyan.withAlpha (0.5f));
                g.drawText (juce::String (hz), (int) plot.getRight() + 4, (int) hzY ((float) hz) - 5, 30, 10, juce::Justification::left, false);
            }
            g.setColour (col::muted);
            g.drawText ("AMP", (int) view.getX() + 6, (int) plot.getY() - 4, 30, 10, juce::Justification::left, false);
            g.setColour (col::cyan.withAlpha (0.6f));
            g.drawText ("HZ", (int) plot.getRight() + 4, (int) plot.getY() - 14, 30, 10, juce::Justification::left, false);

            if (ref == nullptr)
            {
                g.setColour (col::muted);
                g.setFont (font (12.0f, false, 0.03f));
                g.drawText ("Load a kick loop: its averaged hit, fundamental, envelope and pitch curve appear here.", plot.toNearestInt(), juce::Justification::centred, false);
                paintSide (g, nullptr, view.getRight() + 10.0f, side);
                return;
            }
            const int n0 = ref->pre, n1 = juce::jmin ((int) ref->kick.size(), ref->pre + (int) (maxT * wax::kick::refRate));
            const float ys = plot.getHeight() * 0.46f / juce::jmax (1.0e-6f, ref->kickPeak);
            auto tx = [&] (int i) { return plot.getX() + plot.getWidth() * (float) (i - n0) / (float) (n1 - n0); };
            juce::Path k, f, envU, envL, pitch;
            bool pitchOn = false;
            for (int i = n0; i < n1; ++i)
            {
                const float x = tx (i);
                const float kv = plot.getCentreY() - ref->kick[(size_t) i] * ys;
                const float fv = plot.getCentreY() - ref->fund[(size_t) i] * ys;
                const float au = plot.getCentreY() - ref->amp[(size_t) i] * ys, al = plot.getCentreY() + ref->amp[(size_t) i] * ys;
                if (i == n0) { k.startNewSubPath (x, kv); f.startNewSubPath (x, fv); envU.startNewSubPath (x, au); envL.startNewSubPath (x, al); }
                else { k.lineTo (x, kv); f.lineTo (x, fv); envU.lineTo (x, au); envL.lineTo (x, al); }
                if (i % 4 != 0) continue;
                if (ref->amp[(size_t) i] > ref->peakAmp * 0.06f && i < (int) ref->kick.size() - 80)   // skip the edge of the segment
                {
                    const float py = hzY (ref->hz[(size_t) i]);
                    if (! pitchOn) { pitch.startNewSubPath (x, py); pitchOn = true; } else pitch.lineTo (x, py);
                }
                else pitchOn = false;
            }
            g.setColour (juce::Colour (0xffaab1b7).withAlpha (0.55f));
            g.strokePath (k, juce::PathStrokeType (1.0f));
            const float dl[] { 4.0f, 3.0f };
            for (auto* e : { &envU, &envL })
            {
                juce::Path d; juce::PathStrokeType (1.0f).createDashedStroke (d, *e, dl, 2);
                g.setColour (col::neon.withAlpha (0.45f)); g.fillPath (d);
            }
            glowPath (g, f, col::neon, 1.8f);
            glowPath (g, pitch, col::cyan, 1.3f);

            // the lock window and the weight each moment really gets (level x pitch match)
            {
                const float from = pv (state, "kickFrom") * 0.001f, len = pv (state, "kickLen") * 0.001f;
                const float x0 = plot.getX() + plot.getWidth() * juce::jmin (1.0f, from / maxT);
                const float x1 = plot.getX() + plot.getWidth() * juce::jmin (1.0f, (from + len) / maxT);
                g.setColour (col::magenta.withAlpha (drag != 0 ? 0.16f : 0.10f));
                g.fillRect (x0, plot.getY(), x1 - x0, plot.getHeight());
                for (float x : { x0, x1 })
                {
                    g.setColour (col::magenta);
                    g.fillRect (x - 1.0f, plot.getY(), 2.0f, plot.getHeight());
                    g.fillRoundedRectangle (x - 4.0f, plot.getCentreY() - 14.0f, 8.0f, 28.0f, 2.0f);
                }
                float bassHz = proc.getKickLive().noteHz.load();
                if (bassHz <= 0.0f) bassHz = juce::jmax (30.0f, ref->tailHz);
                juce::Path wp; bool started = false;
                for (int i = 0; i <= 300; ++i)
                {
                    const double t = maxT * i / 300.0;
                    const float wv = (float) ref->weight (t, bassHz, from, from + len);
                    const float x = plot.getX() + plot.getWidth() * (float) i / 300.0f;
                    const float y = plot.getBottom() - wv * plot.getHeight() * 0.9f;
                    if (! started) { wp.startNewSubPath (x, plot.getBottom()); started = true; }
                    wp.lineTo (x, y);
                }
                wp.lineTo (plot.getRight(), plot.getBottom()); wp.closeSubPath();
                g.setColour (col::magenta.withAlpha (0.22f)); g.fillPath (wp);
                g.setColour (col::magenta.withAlpha (0.8f)); g.strokePath (wp, juce::PathStrokeType (1.0f));
                g.setFont (mono (10.0f)); g.setColour (col::magenta);
                g.drawText ("WINDOW " + juce::String (from * 1000.0f, 1) + " - " + juce::String ((from + len) * 1000.0f, 1) + " ms   (shift = fine)",
                            (int) x0 + 6, (int) plot.getBottom() - 16, 320, 12, juce::Justification::left, false);
            }

            // where the last bass note started on the kick
            const float tb = proc.getKickLive().sinceHit.load();
            if (tb >= 0.0f && tb < maxT)
            {
                const float x = plot.getX() + plot.getWidth() * tb / maxT;
                g.setColour (col::lime);
                g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
                g.setFont (mono (9.0f));
                g.drawText ("LAST NOTE +" + juce::String (tb * 1000.0f, 1) + " ms", (int) x + 4, (int) plot.getY() + 2, 140, 12, juce::Justification::left, false);
            }
            // legend
            g.setFont (font (8.6f, true, 0.16f));
            int lx = (int) plot.getRight() - 380;
            for (auto [c, t] : { std::pair<juce::Colour, const char*> { juce::Colour (0xffaab1b7), "KICK" }, { col::neon, "FUNDAMENTAL" }, { col::cyan, "PITCH" }, { col::magenta, "WEIGHT USED" } })
            {
                g.setColour (c); g.fillRect ((float) lx, view.getY() + 10.0f, 12.0f, 2.0f);
                g.setColour (col::muted); g.drawText (t, lx + 16, (int) view.getY() + 5, 90, 12, juce::Justification::left, false);
                lx += 96;
            }
            hud::brackets (g, view.reduced (4.0f), juce::Colours::white.withAlpha (0.25f), 10.0f);
            paintSide (g, ref, view.getRight() + 10.0f, side);
        }
    private:
        void setP (const char* id, float v)
        {
            if (auto* q = state.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v));
        }
        /** 1 = start edge, 2 = end edge, 3 = inside (move), 0 = nothing */
        int hit (juce::Point<float> p) const
        {
            if (plotW <= 0.0f || p.y < plotY0 || p.y > plotY1) return 0;
            const float x0 = plotX + plotW * pv (state, "kickFrom") * 0.001f / maxT;
            const float x1 = plotX + plotW * (pv (state, "kickFrom") + pv (state, "kickLen")) * 0.001f / maxT;
            if (std::abs (p.x - x0) < 7.0f) return 1;
            if (std::abs (p.x - x1) < 7.0f) return 2;
            if (p.x > x0 && p.x < x1) return 3;
            return 0;
        }
        void paintSide (juce::Graphics& g, const wax::kick::Reference* ref, float x, float w)
        {
            float y = 44.0f;
            const float h = ((float) getHeight() - 60.0f - 4.0f * 8.0f) / 5.0f;
            auto next = [&] { auto r = juce::Rectangle<float> (x, y, w - 16.0f, h); y += h + 8.0f; return r; };
            const bool ok = ref != nullptr;
            readout (g, next(), "tail pitch", ok ? juce::String (ref->tailHz, 1) + " Hz" : "--", col::cyan);
            readout (g, next(), "tail note", ok ? wax::kick::noteName (ref->tailHz) : "--", col::cyan);
            juce::String tune = "--";
            if (ok && ref->tailHz > 0.0f)
            {
                const int nn = juce::roundToInt (69.0 + 12.0 * std::log2 (ref->tailHz / 440.0));
                tune = juce::MidiMessage::getMidiNoteName (nn, true, false, 3) + "  or  " + juce::MidiMessage::getMidiNoteName (nn + 7, true, false, 3);
            }
            readout (g, next(), "bass root that sits best", tune, col::neon);
            readout (g, next(), "kick length", ok ? juce::String (juce::roundToInt (ref->lengthSeconds() * 1000.0)) + " ms" : "--", col::text);
            readout (g, next(), "hits averaged", ok ? juce::String (ref->hits()) : "--", col::text);
        }
        const wax::kick::Reference* shown = nullptr;
        float lastTb = -9.0f, lastKey = -1.0f;
        float plotX = 0, plotW = 0, plotY0 = 0, plotY1 = 0, maxT = 0.5f;
        int drag = 0;
        float startFrom = 0, startLen = 0, lastX = 0, accMs = 0;
    };

    class KickLockPanel final : public Section
    {
    public:
        explicit KickLockPanel (WaxXpertAudioProcessor& p) : Section (p, "PHASE LOCK", "kickOn")
        {
            offset = knob ("kickOffset", "Offset", true);
            trim = knob ("kickTrim", "Phase Trim", true, col::magenta);
            from = knob ("kickFrom", "Win Start", false, col::magenta);
            len = knob ("kickLen", "Win Length", false, col::magenta);
            glide = knob ("kickGlide", "Glide", false);
            follow = knob ("kickFollow", "Follow", false);
            lockBtn = toggle ("kickOn", "KICK LOCK");
            lockBtn->getProperties().remove ("small");
        }
        void resized() override
        {
            placeOn();
            lockBtn->setBounds (20, 50, 150, 40);
            offset->setBounds (186, 44, 96, 108);
            trim->setBounds (288, 44, 96, 108);
            int x = 20;
            for (auto* k : { from, len, glide, follow }) { k->setBounds (x, 160, 104, 108); x += 110; }
        }
        void refresh() override
        {
            Section::refresh();
            const auto& l = proc.getKickLive();
            const auto& tr = proc.getKickTrace();
            const int c = l.locks.load() * 7919 + l.skipped.load() + tr.filled.load() * 31;
            const bool pl = l.playing.load();
            if (c != lastCount || pl != lastPlaying || proc.getKickRef() != shown) { lastCount = c; lastPlaying = pl; shown = proc.getKickRef(); repaint(); }
        }
        void paintOverlay (juce::Graphics& g) override
        {
            const auto* ref = proc.getKickRef();
            const auto& l = proc.getKickLive();
            const bool on = pv (state, "kickOn") > 0.5f;
            const int locks = l.locks.load();

            // status
            juce::String status = "OFF"; juce::Colour sc = col::muted;
            if (on && ref == nullptr) { status = "LOAD A KICK LOOP"; sc = col::lime; }
            else if (on && ! l.playing.load()) { status = "WAITING FOR PLAY"; sc = col::lime; }
            else if (on && l.outside.load()) { status = "NOTE AFTER WINDOW"; sc = col::lime; }
            else if (on)
            {
                status = l.glided.load() ? "LOCKED (GLIDE)" : "LOCKED";
                if (l.measures.load() > 0)   // what the lock measured on the real output (after filters, unison and FX)
                    status << "  " << juce::String ((int) std::round (std::abs (l.measuredDeg.load()))) << juce::String::fromUTF8 ("\xc2\xb0");
                sc = col::neon;
            }
            readout (g, { 20.0f, 100.0f, 150.0f, 50.0f }, "status", status, sc);

            // 1) alignment scope: kick fundamental vs bass at the note start (120 ms)
            auto view = juce::Rectangle<float> (16.0f, 278.0f, (float) getWidth() - 32.0f, 170.0f);
            screen (g, view, false);
            auto plot = view.reduced (14.0f, 22.0f);
            hud::hLines (g, plot, 4); hud::vLines (g, plot, 6);
            g.setFont (font (8.6f, true, 0.18f)); g.setColour (col::muted);
            g.drawText ("ALIGNMENT AT NOTE START  -  120 MS", (int) view.getX() + 12, (int) view.getY() + 6, 300, 12, juce::Justification::left, false);

            float tb = l.sinceHit.load(), hz = l.noteHz.load();
            double psiL = l.lockedPsi.load(), psiD = l.defaultPsi.load();
            const bool have = ref != nullptr && locks > 0 && tb >= 0.0f && hz > 0.0f;
            const double wf = pv (state, "kickFrom") * 0.001, wt = wf + pv (state, "kickLen") * 0.001;
            if (ref != nullptr && ! have)   // preview: a note on the tail pitch 100 ms after the hit
            {
                tb = 0.1f; hz = juce::jmax (30.0f, ref->tailHz);
                double w = 0; const auto S = ref->correlate (tb, hz, wf, wt, &w);
                psiL = std::arg (S); psiD = psiL + 2.3;
            }
            if (ref != nullptr)
            {
                const int n = 240;
                const float A = juce::jmax (1.0e-6f, ref->peakAmp);
                juce::Path kick, bassL, bassD, sum;
                for (int i = 0; i <= n; ++i)
                {
                    const double t = 0.12 * i / n;
                    const int idx = ref->pre + (int) ((tb + t) * wax::kick::refRate);
                    const float kv = idx >= 0 && idx < (int) ref->fund.size() ? ref->fund[(size_t) idx] / A : 0.0f;
                    const float bl = 0.6f * (float) std::cos (psiL + wax::kick::twoPi * hz * t);
                    const float bd = 0.6f * (float) std::cos (psiD + wax::kick::twoPi * hz * t);
                    const float x = plot.getX() + plot.getWidth() * (float) i / (float) n;
                    auto y = [&] (float v) { return plot.getCentreY() - v * plot.getHeight() * 0.42f; };
                    if (i == 0) { kick.startNewSubPath (x, y (kv)); bassL.startNewSubPath (x, y (bl)); bassD.startNewSubPath (x, y (bd)); sum.startNewSubPath (x, y ((kv + bl) * 0.6f)); }
                    else { kick.lineTo (x, y (kv)); bassL.lineTo (x, y (bl)); bassD.lineTo (x, y (bd)); sum.lineTo (x, y ((kv + bl) * 0.6f)); }
                }
                const float dl[] { 4.0f, 3.0f };
                juce::Path d; juce::PathStrokeType (1.2f).createDashedStroke (d, bassD, dl, 2);
                g.setColour (col::magenta.withAlpha (0.7f)); g.fillPath (d);
                g.setColour (juce::Colours::white.withAlpha (0.25f)); g.strokePath (sum, juce::PathStrokeType (3.0f));
                g.setColour (juce::Colour (0xffd4d9dd)); g.strokePath (kick, juce::PathStrokeType (1.6f));
                glowPath (g, bassL, col::neon, 1.8f);
            }
            int lx = (int) view.getX() + 14;
            g.setFont (font (8.6f, true, 0.16f));
            for (auto [c, t] : { std::pair<juce::Colour, const char*> { juce::Colour (0xffd4d9dd), "KICK" }, { col::neon, "BASS LOCKED" }, { col::magenta, "BASS FREE" }, { juce::Colours::white.withAlpha (0.4f), "SUM" } })
            {
                g.setColour (c); g.fillRect ((float) lx, view.getBottom() - 12.0f, 12.0f, 2.0f);
                g.setColour (col::muted); g.drawText (t, lx + 16, (int) view.getBottom() - 17, 90, 12, juce::Justification::left, false);
                lx += 100;
            }
            if (ref != nullptr && ! have)
            {
                g.setColour (col::lime); g.setFont (mono (9.0f));
                g.drawText ("PREVIEW  -  play a note with the transport running", (int) view.getRight() - 320, (int) view.getY() + 6, 306, 12, juce::Justification::right, false);
            }
            hud::brackets (g, view.reduced (4.0f), juce::Colours::white.withAlpha (0.25f), 10.0f);

            // 2) phase error over time: free bass vs locked bass (what FOLLOW and GLIDE do)
            auto ev = juce::Rectangle<float> (16.0f, 456.0f, (float) getWidth() - 32.0f, 150.0f);
            screen (g, ev, false);
            auto ep = ev.reduced (14.0f, 22.0f);
            g.setFont (font (8.6f, true, 0.18f)); g.setColour (col::muted);
            g.drawText ("OUTPUT PHASE ERROR  -  240 MS", (int) ev.getX() + 12, (int) ev.getY() + 6, 260, 12, juce::Justification::left, false);
            for (int dgr : { -180, -90, 0, 90, 180 })
            {
                const float y = ep.getCentreY() - ep.getHeight() * 0.5f * (float) dgr / 180.0f;
                g.setColour (juce::Colours::white.withAlpha (dgr == 0 ? 0.22f : 0.07f));
                g.drawHorizontalLine (juce::roundToInt (y), ep.getX(), ep.getRight());
                g.setFont (mono (8.0f)); g.setColour (col::muted);
                g.drawText (juce::String (dgr), (int) ep.getRight() - 30, (int) y - 10, 30, 10, juce::Justification::right, false);
            }
            const auto& tr = proc.getKickTrace();
            const int filled = tr.filled.load();
            if (filled > 1)
            {
                juce::Path pl, pf, pw;
                for (int i = 0; i < filled; ++i)
                {
                    const float x = ep.getX() + ep.getWidth() * (float) i / (float) (wax::KickTrace::n - 1);
                    auto y = [&] (float dg) { return ep.getCentreY() - ep.getHeight() * 0.5f * juce::jlimit (-180.0f, 180.0f, dg) / 180.0f; };
                    const float yl = y (tr.locked[(size_t) i].load()), yf = y (tr.free[(size_t) i].load());
                    const float yw = ep.getBottom() - ep.getHeight() * 0.35f * tr.weight[(size_t) i].load();
                    if (i == 0) { pl.startNewSubPath (x, yl); pf.startNewSubPath (x, yf); pw.startNewSubPath (x, ep.getBottom()); }
                    else { pl.lineTo (x, yl); pf.lineTo (x, yf); }
                    pw.lineTo (x, yw);
                }
                pw.lineTo (ep.getX() + ep.getWidth() * (float) (filled - 1) / (float) (wax::KickTrace::n - 1), ep.getBottom()); pw.closeSubPath();
                g.setColour (col::magenta.withAlpha (0.14f)); g.fillPath (pw);
                const float dl[] { 4.0f, 3.0f };
                juce::Path d; juce::PathStrokeType (1.2f).createDashedStroke (d, pf, dl, 2);
                g.setColour (col::magenta.withAlpha (0.75f)); g.fillPath (d);
                glowPath (g, pl, col::neon, 1.8f);
                // mean absolute error inside the window, locked vs free
                double el = 0, ef = 0, ws = 0;
                for (int i = 0; i < filled; ++i)
                {
                    const double w = tr.weight[(size_t) i].load();
                    el += w * std::abs (tr.locked[(size_t) i].load()); ef += w * std::abs (tr.free[(size_t) i].load()); ws += w;
                }
                if (ws > 1.0e-6)
                {
                    g.setFont (mono (10.0f));
                    g.setColour (col::neon);
                    g.drawText ("LOCKED " + juce::String (el / ws, 1) + juce::String::fromUTF8 ("\xc2\xb0"), (int) ev.getRight() - 290, (int) ev.getY() + 5, 130, 12, juce::Justification::right, false);
                    g.setColour (col::magenta);
                    g.drawText ("FREE " + juce::String (ef / ws, 1) + juce::String::fromUTF8 ("\xc2\xb0"), (int) ev.getRight() - 160, (int) ev.getY() + 5, 140, 12, juce::Justification::right, false);
                }
            }
            else
            {
                g.setFont (font (11.0f, false, 0.03f)); g.setColour (col::muted);
                g.drawText ("Play a note with the transport running to see the error.", ep.toNearestInt(), juce::Justification::centred, false);
            }
            lx = (int) ev.getX() + 14;
            g.setFont (font (8.6f, true, 0.16f));
            for (auto [c, t] : { std::pair<juce::Colour, const char*> { col::neon, "WITH LOCK" }, { col::magenta, "WITHOUT LOCK" }, { col::magenta.withAlpha (0.5f), "KICK WEIGHT" } })
            {
                g.setColour (c); g.fillRect ((float) lx, ev.getBottom() - 12.0f, 12.0f, 2.0f);
                g.setColour (col::muted); g.drawText (t, lx + 16, (int) ev.getBottom() - 17, 100, 12, juce::Justification::left, false);
                lx += 120;
            }
            hud::brackets (g, ev.reduced (4.0f), juce::Colours::white.withAlpha (0.25f), 10.0f);

            // 3) phase dial + meters
            const float dialY = 616.0f, R = 62.0f;
            const juce::Point<float> c (20.0f + R + 14.0f, dialY + R + 14.0f);
            g.setColour (juce::Colour (0xff070809)); g.fillEllipse (c.x - R - 10.0f, c.y - R - 10.0f, (R + 10.0f) * 2.0f, (R + 10.0f) * 2.0f);
            for (int a = 0; a < 360; a += 15)
            {
                const float an = juce::degreesToRadians ((float) a), r0 = a % 90 == 0 ? R - 10.0f : R - 4.0f;
                g.setColour (juce::Colours::white.withAlpha (a % 90 == 0 ? 0.45f : 0.15f));
                g.drawLine (c.x + std::sin (an) * r0, c.y - std::cos (an) * r0, c.x + std::sin (an) * R, c.y - std::cos (an) * R, 1.0f);
            }
            const float corr = have ? l.corrDeg.load() : (float) juce::radiansToDegrees (std::remainder (psiL - psiD, wax::kick::twoPi));
            juce::Path arc; arc.addCentredArc (c.x, c.y, R * 0.7f, R * 0.7f, 0.0f, 0.0f, juce::degreesToRadians (corr), true);
            glowPath (g, arc, col::neon, 2.2f);
            auto needle = [&] (float deg, juce::Colour cc, float len2)
            {
                const float an = juce::degreesToRadians (deg);
                g.setColour (cc); g.drawLine (c.x, c.y, c.x + std::sin (an) * len2, c.y - std::cos (an) * len2, 2.0f);
            };
            needle (0.0f, col::magenta, R - 14.0f);
            needle (corr, col::neon, R - 4.0f);
            hud::dot (g, c, col::neon, 2.2f);
            g.setFont (mono (15.0f)); g.setColour (col::neon);
            g.drawText ((corr >= 0 ? "+" : "") + juce::String (juce::roundToInt (corr)) + juce::String::fromUTF8 ("\xc2\xb0"), (int) c.x - 50, (int) c.y + 12, 100, 18, juce::Justification::centred, false);
            g.setFont (font (8.0f, true, 0.18f)); g.setColour (col::muted);
            g.drawText ("START CORRECTION", (int) c.x - 60, (int) c.y + R + 12, 120, 12, juce::Justification::centred, false);

            const float mx = c.x + R + 30.0f, mw = (float) getWidth() - mx - 20.0f;
            auto meter = [&] (float y, const juce::String& t, float v, juce::Colour cc)
            {
                g.setFont (font (8.6f, true, 0.18f)); g.setColour (col::muted);
                g.drawText (t, (int) mx, (int) y, (int) mw, 12, juce::Justification::left, false);
                auto bar = juce::Rectangle<float> (mx, y + 15.0f, mw, 12.0f);
                g.setColour (juce::Colour (0xff070809)); g.fillRoundedRectangle (bar, 3.0f);
                const float pct = juce::jlimit (-1.0f, 1.0f, v);
                const float cx = bar.getCentreX();
                g.setColour (cc);
                if (pct >= 0) g.fillRect (cx, bar.getY() + 2.0f, bar.getWidth() * 0.5f * pct, bar.getHeight() - 4.0f);
                else g.fillRect (cx + bar.getWidth() * 0.5f * pct, bar.getY() + 2.0f, -bar.getWidth() * 0.5f * pct, bar.getHeight() - 4.0f);
                g.setColour (juce::Colours::white.withAlpha (0.3f)); g.drawVerticalLine ((int) cx, bar.getY(), bar.getBottom());
                g.setFont (mono (11.0f)); g.setColour (cc);
                g.drawText ((pct >= 0 ? "+" : "") + juce::String (juce::roundToInt (pct * 100.0f)) + " %", (int) mx, (int) y, (int) mw, 12, juce::Justification::right, false);
            };
            double w = 0;
            float before = l.matchBefore.load(), after = l.matchAfter.load();
            if (! have && ref != nullptr)
            {
                const auto S = ref->correlate (tb, hz, wf, wt, &w);
                after = (float) (std::abs (S) / juce::jmax (1.0e-9, w));
                before = (float) (std::real (S * std::polar (1.0, -psiD)) / juce::jmax (1.0e-9, w));
            }
            meter (dialY + 2.0f, "MATCH WITHOUT LOCK", before, col::magenta);
            meter (dialY + 38.0f, "MATCH WITH LOCK", after, col::neon);
            readout (g, { mx, dialY + 76.0f, mw * 0.5f - 4.0f, 42.0f }, "locked", juce::String (locks), col::neon);
            readout (g, { mx + mw * 0.5f + 4.0f, dialY + 76.0f, mw * 0.5f - 4.0f, 42.0f }, "skipped", juce::String (l.skipped.load()), col::text);
            readout (g, { mx, dialY + 124.0f, mw, 42.0f }, "bass fundamental", have ? juce::String (hz, 1) + " Hz  " + wax::kick::noteName (hz) : "--", col::cyan);

            g.setColour (col::inkSoft);
            g.setFont (font (10.0f, false, 0.03f));
            g.drawFittedText ("The lock listens to its own output (after filters, unison, warp and FX) and corrects what it hears; each note learns from the last. "
                              "WIN START/LENGTH pick the piece of the kick. GLIDE slides a retriggered note into phase. FOLLOW keeps the bass on the kick.",
                              juce::Rectangle<int> (20, getHeight() - 30, getWidth() - 40, 28), juce::Justification::topLeft, 2, 0.9f);
        }
    private:
        ModKnob* offset = nullptr;
        ModKnob* trim = nullptr;
        ModKnob* from = nullptr;
        ModKnob* len = nullptr;
        ModKnob* glide = nullptr;
        ModKnob* follow = nullptr;
        juce::TextButton* lockBtn = nullptr;
        int lastCount = -1;
        bool lastPlaying = false;
        const wax::kick::Reference* shown = nullptr;
    };

    class KickPage final : public PageBase
    {
    public:
        explicit KickPage (WaxXpertAudioProcessor& p) : loop (p), ref (p), lock (p)
        {
            getProperties().set ("plate", true);
            addAndMakeVisible (loop); addAndMakeVisible (ref); addAndMakeVisible (lock);
        }
        void refresh() override { loop.refresh(); ref.refresh(); lock.refresh(); }
        void resized() override
        {
            loop.setBounds (10, 6, 940, 420);
            ref.setBounds (10, 432, 940, 390);
            lock.setBounds (958, 6, 472, 816);
        }
        void paint (juce::Graphics& g) override { faceplate (g, getLocalBounds().toFloat()); }
    private:
        KickLoopPanel loop;
        KickRefPanel ref;
        KickLockPanel lock;
    };

    class VoicingSection final : public Section
    {
    public:
        explicit VoicingSection (WaxXpertAudioProcessor& p) : Section (p, "VOICING")
        {
            for (auto [id, l] : { std::pair<const char*, const char*> { "poly", "Voices" }, { "glide", "Glide" }, { "bend", "Bend" }, { "velAmp", "Vel > Amp" }, { "master", "Master" } })
                ks.push_back (knob (id, l));
            ts.push_back (toggle ("mono", "MONO"));
            ts.push_back (toggle ("legato", "LEGATO"));
            ts.push_back (toggle ("glideLegato", "GLIDE ONLY ON LEGATO"));
        }
        void resized() override
        {
            for (size_t i = 0; i < ks.size(); ++i) ks[i]->setBounds (16 + (int) i * 110, 40, 104, 116);
            ts[0]->setBounds (20, 170, 100, 28); ts[1]->setBounds (128, 170, 100, 28); ts[2]->setBounds (236, 170, 200, 28);
        }
    private:
        std::vector<ModKnob*> ks;
        std::vector<juce::TextButton*> ts;
    };

    class PerfSection final : public Section
    {
    public:
        explicit PerfSection (WaxXpertAudioProcessor& p) : Section (p, "PERFORMANCE", {}, col::neon)
        {
            eco = toggle ("eco", "ECO MODE");
        }
        void resized() override { eco->setBounds (20, 44, 130, 30); }
        void refresh() override
        {
            Section::refresh();
            const int k = juce::roundToInt (proc.getCpuLoad() * 1000.0f) * 100 + proc.getActiveVoices();
            if (k != lastKey && ++tick % 8 == 0) { lastKey = k; repaint (0, getHeight() - 56, getWidth(), 40); }
        }
        int lastKey = -1; unsigned tick = 0;
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::ink);
            g.setFont (font (13.0f, false, 0.02f));
            g.drawFittedText ("ECO reads the nearest wavetable frame instead of blending two: cheaper for huge unison pads.\n"
                              "Voices sleep when silent; switched-off oscillators, filters and FX cost nothing.",
                              juce::Rectangle<int> (20, 86, getWidth() - 40, 60), juce::Justification::topLeft, 4, 1.0f);
            g.setFont (mono (22.0f));
            g.setColour (col::neon);
            g.drawText (juce::String (proc.getCpuLoad() * 100.0f, 1) + " % DSP   " + juce::String (proc.getActiveVoices()) + " VOICES",
                        20, getHeight() - 50, getWidth() - 40, 30, juce::Justification::centredLeft, false);
        }
    private:
        juce::TextButton* eco = nullptr;
    };

    class OptionsPage final : public PageBase
    {
    public:
        explicit OptionsPage (WaxXpertAudioProcessor& p) : voicing (p), perf (p)
        {
            addAndMakeVisible (voicing); addAndMakeVisible (perf);
            getProperties().set ("plate", true);
        }
        void refresh() override { voicing.refresh(); perf.refresh(); }
        void resized() override
        {
            voicing.setBounds (12, 8, 700, 220);
            perf.setBounds (724, 8, 704, 220);
        }
        void paint (juce::Graphics& g) override
        {
            faceplate (g, getLocalBounds().toFloat());
            auto box = juce::Rectangle<float> (12.0f, 240.0f, 1416.0f, 250.0f);
            groove (g, box.expanded (4.0f), 9.0f);
            blackWindow (g, box, 6.0f, false);
            g.setColour (col::text);
            g.setFont (font (11.5f, true, 0.22f));
            g.drawText ("QUICK GUIDE", 28, 252, 400, 20, juce::Justification::centredLeft, false);
            g.setColour (col::text.withAlpha (0.82f));
            g.setFont (font (13.5f, false, 0.02f));
            g.drawFittedText (
                "SYNTH - oscillators, sub, noise, filters, macros, envelopes and LFOs on one screen.\n"
                "Modulate: drag the ENV / LFO / MACRO / VEL chips onto any knob. Coloured rings show each route; the white dot shows the live value while a note plays. Right-click a knob to edit routes.\n"
                "KICK - drop your 8-beat kick loop; KICK LOCK starts every bass note in phase with the kick tail (no more cancelling lows).\n"
                "GEN - prompt engine (describe a sound: 'som de lazer', 'corda organica', 'dark evolving pad') and voice engine (type text, it becomes a speaking wavetable).\n"
                "MIX - signal flow: level, pan and filter routing per source, filter routing (parallel / serial), FX chain and output.\n"
                "ARP - arpeggiator with a 16-step pattern (on / transpose / velocity), note input settings and a playable keyboard.\n"
                "MATRIX - all 16 routes with VIA.   FX - nine effects, each with a picture of what it does.   Double-click any control to reset it; Shift-drag for fine moves.",
                box.reduced (18.0f, 40.0f).toNearestInt(), juce::Justification::topLeft, 10, 1.0f);
        }
    private:
        VoicingSection voicing;
        PerfSection perf;
    };
}

//==============================================================================
WaxXpertPanel::WaxXpertPanel (WaxXpertAudioProcessor& p)
    : processor (p), presetBar (p.getPresetManager())
{
    addAndMakeVisible (presetBar);
    const char* names[] { "SYNTH", "GEN", "KICK", "MIX", "ARP", "MATRIX", "FX", "OPTIONS" };
    for (int i = 0; i < numPages; ++i)
    {
        tabs[(size_t) i].setButtonText (names[i]);
        tabs[(size_t) i].getProperties().set ("tab", true);
        tabs[(size_t) i].onClick = [this, i] { showPage (i); };
        addAndMakeVisible (tabs[(size_t) i]);
    }
    pages[Synth]   = std::make_unique<SynthPage> (p, [this] (int o) { chooseWav (o); });
    pages[Gen]     = std::make_unique<GenPage> (p);
    pages[Kick]    = std::make_unique<KickPage> (p);
    pages[Mix]     = std::make_unique<MixPage> (p);
    pages[Arp]     = std::make_unique<ArpPage> (p);
    pages[Matrix]  = std::make_unique<MatrixPage> (p);
    pages[Fx]      = std::make_unique<FxPage> (p);
    pages[Options] = std::make_unique<OptionsPage> (p);
    for (auto& pg : pages) addChildComponent (*pg);
    scope = std::make_unique<ScopeView> (p);
    meter = std::make_unique<OutMeter> (p);
    addAndMakeVisible (*scope);
    addAndMakeVisible (*meter);
    setSize (designWidth, designHeight);
    showPage (Synth);
    startTimerHz (30);
}

WaxXpertPanel::~WaxXpertPanel() { stopTimer(); }

void WaxXpertPanel::showPage (int page)
{
    currentPage = page;
    for (int i = 0; i < numPages; ++i)
    {
        pages[(size_t) i]->setVisible (i == page);
        tabs[(size_t) i].setToggleState (i == page, juce::dontSendNotification);
    }
    static_cast<PageBase*> (pages[(size_t) page].get())->refresh();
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
    for (int i = 0; i < numPages; ++i) tabs[(size_t) i].setBounds (258 + i * 70, 14, 66, 36);
    presetBar.setBounds (826, 16, 300, 32);
    scope->setBounds (1136, 9, 196, 48);
    meter->setBounds (1340, 9, 88, 48);
    for (auto& pg : pages) pg->setBounds (0, 72, designWidth, designHeight - 72);
}

void WaxXpertPanel::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (col::bg1, 0, 0, col::bg0, 0, (float) getHeight(), false));
    g.fillAll();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0b0c0e), 0, 64, col::bg0, 0, (float) getHeight(), false));
    g.fillRect (getLocalBounds().withTrimmedTop (64));

    // header bar: black with a silver lip
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff15171a), 0, 0, juce::Colour (0xff070809), 0, 64, false));
    g.fillRect (0, 0, getWidth(), 64);
    g.setColour (juce::Colour (0xff8d9399));
    g.fillRect (0, 63, getWidth(), 1);

    // logo: a wax drop drawn as a single neon line
    {
        const float cx = 34.0f, top = 13.0f, bottom = 51.0f, w = 13.0f;
        juce::Path drop;
        drop.startNewSubPath (cx, top);
        drop.cubicTo (cx + w * 0.4f, top + w * 0.9f, cx + w, bottom - w * 1.1f, cx + w, bottom - w * 0.75f);
        drop.cubicTo (cx + w, bottom - w * 0.2f, cx + w * 0.5f, bottom, cx, bottom);
        drop.cubicTo (cx - w * 0.5f, bottom, cx - w, bottom - w * 0.2f, cx - w, bottom - w * 0.75f);
        drop.cubicTo (cx - w, bottom - w * 1.1f, cx - w * 0.4f, top + w * 0.9f, cx, top);
        drop.closeSubPath();
        glowPath (g, drop, col::neon, 1.6f);
        juce::Path shine;
        shine.addCentredArc (cx, bottom - w * 0.75f, w * 0.55f, w * 0.55f, 0.0f, -2.4f, -1.3f, true);
        g.setColour (col::neon.withAlpha (0.7f));
        g.strokePath (shine, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2f4f5), 0, 14, juce::Colour (0xff9aa1a7), 0, 38, false));
    g.setFont (font (22.0f, true, 0.20f));
    g.drawText ("WAXXPERT", 60, 12, 190, 28, juce::Justification::centredLeft, false);
    g.setColour (col::muted);
    g.setFont (mono (10.0f));
    g.drawText ("WAVETABLE SYNTH  " + juce::String (JucePlugin_VersionString), 62, 38, 190, 14, juce::Justification::centredLeft, false);
}

void WaxXpertPanel::timerCallback()
{
    static_cast<ScopeView*> (scope.get())->refresh();
    static_cast<OutMeter*> (meter.get())->refresh();
    presetBar.refresh();
    static_cast<PageBase*> (pages[(size_t) currentPage].get())->refresh();
}

//==============================================================================
WaxXpertAudioProcessorEditor::WaxXpertAudioProcessorEditor (WaxXpertAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), processor (p), panel (p)
{
    panel.setLookAndFeel (&look);
    addAndMakeVisible (panel);
    constexpr int w = WaxXpertPanel::designWidth, h = WaxXpertPanel::designHeight;
    const float saved = p.getEditorScale();
    const float scale = juce::jlimit (0.6f, 1.6f, std::abs (saved - 1.0f) < 0.001f ? 0.9f : saved);
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (w * 0.6), juce::roundToInt (h * 0.6), juce::roundToInt (w * 1.6), juce::roundToInt (h * 1.6));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) w / (double) h);
    setSize (juce::roundToInt ((float) w * scale), juce::roundToInt ((float) h * scale));
}

WaxXpertAudioProcessorEditor::~WaxXpertAudioProcessorEditor() { panel.setLookAndFeel (nullptr); }

void WaxXpertAudioProcessorEditor::resized()
{
    const float scale = (float) getWidth() / (float) WaxXpertPanel::designWidth;
    panel.setBounds (0, 0, WaxXpertPanel::designWidth, WaxXpertPanel::designHeight);
    panel.setTransform (juce::AffineTransform::scale (scale));
    processor.setEditorScale (scale);
}
