#pragma once
// Global FX rack (runs once on the summed voices, so it costs the same for 1 or 32 voices).
// Order: Hyper -> Distortion -> Flanger -> Phaser -> Chorus -> Delay -> Squash -> Reverb -> EQ.
// A disabled module costs nothing.
#include <JuceHeader.h>
#include "WaxParams.h"
#include "WaxVoice.h"

namespace wax
{
    struct DelayLine
    {
        std::vector<float> buf;
        int mask = 0, pos = 0;
        void prepare (int maxSamples)
        {
            int n = 1; while (n < maxSamples + 4) n <<= 1;
            buf.assign ((size_t) n, 0.0f); mask = n - 1; pos = 0;
        }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
        inline void push (float x) noexcept { buf[(size_t) pos] = x; pos = (pos + 1) & mask; }
        inline float read (float delay) const noexcept   // delay in samples (>= 1)
        {
            float rp = (float) pos - delay;
            while (rp < 0) rp += (float) (mask + 1);
            const int i0 = (int) rp; const float f = rp - (float) i0;
            const float a = buf[(size_t) (i0 & mask)], b = buf[(size_t) ((i0 + 1) & mask)];
            return a + f * (b - a);
        }
    };

    class FxRack
    {
    public:
        void prepare (double sampleRate, int maxBlock)
        {
            sr = sampleRate;
            const int ms50 = (int) (sr * 0.05);
            for (auto& d : hyper) d.prepare (ms50);
            for (auto& d : flg) d.prepare (ms50);
            for (auto& d : cho) d.prepare (ms50);
            for (auto& d : dly) d.prepare ((int) (sr * 4.1));
            const juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
            for (auto* f : { &xLow, &xHigh, &xAp }) f->prepare (spec);
            xLow.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
            xHigh.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
            xAp.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
            xLow.setCutoffFrequency (120.0f); xHigh.setCutoffFrequency (2500.0f); xAp.setCutoffFrequency (2500.0f);
            reverb.setSampleRate (sr);
            for (auto& ch : eq) for (auto& f : ch) { f.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, 1000.0f, 1.0f, 1.0f); f.reset(); }
            eqKey = {};
            reset();
        }

        void reset()
        {
            for (auto* arr : { &hyper, &flg, &cho, &dly }) for (auto& d : *arr) d.clear();
            for (auto& s : phs) s.fill (0.0f);
            phsFb.fill (0.0f);
            reverb.reset();
            xLow.reset(); xHigh.reset(); xAp.reset();
            env.fill (0.0f);
            dlyLp.fill (0.0f); dlyHp.fill (0.0f);
            crushHold.fill (0.0f); crushCount = 0.0f;
        }

