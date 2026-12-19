#include "PluginEditor.h"
#include <complex>

using namespace wui;

namespace
{
    float pv (juce::AudioProcessorValueTreeState& s, const juce::String& id) { return s.getRawParameterValue (id)->load(); }

    void screen (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff010403), 0, r.getY(), juce::Colour (0xff04100b), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 9.0f);
        g.setGradientFill (juce::ColourGradient (col::neon.withAlpha (0.06f), r.getCentreX(), r.getBottom(), col::neon.withAlpha (0.0f), r.getCentreX(), r.getY(), false));
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (juce::Colours::black.withAlpha (0.18f));   // scanlines
        for (float y = r.getY() + 2.0f; y < r.getBottom() - 2.0f; y += 3.0f) g.fillRect (r.getX() + 2.0f, y, r.getWidth() - 4.0f, 1.0f);
        g.setColour (col::neon.withAlpha (0.03f));
        for (float x = r.getX() + 20.0f; x < r.getRight(); x += 20.0f) g.drawVerticalLine (juce::roundToInt (x), r.getY() + 2.0f, r.getBottom() - 2.0f);
        for (float y = r.getY() + 20.0f; y < r.getBottom(); y += 20.0f) g.drawHorizontalLine (juce::roundToInt (y), r.getX() + 2.0f, r.getRight() - 2.0f);
        g.setColour (col::edge);
        g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.0f);
    }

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
        WavetableView (WaxXpertAudioProcessor& p, int o) : proc (p), osc (o), pre (o == 0 ? "a" : "b") {}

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

            // floor grid
            const float floorV = -1.12f;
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

            for (int j = layers - 1; j >= 0; --j)
            {
                const float t = layers > 1 ? (float) j / (float) (layers - 1) : 0.0f;
                const int frame = juce::roundToInt (t * (float) (F - 1));
                const float near = 1.0f - t;
                const float dist = std::abs (t - tCur);
                g.setColour (col::bg0.withAlpha (0.82f));               // occlude the layers behind
                g.fillPath (wavePath (frame, t, false, true));
                g.setColour (ac.withAlpha ((on ? 0.10f : 0.05f) + 0.22f * near * (dist < 0.12f ? 1.4f : 1.0f)));
                g.strokePath (wavePath (frame, t, false, false), juce::PathStrokeType (0.9f + 0.4f * near));
            }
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

            // HUD corner brackets
            g.setColour (ac.withAlpha (0.5f));
            const float L = 10.0f; auto hb = r.reduced (4.0f);
            g.drawLine (hb.getX(), hb.getY(), hb.getX() + L, hb.getY(), 1.2f);           g.drawLine (hb.getX(), hb.getY(), hb.getX(), hb.getY() + L, 1.2f);
            g.drawLine (hb.getRight(), hb.getY(), hb.getRight() - L, hb.getY(), 1.2f);   g.drawLine (hb.getRight(), hb.getY(), hb.getRight(), hb.getY() + L, 1.2f);
            g.drawLine (hb.getX(), hb.getBottom(), hb.getX() + L, hb.getBottom(), 1.2f); g.drawLine (hb.getX(), hb.getBottom(), hb.getX(), hb.getBottom() - L, 1.2f);
            g.drawLine (hb.getRight(), hb.getBottom(), hb.getRight() - L, hb.getBottom(), 1.2f); g.drawLine (hb.getRight(), hb.getBottom(), hb.getRight(), hb.getBottom() - L, 1.2f);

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
            const float cutN = wax::normFromCutoff (pv (s, pre + "Cut")) + (live.active.load() ? live.mod[(size_t) d0].load() : 0.0f);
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
    class EnvView final : public juce::Component
    {
    public:
        EnvView (WaxXpertAudioProcessor& p, int e) : proc (p), index (e), pre ("e" + juce::String (e + 1)) {}

        void refresh()
        {
            auto& s = proc.getValueTreeState();
            std::array<float, 8> k {};
            const char* ids[] { "Att", "Hold", "Dec", "Sus", "Rel", "ACurve", "DCurve" };
            for (size_t i = 0; i < 7; ++i) k[i] = pv (s, pre + ids[i]);
            k[7] = proc.getLive().active.load() ? proc.getLive().env[(size_t) index].load() : -1.0f;
            if (k != key) { key = k; repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            screen (g, r);
            auto plot = r.reduced (12.0f, 14.0f);
            auto w = [] (float t) { return std::sqrt (juce::jmax (0.0005f, t)); };
            const float wa = w (key[0]), wh = w (key[1]) * 0.6f, wd = w (key[2]), ws = 0.7f, wr = w (key[4]);
            const float sx = plot.getWidth() / (wa + wh + wd + ws + wr);
            const float sus = key[3] * 0.01f, ac = key[5] * 0.01f, dc = key[6] * 0.01f;
            auto yOf = [&] (float lvl) { return plot.getBottom() - lvl * plot.getHeight(); };
            juce::Path p;
            float x = plot.getX();
            p.startNewSubPath (x, yOf (0));
            for (int i = 1; i <= 30; ++i) { const float t = (float) i / 30.0f; p.lineTo (x + t * wa * sx, yOf (wax::Env::curve (t, -ac))); }
            x += wa * sx; p.lineTo (x + wh * sx, yOf (1)); x += wh * sx;
            for (int i = 1; i <= 30; ++i) { const float t = (float) i / 30.0f; p.lineTo (x + t * wd * sx, yOf (1.0f - (1.0f - sus) * wax::Env::curve (t, dc))); }
            x += wd * sx; p.lineTo (x + ws * sx, yOf (sus)); x += ws * sx;
            for (int i = 1; i <= 30; ++i) { const float t = (float) i / 30.0f; p.lineTo (x + t * wr * sx, yOf (sus * (1.0f - wax::Env::curve (t, dc)))); }
            auto fill = p;
            fill.lineTo (plot.getRight(), plot.getBottom()); fill.closeSubPath();
            const auto c = juce::Colour (0xffff8f3a);
            g.setGradientFill (juce::ColourGradient (c.withAlpha (0.28f), 0, plot.getY(), c.withAlpha (0.0f), 0, plot.getBottom(), false));
            g.fillPath (fill);
            glowPath (g, p, c, 1.8f);
            if (key[7] >= 0.0f)   // live level of the newest voice
            {
                const float y = yOf (key[7]);
                g.setColour (juce::Colours::white.withAlpha (0.5f));
                g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
                g.setColour (c.withAlpha (0.35f)); g.fillEllipse (plot.getRight() - 9.0f, y - 7.0f, 14.0f, 14.0f);
                g.setColour (juce::Colours::white); g.fillEllipse (plot.getRight() - 5.0f, y - 3.0f, 6.0f, 6.0f);
            }
        }

    private:
        WaxXpertAudioProcessor& proc;
        int index;
        juce::String pre;
        std::array<float, 8> key {};
    };

    //==========================================================================
    class LfoView final : public juce::Component
    {
    public:
        LfoView (WaxXpertAudioProcessor& p, int l) : proc (p), index (l), pre ("l" + juce::String (l + 1)) {}

        void refresh()
        {
            auto& s = proc.getValueTreeState();
            const auto& live = proc.getLive();
            const std::array<float, 7> k { pv (s, pre + "Shape"), pv (s, pre + "Phase"), pv (s, pre + "Uni"), pv (s, pre + "Sync"), pv (s, pre + "Rate"),
                                           live.lfoPhase[(size_t) index].load(), live.lfo[(size_t) index].load() };
            if (k != key) { key = k; repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            screen (g, r);
            auto plot = r.reduced (12.0f, 16.0f);
            const int shape = (int) key[0];
            const bool uni = key[2] > 0.5f;
            static const float rnd[] { 0.3f, -0.7f, 0.9f, -0.2f, 0.5f, -0.9f, 0.1f, 0.7f, -0.4f };
            auto yOf = [&] (float v) { if (uni) v = 0.5f * (v + 1.0f); return uni ? plot.getBottom() - v * plot.getHeight() : plot.getCentreY() - v * plot.getHeight() * 0.5f; };
            juce::Path p;
            for (int i = 0; i <= 220; ++i)
            {
                const float t = (float) i / 220.0f;
                const int seg = (int) (t * 8.0f);
                const float v = wax::Lfo::shape (shape, t, rnd[seg % 9], rnd[seg % 9], rnd[(seg + 1) % 9]);
                const float x = plot.getX() + t * plot.getWidth();
                if (i == 0) p.startNewSubPath (x, yOf (v)); else p.lineTo (x, yOf (v));
            }
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawHorizontalLine (juce::roundToInt (yOf (0.0f)), plot.getX(), plot.getRight());
            auto fill = p; fill.lineTo (plot.getRight(), yOf (0.0f)); fill.lineTo (plot.getX(), yOf (0.0f)); fill.closeSubPath();
            g.setColour (col::cyan.withAlpha (0.08f)); g.fillPath (fill);
            glowPath (g, p, col::cyan, 1.8f);
            // playhead
            const float ph = key[5] - std::floor (key[5]);
            const float px = plot.getX() + ph * plot.getWidth();
            g.setGradientFill (juce::ColourGradient (col::cyan.withAlpha (0.0f), px - 40.0f, 0, col::cyan.withAlpha (0.25f), px, 0, false));
            g.fillRect (juce::Rectangle<float> (px - 40.0f, plot.getY(), 40.0f, plot.getHeight()).getIntersection (plot));
            g.setColour (col::cyan.withAlpha (0.8f));
            g.drawVerticalLine (juce::roundToInt (px), plot.getY(), plot.getBottom());
            const float py = uni ? plot.getBottom() - key[6] * plot.getHeight() : plot.getCentreY() - key[6] * plot.getHeight() * 0.5f;
            g.setColour (col::cyan.withAlpha (0.35f)); g.fillEllipse (px - 7.0f, py - 7.0f, 14.0f, 14.0f);
            g.setColour (juce::Colours::white); g.fillEllipse (px - 3.0f, py - 3.0f, 6.0f, 6.0f);
            const int sync = (int) key[3];
            g.setFont (mono (11.0f));
            g.setColour (col::muted);
            g.drawText (sync == 0 ? juce::String (key[4], 2) + " Hz" : wax::syncNames()[sync], r.reduced (10.0f, 5.0f), juce::Justification::topRight, false);
        }

    private:
        WaxXpertAudioProcessor& proc;
        int index;
        juce::String pre;
        std::array<float, 7> key {};
    };

    //==========================================================================
    class ScopeView final : public juce::Component
    {
    public:
        explicit ScopeView (WaxXpertAudioProcessor& p) : proc (p) { ring.assign (4096, 0.0f); }

        void refresh()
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
        int writePos = 0;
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
            repaint();
        }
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
            pos = knob (q + "Pos", "WT Pos"); warp = knob (q + "Warp", "Warp"); level = knob (q + "Level", "Level"); pan = knob (q + "Pan", "Pan", true);
            for (auto [id, l, b] : { std::tuple<const char*, const char*, bool> { "Oct", "Oct", true }, { "Semi", "Semi", true }, { "Fine", "Fine", true },
                                     { "Uni", "Unison", false }, { "Detune", "Detune", false }, { "Blend", "Blend", false }, { "Width", "Width", false },
                                     { "Phase", "Phase", false }, { "Rand", "Rand", false } })
                small.push_back (knob (q + id, l, b));
            f1 = toggle (q + "F1", "TO F1");
            f2 = toggle (q + "F2", "TO F2");
        }
        void refresh() override { Section::refresh(); view.refresh(); }
        void resized() override
        {
            placeOn();
            const int w = getWidth();
            warpMode->setBounds (w - 136, 8, 124, 24);
            load.setBounds (w - 186, 8, 46, 24);
            table->setBounds (w - 344, 8, 154, 24);
            view.setBounds (12, 42, w - 166, 200);
            const int gx = w - 148;
            pos->setBounds (gx, 38, 70, 82);  warp->setBounds (gx + 72, 38, 70, 82);
            level->setBounds (gx, 122, 70, 82); pan->setBounds (gx + 72, 122, 70, 82);
            f1->setBounds (gx + 2, 216, 66, 24);
            f2->setBounds (gx + 74, 216, 66, 24);
            const int kw = (w - 24) / (int) small.size();
            for (size_t i = 0; i < small.size(); ++i) small[i]->setBounds (12 + (int) i * kw, 248, kw, 76);
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));

        }

    private:
        WavetableView view;
        juce::TextButton load;
        juce::ComboBox* table = nullptr, *warpMode = nullptr;
        ModKnob* pos = nullptr, *warp = nullptr, *level = nullptr, *pan = nullptr;
        std::vector<ModKnob*> small;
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
            wave->setBounds (16, 58, 236, 28);
            row ({ oct, level, pan }, getWidth() - 222, 34, 70, 84, 2);
            f1->setBounds (16, getHeight() - 34, 52, 24); f2->setBounds (72, getHeight() - 34, 52, 24);
        }
        void paintOverlay (juce::Graphics& g) override { label (g, wave, "Wave"); label (g, f1, "Route"); }
    private:
        xui::ChoiceButtons* wave = nullptr;
        ModKnob* oct = nullptr, *level = nullptr, *pan = nullptr;
        juce::TextButton* f1 = nullptr, *f2 = nullptr;
    };

    class NoiseSection final : public Section
    {
    public:
        explicit NoiseSection (WaxXpertAudioProcessor& p) : Section (p, "NOISE", "noiseOn")
        {
            type = combo ("noiseType");
            color = knob ("noiseColor", "Color"); level = knob ("noiseLevel", "Level"); pan = knob ("noisePan", "Pan", true);
            f1 = toggle ("noiseF1", "F1"); f2 = toggle ("noiseF2", "F2");
        }
        void resized() override
        {
            placeOn();
            type->setBounds (16, 58, 170, 26);
            row ({ color, level, pan }, getWidth() - 222, 34, 70, 84, 2);
            f1->setBounds (16, getHeight() - 34, 52, 24); f2->setBounds (72, getHeight() - 34, 52, 24);
        }
        void paintOverlay (juce::Graphics& g) override { label (g, type, "Type"); label (g, f1, "Route"); }
    private:
        juce::ComboBox* type = nullptr;
        ModKnob* color = nullptr, *level = nullptr, *pan = nullptr;
        juce::TextButton* f1 = nullptr, *f2 = nullptr;
    };

    class FilterSection final : public Section
    {
    public:
        FilterSection (WaxXpertAudioProcessor& p, int f) : Section (p, "FILTER " + juce::String (f + 1), "f" + juce::String (f + 1) + "On"), view (p, f)
        {
            const juce::String q = "f" + juce::String (f + 1);
            type = combo (q + "Type");
            if (f == 1) { serial = toggle ("fRoute", "F1 > F2"); serial->setTooltip ("Serial routing: filter 1 feeds filter 2 (off = parallel)"); }
            addAndMakeVisible (view);
            for (auto [id, l] : { std::pair<const char*, const char*> { "Cut", "Cutoff" }, { "Res", "Reso" }, { "Drive", "Drive" }, { "Key", "Key" }, { "Mix", "Mix" } })
                ks.push_back (knob (q + id, l));
        }
        void refresh() override { Section::refresh(); view.refresh(); }
        void resized() override
        {
            placeOn();
            type->setBounds (getWidth() - 132, 8, 120, 24);
            if (serial) serial->setBounds (getWidth() - 214, 8, 76, 24);
            view.setBounds (12, 40, getWidth() - 24, 70);
            const int kw = (getWidth() - 24) / 5;
            for (size_t i = 0; i < ks.size(); ++i) ks[i]->setBounds (12 + (int) i * kw, 116, kw, 90);
        }
    private:
        FilterView view;
        juce::ComboBox* type = nullptr;
        juce::TextButton* serial = nullptr;
        std::vector<ModKnob*> ks;
    };

    class MacroSection final : public Section
    {
    public:
        explicit MacroSection (WaxXpertAudioProcessor& p) : Section (p, "MACROS", {}, col::magenta)
        {
            for (int m = 0; m < 4; ++m)
            {
                macros.push_back (knob ("macro" + juce::String (m + 1), "Macro " + juce::String (m + 1), false, col::magenta));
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
            const int kw = (getWidth() - 24) / 4;
            for (int m = 0; m < 4; ++m)
            {
                macros[(size_t) m]->setBounds (12 + m * kw, 30, kw, 104);
                chips[m]->setBounds (12 + m * kw + kw / 2 - 42, 136, 84, 20);
            }
            const int cw = (getWidth() - 24) / 5;
            for (int i = 0; i < 5; ++i) chips[4 + i]->setBounds (12 + i * cw + 4, getHeight() - 30, cw - 8, 20);
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));
            g.drawText ("MORE SOURCES  -  DRAG ANY CHIP ONTO A KNOB", 16, getHeight() - 48, getWidth() - 32, 12, juce::Justification::centredLeft, false);
        }
    private:
        std::vector<ModKnob*> macros;
        juce::OwnedArray<SourceChip> chips;
    };

    /** Grouped window: tab keys pick which envelope / LFO is shown. */
    class TabbedModSection : public Section
    {
    public:
        TabbedModSection (WaxXpertAudioProcessor& p, juce::String title, juce::StringArray tabNames, juce::Colour accent)
            : Section (p, std::move (title), {}, accent), chip (0)
        {
            for (int i = 0; i < tabNames.size(); ++i)
            {
                auto* b = tabs.add (new juce::TextButton (tabNames[i]));
                b->getProperties().set ("small", true);
                b->getProperties().set ("accent", accent.toString());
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
            repaint();
        }
        void layoutTabs (int x)
        {
            for (int i = 0; i < tabs.size(); ++i) tabs[i]->setBounds (x + i * 72, 8, 68, 24);
            chip.setBounds (getWidth() - 104, 9, 92, 22);
        }
        virtual int sourceFor (int i) const = 0;

    protected:
        juce::OwnedArray<juce::TextButton> tabs;
        std::vector<std::vector<juce::Component*>> sets;
        SourceChip chip;
        int current = 0;
    };

    class EnvSection final : public TabbedModSection
    {
    public:
        explicit EnvSection (WaxXpertAudioProcessor& p)
            : TabbedModSection (p, "ENVELOPES", { "ENV 1", "ENV 2", "ENV 3", "ENV 4" }, juce::Colour (0xffff8f3a))
        {
            for (int e = 0; e < 4; ++e)
            {
                const juce::String q = "e" + juce::String (e + 1);
                std::vector<juce::Component*> set;
                auto* v = views.add (new EnvView (p, e));
                addAndMakeVisible (v);
                set.push_back (v);
                for (auto [id, l, b] : { std::tuple<const char*, const char*, bool> { "Att", "Attack", false }, { "Hold", "Hold", false }, { "Dec", "Decay", false },
                                         { "Sus", "Sustain", false }, { "Rel", "Release", false }, { "ACurve", "A Curve", true }, { "DCurve", "D/R Curve", true } })
                    set.push_back (knob (q + id, l, b, colour));
                sets.push_back (set);
            }
            select (0);
        }
        int sourceFor (int i) const override { return wax::SEnv1 + i; }
        void refresh() override { Section::refresh(); views[current]->refresh(); }
        void resized() override
        {
            layoutTabs (140);
            for (auto& set : sets)
            {
                set[0]->setBounds (12, 42, 300, getHeight() - 54);
                const int kx = 322, kw = (getWidth() - kx - 12) / 4;
                for (int i = 0; i < 7; ++i)
                    set[(size_t) i + 1]->setBounds (kx + (i % 4) * kw, i < 4 ? 38 : 138, kw, 96);
            }
        }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));
            g.drawText (current == 0 ? "= AMP" : "", 440, 14, 120, 12, juce::Justification::centredLeft, false);
        }
    private:
        juce::OwnedArray<EnvView> views;
    };

    class LfoSection final : public TabbedModSection
    {
    public:
        explicit LfoSection (WaxXpertAudioProcessor& p)
            : TabbedModSection (p, "LFO", { "LFO 1", "LFO 2", "LFO 3", "LFO 4" }, col::cyan)
        {
            for (int l = 0; l < 4; ++l)
            {
                const juce::String q = "l" + juce::String (l + 1);
                std::vector<juce::Component*> set;
                auto* v = views.add (new LfoView (p, l));
                addAndMakeVisible (v);
                set.push_back (v);
                for (auto [id, lb] : { std::pair<const char*, const char*> { "Rate", "Rate" }, { "Rise", "Rise" }, { "Phase", "Phase" }, { "Smooth", "Smooth" } })
                    set.push_back (knob (q + id, lb, false, colour));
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
            layoutTabs (80);
            for (auto& set : sets)
            {
                set[0]->setBounds (12, 42, 300, getHeight() - 54);
                const int kx = 322, kw = (getWidth() - kx - 12) / 4;
                for (int i = 0; i < 4; ++i) set[(size_t) i + 1]->setBounds (kx + i * kw, 38, kw, 96);
                set[5]->setBounds (kx + 4, 166, 124, 26);
                set[6]->setBounds (kx + 134, 166, 86, 26);
                set[7]->setBounds (kx + 226, 166, 100, 26);
                set[8]->setBounds (kx + 4, 204, 100, 24);
            }
        }
        void paintOverlay (juce::Graphics& g) override
        {
            auto& set = sets[(size_t) current];
            label (g, set[5], "Shape"); label (g, set[6], "Sync"); label (g, set[7], "Mode");
        }
    private:
        juce::OwnedArray<LfoView> views;
    };

    //==========================================================================
    class SynthPage final : public PageBase
    {
    public:
        SynthPage (WaxXpertAudioProcessor& p, std::function<void (int)> onLoad)
        {
            for (int o = 0; o < 2; ++o) add (new OscSection (p, o, [onLoad, o] { onLoad (o); }));
            add (new SubSection (p));
            add (new NoiseSection (p));
            add (new FilterSection (p, 0));
            add (new FilterSection (p, 1));
            add (new MacroSection (p));
            add (new EnvSection (p));
            add (new LfoSection (p));
        }
        void refresh() override { for (auto* s : sections) s->refresh(); }
        void resized() override
        {
            sections[0]->setBounds (12, 8, 462, 330);
            sections[1]->setBounds (482, 8, 462, 330);
            sections[2]->setBounds (952, 8, 476, 158);
            sections[3]->setBounds (952, 176, 476, 162);
            sections[4]->setBounds (12, 346, 462, 214);
            sections[5]->setBounds (482, 346, 462, 214);
            sections[6]->setBounds (952, 346, 476, 214);
            sections[7]->setBounds (12, 568, 704, 244);
            sections[8]->setBounds (724, 568, 704, 244);
        }
    private:
        void add (Section* s) { sections.add (s); addAndMakeVisible (s); }
        juce::OwnedArray<Section> sections;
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
        explicit MixPage (WaxXpertAudioProcessor& p) : state (p.getValueTreeState()), meterView (p, true)
        {
            const juce::Colour cs[] { col::neon, col::cyan, juce::Colour (0xffff8f3a), col::lime };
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
            addAndMakeVisible (*master);
            addAndMakeVisible (meterView);
        }

        void refresh() override
        {
            for (auto* s : strips) s->refresh();
            for (auto* f : filters) f->refresh();
            master->refresh();
            meterView.refresh();
            phase += 0.012f;
            if (phase > 1.0f) phase -= 1.0f;
            repaint();
        }

        void resized() override
        {
            for (int i = 0; i < 4; ++i) strips[i]->setBounds (24, 40 + i * 182, 420, 150);
            filters[0]->setBounds (560, 120, 380, 144);
            filters[1]->setBounds (560, 440, 380, 144);
            route->setBounds (600, 334, 300, 28);
            for (int i = 0; i < 9; ++i) fxButtons[i]->setBounds (1042, 84 + i * 64, 150, 38);
            master->setBounds (1262, 250, 120, 130);
            meterView.setBounds (1290, 400, 64, 270);
        }

        void paint (juce::Graphics& g) override
        {
            auto card = [&] (juce::Rectangle<float> r, const juce::String& t, juce::Colour c)
            {
                g.setGradientFill (juce::ColourGradient (col::glass.brighter (0.05f), 0, r.getY(), col::glass.darker (0.25f), 0, r.getBottom(), false));
                g.fillRoundedRectangle (r, 12.0f);
                g.setColour (col::edge);
                g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
                g.setGradientFill (juce::ColourGradient (c.withAlpha (0.9f), r.getX() + 14.0f, 0, c.withAlpha (0.0f), r.getX() + 200.0f, 0, false));
                g.fillRect (r.getX() + 14.0f, r.getY(), juce::jmin (r.getWidth() - 28.0f, 186.0f), 1.6f);
                g.setColour (col::text);
                g.setFont (font (11.5f, true, 0.22f));
                g.drawText (t, (int) r.getX() + 16, (int) r.getY() + 10, 200, 20, juce::Justification::centredLeft, false);
            };
            card ({ 1020.0f, 40.0f, 194.0f, 660.0f }, "FX CHAIN", col::neon);
            card ({ 1240.0f, 200.0f, 164.0f, 500.0f }, "OUTPUT", col::neon);
            g.setColour (col::muted);
            g.setFont (font (8.8f, true, 0.18f));
            g.drawText ("FILTER ROUTING", 600, 318, 300, 12, juce::Justification::centred, false);
            g.drawText ("SIGNAL FLOW  -  SOURCES > FILTERS > FX > OUT", 24, 14, 600, 14, juce::Justification::centredLeft, false);
            g.drawText ("CLICK TO BYPASS", 1036, 66, 160, 12, juce::Justification::centredLeft, false);
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            const juce::Colour cs[] { col::neon, col::cyan, juce::Colour (0xffff8f3a), col::lime };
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
                if (! active) { g.setColour (c.withAlpha (0.14f)); g.strokePath (p, juce::PathStrokeType (1.2f)); return; }
                glowPath (g, p, c.withAlpha (0.85f), 1.6f);
                const float len = p.getLength();
                for (int k = 0; k < 4; ++k)   // flowing particles
                {
                    float t = phase + offset + (float) k * 0.25f;
                    t -= std::floor (t);
                    const auto pt = p.getPointAlongPath (t * len);
                    g.setColour (c.withAlpha (0.35f)); g.fillEllipse (pt.x - 5.0f, pt.y - 5.0f, 10.0f, 10.0f);
                    g.setColour (juce::Colours::white); g.fillEllipse (pt.x - 2.0f, pt.y - 2.0f, 4.0f, 4.0f);
                }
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
        OutMeter meterView;
        float phase = 0.0f;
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
            g.setColour (c.withAlpha (current ? 0.9f : 0.55f));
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
        explicit StepSection (WaxXpertAudioProcessor& p) : Section (p, "STEP PATTERN", {}, col::neon)
        {
            for (int i = 0; i < wax::P::numSteps; ++i)
            {
                const juce::String q = "st" + juce::String (i + 1);
                auto* b = toggle (q + "On", juce::String (i + 1));
                ons.push_back (b);
                notes.add (new StepBar (state, q + "Note", true, col::neon));
                vels.add (new StepBar (state, q + "Vel", false, col::cyan));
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
            keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffd8dde6));
            keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff10131b));
            keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff2a3040));
            keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, col::neon.withAlpha (0.85f));
            keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, col::neon.withAlpha (0.3f));
            keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::black.withAlpha (0.5f));
            keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, col::bg1);
            keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, col::neon);
            keyboard.setAvailableRange (24, 108);
            keyboard.setLowestVisibleKey (24);
            keyboard.setKeyWidth (1416.0f / 50.0f);
            keyboard.setScrollButtonsVisible (false);
            addAndMakeVisible (keyboard);
        }
        void refresh() override { arp.refresh(); note.refresh(); steps.refresh(); }
        void resized() override
        {
            arp.setBounds (12, 8, 404, 236);
            note.setBounds (424, 8, 1004, 236);
            steps.setBounds (12, 252, 1416, 246);
            keyboard.setBounds (12, 530, 1416, 150);
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (col::muted);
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
    class FxSection final : public Section
    {
    public:
        FxSection (WaxXpertAudioProcessor& p, juce::String title, juce::String onId, std::vector<std::tuple<juce::String, juce::String, bool>> ks,
                   std::vector<juce::String> combos_ = {}, std::vector<std::pair<juce::String, juce::String>> toggles = {})
            : Section (p, std::move (title), std::move (onId))
        {
            for (auto& [id, l, b] : ks) knobsList.push_back (knob (id, l, b));
            for (auto& id : combos_) extras.push_back (combo (id));
            for (auto& [id, t] : toggles) extras.push_back (toggle (id, t));
        }
        void resized() override
        {
            placeOn();
            int x = getWidth() - 12;
            for (auto it = extras.rbegin(); it != extras.rend(); ++it)
            {
                const int w = dynamic_cast<juce::ComboBox*> (*it) != nullptr ? 110 : 64;
                x -= w;
                (*it)->setBounds (x, 8, w, 24);
                x -= 6;
            }
            const int n = (int) knobsList.size();
            const int kw = juce::jmin (100, (getWidth() - 24) / juce::jmax (1, n));
            const int x0 = (getWidth() - kw * n) / 2;
            const int kh = juce::jmin (124, getHeight() - 80);
            for (int i = 0; i < n; ++i) knobsList[(size_t) i]->setBounds (x0 + i * kw, 40 + (getHeight() - 40 - kh) / 2, kw, kh);
        }
    private:
        std::vector<ModKnob*> knobsList;
        std::vector<juce::Component*> extras;
    };

    class FxPage final : public PageBase
    {
    public:
        explicit FxPage (WaxXpertAudioProcessor& p)
        {
            using K = std::tuple<juce::String, juce::String, bool>;
            add (new FxSection (p, "HYPER", "hypOn", { K { "hypRate", "Rate", false }, K { "hypDepth", "Depth", false }, K { "hypMix", "Mix", false } }));
            add (new FxSection (p, "DISTORTION", "dstOn", { K { "dstDrive", "Drive", false }, K { "dstMix", "Mix", false } }, { "dstType" }));
            add (new FxSection (p, "FLANGER", "flgOn", { K { "flgRate", "Rate", false }, K { "flgDepth", "Depth", false }, K { "flgFb", "Feedback", true }, K { "flgMix", "Mix", false } }));
            add (new FxSection (p, "PHASER", "phsOn", { K { "phsRate", "Rate", false }, K { "phsDepth", "Depth", false }, K { "phsFreq", "Freq", false }, K { "phsFb", "Feedback", true }, K { "phsMix", "Mix", false } }));
            add (new FxSection (p, "CHORUS", "choOn", { K { "choRate", "Rate", false }, K { "choDepth", "Depth", false }, K { "choFb", "Feedback", false }, K { "choMix", "Mix", false } }));
            add (new FxSection (p, "DELAY", "dlyOn", { K { "dlyMs", "Time", false }, K { "dlyFb", "Feedback", false }, K { "dlyLo", "Low cut", false }, K { "dlyHi", "High cut", false }, K { "dlyMix", "Mix", false } },
                                { "dlyDiv" }, { { "dlySync", "SYNC" }, { "dlyPing", "PING" } }));
            add (new FxSection (p, "SQUASH", "cmpOn", { K { "cmpDepth", "Depth", false }, K { "cmpSpeed", "Speed", false }, K { "cmpGain", "Output", true } }, {}, { { "cmpMulti", "MULTI" } }));
            add (new FxSection (p, "REVERB", "revOn", { K { "revSize", "Size", false }, K { "revDamp", "Damping", false }, K { "revWidth", "Width", false }, K { "revMix", "Mix", false } }));
            add (new FxSection (p, "EQ", "eqOn", { K { "eqLoF", "Low", false }, K { "eqLoG", "Gain", true }, K { "eqMidF", "Mid", false }, K { "eqMidG", "Gain", true },
                                                   K { "eqMidQ", "Q", false }, K { "eqHiF", "High", false }, K { "eqHiG", "Gain", true } }));
        }
        void refresh() override { for (auto* s : sections) s->refresh(); }
        void resized() override
        {
            for (int i = 0; i < sections.size(); ++i) sections[i]->setBounds (12 + (i % 3) * 474, 8 + (i / 3) * 268, 466, 260);
        }
    private:
        void add (Section* s) { sections.add (s); addAndMakeVisible (s); }
        juce::OwnedArray<Section> sections;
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
        void refresh() override { Section::refresh(); repaint(); }
        void paintOverlay (juce::Graphics& g) override
        {
            g.setColour (col::text.withAlpha (0.85f));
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
        }
        void refresh() override { voicing.refresh(); perf.refresh(); }
        void resized() override
        {
            voicing.setBounds (12, 8, 700, 220);
            perf.setBounds (724, 8, 704, 220);
        }
        void paint (juce::Graphics& g) override
        {
            auto box = juce::Rectangle<float> (12.0f, 240.0f, 1416.0f, 250.0f);
            g.setColour (col::glass); g.fillRoundedRectangle (box, 12.0f);
            g.setColour (col::edge); g.drawRoundedRectangle (box.reduced (0.5f), 12.0f, 1.0f);
            g.setColour (col::text);
            g.setFont (font (11.5f, true, 0.22f));
            g.drawText ("QUICK GUIDE", 28, 252, 400, 20, juce::Justification::centredLeft, false);
            g.setColour (col::text.withAlpha (0.82f));
            g.setFont (font (13.5f, false, 0.02f));
            g.drawFittedText (
                "SYNTH - oscillators, sub, noise, filters, macros, envelopes and LFOs on one screen.\n"
                "Modulate: drag the ENV / LFO / MACRO / VEL chips onto any knob. Coloured rings show each route; the white dot shows the live value while a note plays. Right-click a knob to edit routes.\n"
                "MIX - signal flow: level, pan and filter routing per source, filter routing (parallel / serial), FX chain and output.\n"
                "ARP - arpeggiator with a 16-step pattern (on / transpose / velocity), note input settings and a playable keyboard.\n"
                "MATRIX - all 16 routes with VIA.   FX - nine effects.   Double-click any control to reset it; Shift-drag for fine moves.",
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
    const char* names[] { "SYNTH", "MIX", "ARP", "MATRIX", "FX", "OPTIONS" };
    for (int i = 0; i < numPages; ++i)
    {
        tabs[(size_t) i].setButtonText (names[i]);
        tabs[(size_t) i].getProperties().set ("tab", true);
        tabs[(size_t) i].onClick = [this, i] { showPage (i); };
        addAndMakeVisible (tabs[(size_t) i]);
    }
    pages[Synth]   = std::make_unique<SynthPage> (p, [this] (int o) { chooseWav (o); });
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
    for (int i = 0; i < numPages; ++i) tabs[(size_t) i].setBounds (262 + i * 92, 14, 88, 36);
    presetBar.setBounds (826, 16, 300, 32);
    scope->setBounds (1136, 9, 196, 48);
    meter->setBounds (1340, 9, 88, 48);
    for (auto& pg : pages) pg->setBounds (0, 72, designWidth, designHeight - 72);
}

void WaxXpertPanel::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (col::bg1, 0, 0, col::bg0, 0, (float) getHeight(), false));
    g.fillAll();
    // hex grid with a breathing neon glow behind the panels
    {
        const float hr = 14.0f, hw = hr * std::sqrt (3.0f);
        juce::Path hex;
        for (int row = 0; row * hr * 1.5f < (float) getHeight() + hr; ++row)
            for (int c = -1; c * hw < (float) getWidth() + hw; ++c)
            {
                const float cx = (float) c * hw + (row % 2 ? hw * 0.5f : 0.0f), cy = 72.0f + (float) row * hr * 1.5f;
                for (int k = 0; k < 6; ++k)
                {
                    const float a0 = juce::MathConstants<float>::pi / 3.0f * (float) k + juce::MathConstants<float>::pi / 6.0f;
                    const juce::Point<float> p0 (cx + hr * std::cos (a0), cy + hr * std::sin (a0));
                    if (k == 0) hex.startNewSubPath (p0); else hex.lineTo (p0);
                }
                hex.closeSubPath();
            }
        g.setColour (col::neon.withAlpha (0.025f));
        g.strokePath (hex, juce::PathStrokeType (0.7f));
    }
    g.setGradientFill (juce::ColourGradient (col::neon.withAlpha (0.10f), 0.0f, 0.0f, col::neon.withAlpha (0.0f), 700.0f, 500.0f, true));
    g.fillRect (getLocalBounds());
    g.setGradientFill (juce::ColourGradient (col::cyan.withAlpha (0.05f), (float) getWidth(), (float) getHeight(), col::cyan.withAlpha (0.0f), (float) getWidth() - 700.0f, (float) getHeight() - 500.0f, true));
    g.fillRect (getLocalBounds());

    // header bar
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (0, 0, getWidth(), 64);
    const float half = (float) getWidth() * 0.5f;
    g.setGradientFill (juce::ColourGradient (col::neon.withAlpha (0.0f), 0, 64, col::neon.withAlpha (0.5f), half, 64, false));
    g.fillRect (0.0f, 63.0f, half, 1.0f);
    g.setGradientFill (juce::ColourGradient (col::neon.withAlpha (0.5f), half, 64, col::neon.withAlpha (0.0f), (float) getWidth(), 64, false));
    g.fillRect (half, 63.0f, half, 1.0f);

    // wax drop logo
    {
        const float cx = 36.0f, top = 13.0f, bottom = 51.0f, w = 14.0f;
        juce::Path drop;
        drop.startNewSubPath (cx, top);
        drop.cubicTo (cx + w * 0.4f, top + w * 0.9f, cx + w, bottom - w * 1.1f, cx + w, bottom - w * 0.75f);
        drop.cubicTo (cx + w, bottom - w * 0.2f, cx + w * 0.5f, bottom, cx, bottom);
        drop.cubicTo (cx - w * 0.5f, bottom, cx - w, bottom - w * 0.2f, cx - w, bottom - w * 0.75f);
        drop.cubicTo (cx - w, bottom - w * 1.1f, cx - w * 0.4f, top + w * 0.9f, cx, top);
        drop.closeSubPath();
        g.setColour (col::neon.withAlpha (0.18f));
        g.fillEllipse (cx - 24.0f, 8.0f, 48.0f, 48.0f);
        g.setGradientFill (juce::ColourGradient (col::neon, cx - w, top, col::neonDeep, cx + w, bottom, false));
        g.fillPath (drop);
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.fillEllipse (cx - w * 0.55f, bottom - w * 1.2f, w * 0.38f, w * 0.55f);
    }
    g.setColour (col::text);
    g.setFont (font (23.0f, true, 0.16f));
    g.drawText ("WAXXPERT", 64, 12, 190, 28, juce::Justification::centredLeft, false);
    g.setColour (col::neon);
    g.setFont (mono (10.5f));
    g.drawText ("WAVETABLE SYNTH  v" + juce::String (JucePlugin_VersionString), 65, 38, 190, 14, juce::Justification::centredLeft, false);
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