        /** mod: FX destination offsets (DFxFirst..), already summed from global sources. */
        void process (float* L, float* R, int n, const float* v, const float* mod, float bpm)
        {
            auto m = [mod] (int d) { return mod[d - DFxFirst]; };
            auto pct = [] (float x) { return juce::jlimit (0.0f, 1.0f, x); };
            const int F = P::Fx;

            if (v[F + P::HypOn] > 0.5f)
                hyperFx (L, R, n, v[F + P::HypRate], v[F + P::HypDepth] * 0.01f, pct (v[F + P::HypMix] * 0.01f + m (DHypMix)));
            if (v[F + P::DstOn] > 0.5f)
                distFx (L, R, n, (int) v[F + P::DstType], pct (v[F + P::DstDrive] * 0.01f + m (DDstDrive)), pct (v[F + P::DstMix] * 0.01f + m (DDstMix)));
            if (v[F + P::FlgOn] > 0.5f)
                flangerFx (L, R, n, v[F + P::FlgRate], v[F + P::FlgDepth] * 0.01f, v[F + P::FlgFb] * 0.01f, pct (v[F + P::FlgMix] * 0.01f + m (DFlgMix)));
            if (v[F + P::PhsOn] > 0.5f)
                phaserFx (L, R, n, v[F + P::PhsRate], v[F + P::PhsDepth] * 0.01f, v[F + P::PhsFreq], v[F + P::PhsFb] * 0.01f, pct (v[F + P::PhsMix] * 0.01f + m (DPhsMix)));
            if (v[F + P::ChoOn] > 0.5f)
                chorusFx (L, R, n, v[F + P::ChoRate], v[F + P::ChoDepth] * 0.01f, v[F + P::ChoFb] * 0.01f, pct (v[F + P::ChoMix] * 0.01f + m (DChoMix)));
            if (v[F + P::DlyOn] > 0.5f)
            {
                const int div = (int) v[F + P::DlyDiv];
                const float ms = v[F + P::DlySync] > 0.5f && div > 0 ? (float) (60000.0 / bpm * syncBeats (div)) : v[F + P::DlyMs];
                delayFx (L, R, n, juce::jlimit (1.0f, 4000.0f, ms), juce::jlimit (0.0f, 0.95f, v[F + P::DlyFb] * 0.01f + m (DDlyFb)),
                         v[F + P::DlyPing] > 0.5f, v[F + P::DlyLoCut], v[F + P::DlyHiCut], pct (v[F + P::DlyMix] * 0.01f + m (DDlyMix)));
            }
            if (v[F + P::CmpOn] > 0.5f)
                squashFx (L, R, n, v[F + P::CmpMulti] > 0.5f, pct (v[F + P::CmpDepth] * 0.01f + m (DCmpDepth)), v[F + P::CmpSpeed] * 0.01f,
                          juce::Decibels::decibelsToGain (v[F + P::CmpGain]));
            if (v[F + P::RevOn] > 0.5f)
            {
                juce::Reverb::Parameters rp;
                rp.roomSize = pct (v[F + P::RevSize] * 0.01f + m (DRevSize)) * 0.98f;
                rp.damping = v[F + P::RevDamp] * 0.01f;
                rp.width = v[F + P::RevWidth] * 0.01f;
                const float mix = pct (v[F + P::RevMix] * 0.01f + m (DRevMix));
                rp.wetLevel = mix; rp.dryLevel = 1.0f - mix * 0.5f;
                reverb.setParameters (rp);
                reverb.processStereo (L, R, n);
            }
            if (v[F + P::EqOn] > 0.5f)
                eqFx (L, R, n, v);
        }

    private:
        static constexpr float twoPi = juce::MathConstants<float>::twoPi;

        void hyperFx (float* L, float* R, int n, float rate, float depth, float mix)
        {
            static const float base[3] { 7.0f, 11.5f, 16.0f }, rmul[3] { 1.0f, 1.17f, 0.83f };
            for (int i = 0; i < n; ++i)
            {
                hypPh += rate / (float) sr; hypPh -= (float) (int) hypPh;
                const float inL = L[i], inR = R[i];
                hyper[0].push (inL); hyper[1].push (inR);
                float wl = 0, wr = 0;
                for (int k = 0; k < 3; ++k)
                {
                    const float a = std::sin (twoPi * (hypPh * rmul[k] + 0.33f * (float) k));
                    const float b = std::sin (twoPi * (hypPh * rmul[k] + 0.33f * (float) k + 0.25f));
                    wl += hyper[0].read ((base[k] + depth * 4.0f * a) * 0.001f * (float) sr);
                    wr += hyper[1].read ((base[k] + 2.0f + depth * 4.0f * b) * 0.001f * (float) sr);
                }
                L[i] = inL + mix * (wl * 0.45f - inL * 0.5f * mix);
                R[i] = inR + mix * (wr * 0.45f - inR * 0.5f * mix);
            }
        }

        void distFx (float* L, float* R, int n, int type, float drive, float mix)
        {
            const float g = juce::Decibels::decibelsToGain (drive * 36.0f);
            const float comp = 1.0f / std::sqrt (g);
            for (int ch = 0; ch < 2; ++ch)
            {
                float* x = ch == 0 ? L : R;
                for (int i = 0; i < n; ++i)
                {
                    const float d = x[i], s = d * g;
                    float y;
                    switch (type)
                    {
                        case 0: y = std::tanh (s); break;
                        case 1: y = s / (1.0f + std::abs (s)); break;
                        case 2: y = juce::jlimit (-1.0f, 1.0f, s); break;
                        case 3: y = s > 0 ? std::tanh (s) : std::tanh (s * 0.3f) * 0.6f; break;
                        case 4: y = std::sin (s * 1.2f); break;
                        case 5: y = std::abs (std::tanh (s)) * 1.5f - 0.5f; break;
                        default:
                        {
                            if (ch == 0) crushCount += 1.0f;
                            const float hold = 1.0f + drive * 30.0f;
                            if (crushCount >= hold) { crushCount -= hold; crushHold[0] = L[i]; crushHold[1] = R[i]; }
                            const float steps = std::pow (2.0f, 16.0f - drive * 13.0f);
                            y = std::round (crushHold[(size_t) ch] * steps) / steps;
                            break;
                        }
                    }
                    if (type != 6) y *= juce::jmax (comp, 0.35f) * 1.4f;
                    x[i] = d + mix * (y - d);
                }
            }
        }

        void flangerFx (float* L, float* R, int n, float rate, float depth, float fb, float mix)
        {
            for (int i = 0; i < n; ++i)
            {
                flgPh += rate / (float) sr; flgPh -= (float) (int) flgPh;
                for (int ch = 0; ch < 2; ++ch)
                {
                    float* x = ch == 0 ? L : R;
                    const float lfo = 0.5f + 0.5f * std::sin (twoPi * (flgPh + 0.25f * (float) ch));
                    const float d = (0.4f + depth * 5.5f * lfo) * 0.001f * (float) sr;
                    const float w = flg[(size_t) ch].read (juce::jmax (1.0f, d));
                    flg[(size_t) ch].push (fastTanh (x[i] + fb * w));
                    x[i] = x[i] + mix * (w - x[i] * 0.5f) * 0.9f;
                }
            }
        }

        void phaserFx (float* L, float* R, int n, float rate, float depth, float freq, float fb, float mix)
        {
            for (int i = 0; i < n; ++i)
            {
                phsPh += rate / (float) sr; phsPh -= (float) (int) phsPh;
                for (int ch = 0; ch < 2; ++ch)
                {
                    float* x = ch == 0 ? L : R;
                    const float lfo = std::sin (twoPi * (phsPh + 0.25f * (float) ch));
                    const float f = juce::jlimit (40.0f, (float) sr * 0.4f, freq * std::pow (2.0f, lfo * depth * 2.5f));
                    const float t = std::tan (juce::MathConstants<float>::pi * f / (float) sr);
                    const float a = (t - 1.0f) / (t + 1.0f);
                    float y = x[i] + fb * phsFb[(size_t) ch];
                    auto& st = phs[(size_t) ch];
                    for (int s = 0; s < 6; ++s)
                    {
                        const float out = a * y + st[(size_t) s];
                        st[(size_t) s] = y - a * out;
                        y = out;
                    }
                    phsFb[(size_t) ch] = fastTanh (y);
                    x[i] = x[i] + mix * (y - x[i]) * 0.5f;
                }
            }
        }

        void chorusFx (float* L, float* R, int n, float rate, float depth, float fb, float mix)
        {
            for (int i = 0; i < n; ++i)
            {
                choPh += rate / (float) sr; choPh -= (float) (int) choPh;
                for (int ch = 0; ch < 2; ++ch)
                {
                    float* x = ch == 0 ? L : R;
                    const float a = std::sin (twoPi * (choPh + 0.5f * (float) ch));
                    const float b = std::sin (twoPi * (choPh * 0.73f + 0.3f + 0.5f * (float) ch));
                    const float d1 = (12.0f + depth * 8.0f * a) * 0.001f * (float) sr;
                    const float d2 = (19.0f + depth * 8.0f * b) * 0.001f * (float) sr;
                    const float w = 0.5f * (cho[(size_t) ch].read (d1) + cho[(size_t) ch].read (d2));
                    cho[(size_t) ch].push (x[i] + fb * w);
                    x[i] = x[i] + mix * (w - x[i] * 0.4f);
                }
            }
        }

        void delayFx (float* L, float* R, int n, float ms, float fb, bool ping, float loCut, float hiCut, float mix)
        {
            const float d = ms * 0.001f * (float) sr;
            const float lpA = 1.0f - std::exp (-twoPi * hiCut / (float) sr);
            const float hpA = 1.0f - std::exp (-twoPi * loCut / (float) sr);
            for (int i = 0; i < n; ++i)
            {
                float wl = dly[0].read (d), wr = dly[1].read (d);
                float in[2] { L[i], R[i] }, w[2] { wl, wr };
                for (int ch = 0; ch < 2; ++ch)
                {
                    dlyLp[(size_t) ch] += lpA * (w[ch] - dlyLp[(size_t) ch]);
                    dlyHp[(size_t) ch] += hpA * (dlyLp[(size_t) ch] - dlyHp[(size_t) ch]);
                    w[ch] = dlyLp[(size_t) ch] - dlyHp[(size_t) ch];
                }
                if (ping)
                {
                    dly[0].push (0.5f * (in[0] + in[1]) + fb * w[1]);
                    dly[1].push (fb * w[0]);
                }
                else
                {
                    dly[0].push (in[0] + fb * w[0]);
                    dly[1].push (in[1] + fb * w[1]);
                }
                L[i] = in[0] + mix * wl;
                R[i] = in[1] + mix * wr;
            }
        }

        // OTT-style: compresses down above -12 dB and lifts up below -36 dB (per band when multiband).
        void squashFx (float* L, float* R, int n, bool multi, float depth, float speed, float outGain)
        {
            const float att = std::exp (-1.0f / ((0.0005f + (1.0f - speed) * 0.02f) * (float) sr));
            const float rel = std::exp (-1.0f / ((0.02f + (1.0f - speed) * 0.3f) * (float) sr));
            auto gainFor = [depth] (float envLin)
            {
                const float db = juce::Decibels::gainToDecibels (envLin + 1.0e-9f, -100.0f);
                float g = 0.0f;
                if (db > -12.0f) g = -(db + 12.0f) * (1.0f - 1.0f / 4.0f);
                else if (db < -36.0f && db > -80.0f) g = juce::jmin (24.0f, (-36.0f - db) * (1.0f - 1.0f / 3.0f));
                return juce::Decibels::decibelsToGain (g * depth);
            };
            for (int i = 0; i < n; ++i)
            {
                float out[2] {};
                float bands[3][2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float x = ch == 0 ? L[i] : R[i];
                    if (multi)
                    {
                        float lo = xLow.processSample (ch, x);
                        float rest = x - lo;                       // simple complementary split
                        float mid = xHigh.processSample (ch, rest);
                        bands[0][ch] = lo; bands[1][ch] = mid; bands[2][ch] = rest - mid;
                    }
                    else { bands[0][ch] = x; bands[1][ch] = bands[2][ch] = 0.0f; }
                }
                const int nb = multi ? 3 : 1;
                for (int b = 0; b < nb; ++b)
                {
                    const float lvl = juce::jmax (std::abs (bands[b][0]), std::abs (bands[b][1]));
                    auto& e = env[(size_t) b];
                    e = lvl > e ? att * e + (1.0f - att) * lvl : rel * e + (1.0f - rel) * lvl;
                    const float g = gainFor (e);
                    out[0] += bands[b][0] * g; out[1] += bands[b][1] * g;
                }
                L[i] = out[0] * outGain; R[i] = out[1] * outGain;
            }
        }

        void eqFx (float* L, float* R, int n, const float* v)
        {
            const int F = P::Fx;
            const std::array<float, 7> key { v[F + P::EqLoF], v[F + P::EqLoG], v[F + P::EqMidF], v[F + P::EqMidG], v[F + P::EqMidQ], v[F + P::EqHiF], v[F + P::EqHiG] };
            if (key != eqKey)
            {
                eqKey = key;
                using C = juce::dsp::IIR::Coefficients<float>;
                const auto lo = C::makeLowShelf (sr, key[0], 0.71f, juce::Decibels::decibelsToGain (key[1]));
                const auto mid = C::makePeakFilter (sr, juce::jmin (key[2], (float) sr * 0.45f), key[4], juce::Decibels::decibelsToGain (key[3]));
                const auto hi = C::makeHighShelf (sr, juce::jmin (key[5], (float) sr * 0.45f), 0.71f, juce::Decibels::decibelsToGain (key[6]));
                for (auto& ch : eq) { *ch[0].coefficients = *lo; *ch[1].coefficients = *mid; *ch[2].coefficients = *hi; }
            }
            for (int ch = 0; ch < 2; ++ch)
            {
                float* x = ch == 0 ? L : R;
                for (int i = 0; i < n; ++i)
                    x[i] = eq[(size_t) ch][2].processSample (eq[(size_t) ch][1].processSample (eq[(size_t) ch][0].processSample (x[i])));
            }
        }

        double sr = 44100.0;
        std::array<DelayLine, 2> hyper, flg, cho, dly;
        float hypPh = 0, flgPh = 0, phsPh = 0, choPh = 0, crushCount = 0;
        std::array<std::array<float, 6>, 2> phs {};
        std::array<float, 2> phsFb {}, dlyLp {}, dlyHp {}, crushHold {};
        std::array<float, 3> env {};
        juce::dsp::LinkwitzRileyFilter<float> xLow, xHigh, xAp;
        juce::Reverb reverb;
        std::array<std::array<juce::dsp::IIR::Filter<float>, 3>, 2> eq {};
        std::array<float, 7> eqKey {};
    };
}
