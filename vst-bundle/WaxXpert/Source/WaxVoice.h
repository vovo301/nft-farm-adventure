#pragma once
// One synth voice. Everything that is not audio-rate (envelopes, LFOs, the mod
// matrix, pitch, filter coefficients) runs once per 16-sample control block;
// the inner loops only read tables, filter and mix. That is what keeps many
// voices x unison cheap.
#include <JuceHeader.h>
#include <complex>
#include "WaxParams.h"
#include "WaxTables.h"
#include "WaxKick.h"
#include <array>

namespace wax
{
    constexpr int ctrlBlock = 16;
    constexpr int maxUnison = 16;
    constexpr int voicePool = 48;

    inline float fastTanh (float x) noexcept
    {
        x = juce::jlimit (-3.0f, 3.0f, x);
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    //==========================================================================
    constexpr int lfoTableSize = 1024;

    /** A hand-drawn LFO cycle: breakpoints (x 0..1, y -1..1) with a bend per segment. */
    struct LfoShape
    {
        struct Pt { float x, y, curve; };   // curve: bend of the segment that starts here, -1..1
        std::vector<Pt> pts { { 0.0f, -1.0f, 0.0f }, { 0.5f, 1.0f, 0.0f }, { 1.0f, -1.0f, 0.0f } };

        static float bend (float t, float c) noexcept
        {
            if (std::abs (c) < 0.01f) return t;
            const float e = std::pow (2.0f, std::abs (c) * 3.0f);
            return c > 0 ? 1.0f - std::pow (1.0f - t, e) : std::pow (t, e);
        }

        float valueAt (float x) const noexcept
        {
            if (pts.empty()) return 0.0f;
            if (x <= pts.front().x) return pts.front().y;
            for (size_t i = 1; i < pts.size(); ++i)
                if (x <= pts[i].x)
                {
                    const auto& a = pts[i - 1]; const auto& b = pts[i];
                    const float w = b.x - a.x;
                    const float t = w <= 1.0e-6f ? 1.0f : (x - a.x) / w;
                    return a.y + (b.y - a.y) * bend (t, a.curve);
                }
            return pts.back().y;
        }

        void render (float* dest) const noexcept
        {
            for (int i = 0; i <= lfoTableSize; ++i) dest[i] = valueAt ((float) i / (float) lfoTableSize);
        }

        /** Keeps the points sorted, inside the box, with fixed ends. */
        void sanitise()
        {
            if (pts.size() < 2) pts = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } };
            std::stable_sort (pts.begin(), pts.end(), [] (const Pt& a, const Pt& b) { return a.x < b.x; });
            for (auto& p : pts) { p.x = juce::jlimit (0.0f, 1.0f, p.x); p.y = juce::jlimit (-1.0f, 1.0f, p.y); p.curve = juce::jlimit (-1.0f, 1.0f, p.curve); }
            pts.front().x = 0.0f; pts.back().x = 1.0f;
            if (pts.size() > 128) pts.resize (128);
        }

        juce::String toString() const
        {
            juce::StringArray a;
            for (auto& p : pts) a.add (juce::String (p.x, 4) + "," + juce::String (p.y, 4) + "," + juce::String (p.curve, 3));
            return a.joinIntoString (";");
        }
        static LfoShape fromString (const juce::String& s)
        {
            LfoShape out;
            out.pts.clear();
            for (auto& item : juce::StringArray::fromTokens (s, ";", ""))
            {
                auto f = juce::StringArray::fromTokens (item, ",", "");
                if (f.size() >= 2) out.pts.push_back ({ f[0].getFloatValue(), f[1].getFloatValue(), f.size() > 2 ? f[2].getFloatValue() : 0.0f });
            }
            out.sanitise();
            return out;
        }

        /** Breakpoint versions of the built-in shapes, for starting a drawing. */
        static LfoShape preset (int s)
        {
            LfoShape o; o.pts.clear();
            switch (s)
            {
                case 0: o.pts = { { 0, 0, 0.55f }, { 0.25f, 1, -0.55f }, { 0.5f, 0, 0.55f }, { 0.75f, -1, -0.55f }, { 1, 0, 0 } }; break;
                case 1: o.pts = { { 0, 0, 0 }, { 0.25f, 1, 0 }, { 0.75f, -1, 0 }, { 1, 0, 0 } }; break;
                case 2: o.pts = { { 0, -1, 0 }, { 1, 1, 0 } }; break;
                case 3: o.pts = { { 0, 1, 0 }, { 1, -1, 0 } }; break;
                case 4: o.pts = { { 0, 1, 0 }, { 0.4999f, 1, 0 }, { 0.5f, -1, 0 }, { 1, -1, 0 } }; break;
                case 5: for (int i = 0; i < 8; ++i) { const float y = (float) i / 3.5f - 1.0f; o.pts.push_back ({ i / 8.0f, y, 0 }); o.pts.push_back ({ (i + 1) / 8.0f - 0.0001f, y, 0 }); } break;
                case 8: o.pts = { { 0, -1, -0.6f }, { 1, 1, 0 } }; break;
                case 9: o.pts = { { 0, 1, 0.6f }, { 1, -1, 0 } }; break;
                default: o.pts = { { 0, -1, 0 }, { 0.5f, 1, 0 }, { 1, -1, 0 } }; break;
            }
            o.sanitise();
            return o;
        }
    };

    /** KICK LOCK display trace: phase error over the first 240 ms of the last locked note. */
    struct KickTrace
    {
        static constexpr int n = 96;
        static constexpr double step = 0.0025;                 // seconds per point
        std::array<std::atomic<float>, n> locked {}, free {}, weight {};
        std::atomic<juce::uint32> owner { 0 };
        std::atomic<int> filled { 0 };
    };

    /** Snapshot of everything a voice needs for one audio block (filled by the processor). */
    struct Context
    {
        // KICK LOCK (set by the processor each block when the lock is on)
        const kick::Reference* kick = nullptr;
        double kickFrom = 0.02, kickTo = 0.22, kickGlide = 0.012, kickTrim = 0.0;
        float kickFollow = 0.7f;
        KickTrace* kickTrace = nullptr;
        const float* v = nullptr;                              // plain parameter values, P:: order
        std::array<const Wavetable*, numOsc> tables {};
        double sampleRate = 44100.0;
        float bpm = 120.0f;
        std::array<float, numLfos> globalLfo {};               // free-running LFO values
        std::array<const float*, numLfos> lfoTables {};        // drawn LFO shapes (lfoTableSize + 1 points)
        float wheel = 0.0f, after = 0.0f, bend = 0.0f;
        struct Slot { int src, via, dst; float amt; };
        std::array<Slot, numSlots> slots {};
        int numActiveSlots = 0;
        bool needsOtherA = false, needsOtherB = false;         // FM/RM warp in use
    };

    //==========================================================================
    struct Env
    {
        enum Stage { Idle, Attack, Hold, Decay, Sustain, Release };
        Stage stage = Idle;
        float level = 0.0f, from = 0.0f, t = 0.0f;

        void gateOn()  { stage = Attack; from = level; t = 0.0f; }
        void gateOff() { if (stage != Idle) { stage = Release; from = level; t = 0.0f; } }
        void kill()    { if (stage != Idle) { stage = Release; from = level; t = 0.0f; killing = true; } }
        bool killing = false;

        static float curve (float p, float c) noexcept   // c in -1..1; 0 = linear
        {
            if (std::abs (c) < 0.01f) return p;
            const float e = std::pow (2.0f, std::abs (c) * 3.0f);
            return c > 0 ? 1.0f - std::pow (1.0f - p, e) : std::pow (p, e);
        }

        /** Advances dt seconds; base = first index of this envelope's params. */
        float step (const float* v, int base, float dt) noexcept
        {
            const float att = v[base + P::Att], hold = v[base + P::Hold], dec = v[base + P::Dec];
            const float sus = v[base + P::Sus] * 0.01f, rel = killing ? 0.003f : v[base + P::Rel];
            const float ac = v[base + P::ACurve] * 0.01f, dc = v[base + P::DCurve] * 0.01f, rc = v[base + P::RCurve] * 0.01f;
            switch (stage)
            {
                case Idle: level = 0.0f; break;
                case Attack:
                    t += dt / juce::jmax (0.0005f, att);
                    if (t >= 1.0f) { level = 1.0f; stage = Hold; t = 0.0f; }
                    else level = from + (1.0f - from) * curve (t, -ac);
                    break;
                case Hold:
                    t += dt;
                    if (t >= hold) { stage = Decay; t = 0.0f; }
                    break;
                case Decay:
                    t += dt / juce::jmax (0.0005f, dec);
                    if (t >= 1.0f) { level = sus; stage = Sustain; }
                    else level = 1.0f - (1.0f - sus) * curve (t, dc);
                    break;
                case Sustain: level = sus; break;
                case Release:
                    t += dt / juce::jmax (0.0005f, rel);
                    if (t >= 1.0f) { level = 0.0f; stage = Idle; killing = false; }
                    else level = from * (1.0f - curve (t, rc));
                    break;
            }
            return level;
        }
    };

    //==========================================================================
    struct Lfo
    {
        float phase = 0.0f, value = 0.0f, smoothed = 0.0f, held = 0.0f, prev = 0.0f, next = 0.0f, age = 0.0f;
        bool done = false;
        juce::Random* rng = nullptr;
        const float* custom = nullptr;   // drawn shape, used when the shape is "Custom"

        static float shape (int s, float p, float held, float prev, float next, const float* table = nullptr) noexcept
        {
            switch (s)
            {
                case 0: return std::sin (juce::MathConstants<float>::twoPi * p);
                case 1: return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
                case 2: return 2.0f * p - 1.0f;
                case 3: return 1.0f - 2.0f * p;
                case 4: return p < 0.5f ? 1.0f : -1.0f;
                case 5: return std::floor (p * 8.0f) / 3.5f - 1.0f;
                case 6: return held;
                case 7: { const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * p); return prev + (next - prev) * w; }
                case 8: return 2.0f * (std::exp (3.0f * p) - 1.0f) / (std::exp (3.0f) - 1.0f) - 1.0f;
                case 9: return 2.0f * (std::exp (3.0f * (1.0f - p)) - 1.0f) / (std::exp (3.0f) - 1.0f) - 1.0f;
                case 10:
                {
                    if (table == nullptr) return 0.0f;
                    const float x = juce::jlimit (0.0f, 1.0f, p) * (float) lfoTableSize;
                    const int i = juce::jmin ((int) x, lfoTableSize - 1);
                    return table[i] + (x - (float) i) * (table[i + 1] - table[i]);
                }
                default: return 0.0f;
            }
        }

        void reset (float startPhase)
        {
            phase = startPhase; age = 0.0f; done = false;
            held = rng ? rng->nextFloat() * 2.0f - 1.0f : 0.0f;
            prev = held; next = rng ? rng->nextFloat() * 2.0f - 1.0f : 0.0f;
            smoothed = shape (0, phase, held, prev, next);
        }

        /** rateHz already includes sync and modulation. Returns bipolar value before uni/rise. */
        float step (int shapeIdx, double rateHz, float dt, bool oneShot, float smooth) noexcept
        {
            if (! done)
            {
                phase += (float) (rateHz * dt);
                if (phase >= 1.0f)
                {
                    if (oneShot) { phase = 0.9999f; done = true; }
                    else
                    {
                        phase -= std::floor (phase);
                        held = rng ? rng->nextFloat() * 2.0f - 1.0f : 0.0f;
                        prev = next; next = rng ? rng->nextFloat() * 2.0f - 1.0f : 0.0f;
                    }
                }
            }
            age += dt;
            const float raw = shape (shapeIdx, phase, held, prev, next, custom);
            const float coef = smooth <= 0.001f ? 1.0f : 1.0f - std::exp (-dt / (0.0005f + smooth * smooth * 0.5f));
            smoothed += coef * (raw - smoothed);
            return smoothed;
        }
    };

    //==========================================================================
    /** Zavalishin TPT state-variable filter. */
    struct Svf
    {
        float ic1 = 0, ic2 = 0;
        void reset() { ic1 = ic2 = 0; }
        inline void tick (float x, float a1, float a2, float a3, float k, float& lp, float& bp, float& hp) noexcept
        {
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            lp = v2; bp = v1; hp = x - k * v1 - v2;
        }
    };

    struct Coef
    {
        float a1 = 0, a2 = 0, a3 = 0, k = 2;
        void set (float g, float kk) noexcept { k = kk; a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    };

    /** One stereo filter slot of a voice (any type). */
    struct VoiceFilter
    {
        std::array<Svf, 2> s1, s2;
        std::array<std::array<Svf, 3>, 2> formant;
        std::vector<float> comb[2];
        int combPos = 0, combMask = 0;
        Coef c1, c2;
        std::array<Coef, 3> fc;
        std::array<float, 3> fgain {};
        float peakGain = 0.0f, combDelay = 100.0f, combFb = 0.0f, driveGain = 1.0f, driveComp = 1.0f, mix = 1.0f;
        int type = 0;
        bool drive = false;

        void prepare (double sr)
        {
            int n = 1;
            while (n < (int) (sr / 18.0) + 4) n <<= 1;
            for (auto& c : comb) c.assign ((size_t) n, 0.0f);
            combMask = n - 1;
        }

        void reset()
        {
            for (auto& s : s1) s.reset();
            for (auto& s : s2) s.reset();
            for (auto& ch : formant) for (auto& s : ch) s.reset();
            for (auto& c : comb) std::fill (c.begin(), c.end(), 0.0f);
            combPos = 0;
        }

        void update (int t, float cutoffHz, float res, float drv, float mixAmt, double sr) noexcept
        {
            type = t;
            mix = mixAmt;
            const float fc0 = juce::jlimit (16.0f, (float) sr * 0.45f, cutoffHz);
            const float g = std::tan (juce::MathConstants<float>::pi * fc0 / (float) sr);
            const float kRes = 2.0f - 1.97f * res;
            peakGain = 0.5f + 3.5f * res;
            drive = drv > 0.001f;
            driveGain = 1.0f + drv * drv * 24.0f;
            driveComp = 1.0f / std::sqrt (driveGain);

            switch (t)
            {
                case 1: case 3: case 5: case 12:     // 24 dB: first stage plain Butterworth, second resonant
                    c1.set (g, 1.41421f); c2.set (g, t == 12 ? 2.0f - 1.6f * res : kRes); break;
                case 9: case 10:
                    combDelay = juce::jlimit (2.0f, (float) combMask - 2.0f, (float) sr / fc0);
                    combFb = (t == 9 ? 1.0f : -1.0f) * res * 0.97f;
                    break;
                case 11:
                {
                    static const float F[5][3] { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 2950 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
                    const float s = juce::jlimit (0.0f, 0.9999f, normFromCutoff (cutoffHz)) * 4.0f;
                    const int k = (int) s; const float fr = s - (float) k;
                    const float q = 2.0f - 1.9f * (0.4f + 0.6f * res);
                    for (int j = 0; j < 3; ++j)
                    {
                        const float f = juce::jmin ((float) sr * 0.45f, F[k][j] + fr * (F[k + 1][j] - F[k][j]));
                        fc[(size_t) j].set (std::tan (juce::MathConstants<float>::pi * f / (float) sr), q * 0.35f);
                        fgain[(size_t) j] = j == 0 ? 1.0f : (j == 1 ? 0.7f : 0.45f);
                    }
                    break;
                }
                default: c1.set (g, kRes); break;
            }
        }

        inline float process (int ch, float x) noexcept
        {
            const float dry = x;
            if (drive) x = fastTanh (x * driveGain) * (1.0f + driveComp) * 0.5f;
            float lp, bp, hp, y;
            switch (type)
            {
                case 0: s1[(size_t) ch].tick (x, c1.a1, c1.a2, c1.a3, c1.k, lp, bp, hp); y = lp; break;
                case 1: case 12:
                    s1[(size_t) ch].tick (x, c1.a1, c1.a2, c1.a3, c1.k, lp, bp, hp);
                    if (type == 12) lp = fastTanh (lp * 1.5f) * 0.75f;
                    s2[(size_t) ch].tick (lp, c2.a1, c2.a2, c2.a3, c2.k, y, bp, hp); break;
                case 2: s1[(size_t) ch].tick (x, c1.a1, c1.a2, c1.a3, c1.k, lp, bp, hp); y = hp; break;
                case 3:
                    s1[(size_t) ch].tick (x, c1.a1, c1.a2, c1.a3, c1.k, lp, bp, hp);
                    s2[(size_t) ch].tick (hp, c2.a1, c2.a2, c2.a3, c2.k, lp, bp, y); break;
                case 4: s1[(size_t) ch].tick (x, c1.a1, c1.a2, c1.a3, c1.k, lp, bp, hp); y = bp * c1.k; break;
                case 5:
                    s1[(size_t) ch].tick (x, c1.a1, c1.a2, c1.a3, c1.k, lp, bp, hp);
                    s2[(size_t) ch].tick (bp * c1.k, c2.a1, c2.a2, c2.a3, c2.k, lp, y, hp); y *= c2.k; break;
                case 6: s1[(size_t) ch].tick (x, c1.a1, c1.a2, c1.a3, c1.k, lp, bp, hp); y = lp + hp; break;
                case 7: s1[(size_t) ch].tick (x, c1.a1, c1.a2, c1.a3, c1.k, lp, bp, hp); y = x + peakGain * bp * c1.k; break;
                case 8: s1[(size_t) ch].tick (x, c1.a1, c1.a2, c1.a3, c1.k, lp, bp, hp); y = x - 2.0f * c1.k * bp; break;
                case 9: case 10:
                {
                    auto& buf = comb[ch];
                    float rp = (float) combPos - combDelay;
                    if (rp < 0) rp += (float) (combMask + 1);
                    const int i0 = (int) rp; const float fr = rp - (float) i0;
                    const float d = buf[(size_t) (i0 & combMask)] + fr * (buf[(size_t) ((i0 + 1) & combMask)] - buf[(size_t) (i0 & combMask)]);
                    y = x + combFb * d;
                    buf[(size_t) combPos] = fastTanh (y);
                    if (ch == 1) combPos = (combPos + 1) & combMask;
                    y *= 0.6f;
                    break;
                }
                case 11:
                    y = 0.0f;
                    for (int j = 0; j < 3; ++j)
                    {
                        auto& c = fc[(size_t) j];
                        formant[(size_t) ch][(size_t) j].tick (x, c.a1, c.a2, c.a3, c.k, lp, bp, hp);
                        y += bp * fgain[(size_t) j] * c.k * 2.0f;
                    }
                    break;
                default: y = x; break;
            }
            return dry + mix * (y - dry);
        }
    };

    /** Steady-state response of a filter slot at hz (start values, no modulation or drive). */
    inline std::complex<double> filterResponse (int type, float cutoffHz, float res, float mixAmt, double hz, double sr)
    {
        const double fc0 = juce::jlimit (16.0, sr * 0.45, (double) cutoffHz);
        const double g = std::tan (juce::MathConstants<double>::pi * fc0 / sr);
        const std::complex<double> s (0.0, std::tan (juce::MathConstants<double>::pi * juce::jmin (hz, sr * 0.49) / sr) / g);
        const double kRes = 2.0 - 1.97 * res;
        auto lp = [&] (double k) { return 1.0 / (s * s + k * s + 1.0); };
        auto bp = [&] (double k) { return s / (s * s + k * s + 1.0); };
        auto hp = [&] (double k) { return s * s / (s * s + k * s + 1.0); };
        std::complex<double> y (1.0, 0.0);
        switch (type)
        {
            case 0:  y = lp (kRes); break;
            case 1:  y = lp (1.41421) * lp (kRes); break;
            case 12: y = lp (1.41421) * lp (2.0 - 1.6 * res); break;
            case 2:  y = hp (kRes); break;
            case 3:  y = hp (1.41421) * hp (kRes); break;
            case 4:  y = bp (kRes) * kRes; break;
            case 5:  y = bp (1.41421) * 1.41421 * bp (kRes) * kRes; break;
            case 6:  y = lp (kRes) + hp (kRes); break;
            case 7:  y = 1.0 + (0.5 + 3.5 * res) * bp (kRes) * kRes; break;
            case 8:  y = 1.0 - 2.0 * kRes * bp (kRes); break;
            default: y = 1.0; break;   // comb / formant: not modelled
        }
        return 1.0 + (double) mixAmt * (y - 1.0);
    }

    //==========================================================================
    class Voice
    {
    public:
        int note = -1;
        float velocity = 1.0f;
        bool gate = false;
        juce::uint64 age = 0;

        bool isActive() const noexcept   { return amp.stage != Env::Idle; }
        bool isReleasing() const noexcept { return amp.stage == Env::Release || ! gate; }

        void prepare (double sr)
        {
            for (auto& f : filters) f.prepare (sr);
            for (auto& l : lfos) l.rng = &rng;
            rng.setSeed ((juce::int64) (reinterpret_cast<std::uintptr_t> (this) & 0xffffff));
        }

        void start (int midiNote, float vel, const Context& c, bool legato, bool glideFrom, float fromPitch)
        {
            const float* v = c.v;
            note = midiNote; velocity = vel; gate = true;
            target = (float) midiNote;
            pitch = glideFrom ? fromPitch : target;
            if (legato && isActive())
                return;   // keep envelopes and phases running
            kt.on = false;
            prevPhases = phases; prevSub = subPhase;   // KICK LOCK glide continues from here
            const bool wasSounding = isActive();

            randomValue = rng.nextFloat() * 2.0f - 1.0f;
            amp.level = isActive() ? amp.level : 0.0f;
            amp.killing = false;
            amp.gateOn();
            for (auto& e : envs) { e.killing = false; e.gateOn(); }
            for (int l = 0; l < numLfos; ++l)
                lfos[(size_t) l].reset (v[P::lfo (l) + P::LPhase] / 360.0f);
            for (int o = 0; o < numOsc; ++o)
            {
                const float ph = v[P::osc (o) + P::Phase] / 360.0f, rnd = v[P::osc (o) + P::Rand] * 0.01f;
                for (int u = 0; u < maxUnison; ++u)
                {
                    float p = ph + rnd * rng.nextFloat();
                    phases[(size_t) o][(size_t) u] = p - std::floor (p);
                }
            }
            subPhase = 0.0f;
            pitchedNoisePhase = 0.0f;
            if (! isActiveBefore)
            {
                for (auto& f : filters) f.reset();
                filtersFresh = true;
            }
            isActiveBefore = true;
            if (! wasSounding) lastAmp = 0.0f;   // a retrigger keeps its level (no click)
        }

        /** KICK LOCK: every unison voice of the oscillator starts at the locked phase
            (Phase / Random Phase are overridden; detune spreads them afterwards). */
        void lockOscPhase (int o, float p) noexcept
        {
            for (auto& ph : phases[(size_t) o]) ph = wrap (p);
        }
        void lockSubPhase (float p) noexcept { subPhase = wrap (p); }
        /** A retriggered, sounding voice: go back to the phases it had before start(). */
        void restorePrevPhases() noexcept { phases = prevPhases; subPhase = prevSub; }
        float ampLevel() const noexcept { return isActive() ? amp.level : 0.0f; }
        float oscPhase (int o) const noexcept { return phases[(size_t) o][0]; }
        float subPhaseNow() const noexcept { return subPhase; }

        /** KICK LOCK tracking. Path 0/1 = OSC A/B, 2 = SUB. harm = the table's first harmonic
            (complex); the filter phase is re-evaluated every block from the live cutoff, so
            Env 2 / matrix / LFO movement of the filter is followed too.
            glide: the path is already sounding, so it slides into phase instead of jumping. */
        void beginKickTrack (double kickTime, const std::array<std::complex<double>, 3>& harm,
                             const std::array<bool, 3>& use, bool glide, juce::uint32 id, const std::array<float, 3>& freeStart,
                             const std::array<double, 3>& sysArg)
        {
            kt.on = true; kt.t = kickTime; kt.t0 = kickTime; kt.harm = harm; kt.use = use; kt.id = id; kt.hz = 0.0;
            kt.sysArg = sysArg;
            for (int k = 0; k < 3; ++k) { kt.catching[(size_t) k] = glide; kt.freeP[(size_t) k] = freeStart[(size_t) k]; }
        }
        void endKickTrack() noexcept { kt.on = false; }

        /** KICK LOCK on a note that starts from silence: the filters would start from zero and ring for the
            first cycles (a resonant low-pass near the bass rings for 20-40 ms, exactly where the kick is loudest),
            pulling the phase away. So before the note starts, the filters are run on the bass fundamental the
            oscillators are about to play - same phase, level, pan and unison - for a few periods: the note then
            starts with the filters already settled. harm = each path's first table harmonic (complex, table units). */
        void warmFilters (const float* v, const std::array<std::complex<double>, 3>& harm, const std::array<bool, 3>& use,
                          const std::array<double, 3>& hz, double sr) noexcept
        {
            if (! filtersFresh) return;
            const bool serial = v[P::FRoute] > 0.5f;
            bool anyFilter = false;
            const float keyOffset = ((float) note - 60.0f);
            for (int f = 0; f < numFilters; ++f)
            {
                const int b = P::filt (f);
                if (v[b + P::FOn] < 0.5f) continue;
                anyFilter = true;
                const float cutHz = cutoffFromNorm (normFromCutoff (v[b + P::FCut])) * std::pow (2.0f, keyOffset * v[b + P::FKey] * 0.01f / 12.0f);
                filters[(size_t) f].update ((int) v[b + P::FType], cutHz, v[b + P::FRes] * 0.01f, v[b + P::FDrive] * 0.01f, v[b + P::FMix] * 0.01f, sr);
            }
            if (! anyFilter) return;

            struct Src { double amp[2], ph0, inc; bool f1, f2; };
            std::array<Src, 3> src {};
            int nSrc = 0;
            double lowest = 1.0e9;
            for (int o = 0; o < numOsc; ++o)
            {
                if (! use[(size_t) o]) continue;
                const int b = P::osc (o);
                const int uni = juce::jlimit (1, maxUnison, (int) v[b + P::Uni]);
                const float blend = v[b + P::Blend] * 0.01f, width = v[b + P::Width] * 0.01f, pan = v[b + P::Pan] * 0.01f;
                float sumL = 0.0f, sumR = 0.0f, norm = 0.0f;
                for (int u = 0; u < uni; ++u)   // same unison gains as renderOsc; all voices start in phase under the lock
                {
                    const float spread = uni > 1 ? 2.0f * (float) u / (float) (uni - 1) - 1.0f : 0.0f;
                    const float w = std::abs (spread);
                    const float gain = uni > 1 ? (1.0f - blend) * (1.0f - w) + blend * juce::jmax (w, 0.35f) : 1.0f;
                    float l, r; panGains (pan + spread * width, l, r);
                    sumL += l * gain; sumR += r * gain; norm += gain * gain;
                }
                const double k = (double) v[b + P::Level] * 0.01 / std::sqrt (juce::jmax (1.0e-4f, norm)) * 2.0 * std::abs (harm[(size_t) o]) / (double) tableSize;
                src[(size_t) nSrc++] = { { k * sumL, k * sumR }, kick::twoPi * phases[(size_t) o][0] + std::arg (harm[(size_t) o]),
                                         kick::twoPi * hz[(size_t) o] / sr, v[b + P::ToF1] > 0.5f, v[b + P::ToF2] > 0.5f };
                lowest = juce::jmin (lowest, hz[(size_t) o]);
            }
            if (use[2])
            {
                float l, r; panGains (v[P::Sub + P::SPan] * 0.01f, l, r);
                const double k = (double) v[P::Sub + P::SLevel] * 0.01 * 2.0 * std::abs (harm[2]) / (double) tableSize;
                src[(size_t) nSrc++] = { { k * l, k * r }, kick::twoPi * subPhase + std::arg (harm[2]), kick::twoPi * hz[2] / sr,
                                         v[P::Sub + P::SF1] > 0.5f, v[P::Sub + P::SF2] > 0.5f };
                lowest = juce::jmin (lowest, hz[2]);
            }
            if (nSrc == 0 || lowest <= 0.0) return;
            const int K = juce::jlimit (64, 8192, (int) (4.0 * sr / lowest));   // four periods of the lowest path
            const bool on1 = v[P::filt (0) + P::FOn] > 0.5f, on2 = v[P::filt (1) + P::FOn] > 0.5f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = -K; i < 0; ++i)
                {
                    // fade the sinusoid in over the first period so the warm-up itself starts gently
                    const double fade = juce::jmin (1.0, (double) (i + K) / (0.25 * K));
                    double x1 = 0.0, x2 = 0.0;
                    for (int s2 = 0; s2 < nSrc; ++s2)
                    {
                        const auto& q = src[(size_t) s2];
                        const double x = fade * q.amp[ch] * std::cos (q.ph0 + q.inc * (double) i);
                        if (q.f1) x1 += x;
                        if (q.f2 && ! (q.f1 && serial)) x2 += x;
                    }
                    float y1 = (float) x1;
                    if (on1) y1 = filters[0].process (ch, (float) x1);
                    if (serial) x2 += y1;
                    if (on2) filters[1].process (ch, (float) x2);
                }
            filtersFresh = false;
        }
        bool isKickTracking() const noexcept { return kt.on; }
        // closed loop: what the plugin measured on its own output, in radians (positive = bass ahead of the kick)
        void setKickAdj (double a) noexcept { kt.adj = a; }
        double kickAdj() const noexcept { return kt.adj; }
        /** Moves the target by -step and slides there (never a jump, at least 8 ms per half cycle). */
        void addKickAdj (double step) noexcept
        {
            kt.adj = std::remainder (kt.adj + step, kick::twoPi);
            for (int k = 0; k < 3; ++k) if (kt.use[(size_t) k]) kt.catching[(size_t) k] = true;
        }
        double kickTime() const noexcept { return kt.t; }
        double kickStart() const noexcept { return kt.t0; }
        double kickHz() const noexcept { return kt.hz; }
        juce::uint32 kickId() const noexcept { return kt.id; }

        void release() { gate = false; amp.gateOff(); for (auto& e : envs) e.gateOff(); }
        void kill()    { gate = false; amp.kill(); }
        void glideTo (int midiNote) { note = midiNote; target = (float) midiNote; }

        /** Renders n (<= ctrlBlock) samples, adds into outL/outR. */
        void render (const Context& c, float* outL, float* outR, int n, float glideCoef, float* fxModOut)
        {
            const float* v = c.v;
            const float dt = (float) n / (float) c.sampleRate;

            // envelopes ------------------------------------------------------
            const float ampStart = lastAmp;
            const float ampEnd = amp.step (v, P::env (0), dt);
            float env[numEnvs];
            env[0] = ampEnd;
            for (int e = 1; e < numEnvs; ++e)
                env[e] = envs[(size_t) e].step (v, P::env (e), dt);

            // LFOs (rate mod from last block's matrix) ------------------------
            float lfo[numLfos];
            for (int l = 0; l < numLfos; ++l)
            {
                const int b = P::lfo (l);
                const int mode = (int) v[b + P::LMode];
                float val;
                if (mode == 0) val = c.globalLfo[(size_t) l];
                else
                {
                    const int sync = (int) v[b + P::LSync];
                    double rate = sync == 0 ? (double) v[b + P::LRate] : (double) c.bpm / 60.0 / syncBeats (sync);
                    rate *= std::pow (2.0, (double) juce::jlimit (-1.0f, 1.0f, acc[(size_t) (DLfo1Rate + l)]) * 6.0);
                    lfos[(size_t) l].custom = c.lfoTables[(size_t) l];
                    val = lfos[(size_t) l].step ((int) v[b + P::LShape], rate, dt, mode == 2, v[b + P::LSmooth] * 0.01f);
                }
                const float rise = v[b + P::LRise];
                if (mode != 0 && rise > 0.001f) val *= juce::jmin (1.0f, lfos[(size_t) l].age / rise);
                if (v[b + P::LUni] > 0.5f) val = 0.5f * (val + 1.0f);
                lfo[l] = val;
                lfoOut[l] = val;
            }
            for (int e = 0; e < numEnvs; ++e) envOut[e] = env[e];

            // matrix -----------------------------------------------------------
            float src[srcCount];
            src[SNone] = 0.0f;
            for (int e = 0; e < numEnvs; ++e) src[SEnv1 + e] = env[e];
            for (int l = 0; l < numLfos; ++l) src[SLfo1 + l] = lfo[l];
            src[SVel] = velocity;
            src[SNote] = juce::jlimit (-1.0f, 1.0f, ((float) note - 60.0f) / 48.0f);
            src[SWheel] = c.wheel; src[SAfter] = juce::jmax (c.after, polyAfter); src[SBend] = c.bend;
            for (int m = 0; m < numMacros; ++m) src[SMac1 + m] = v[P::Macro + m] * 0.01f;
            src[SRandom] = randomValue;

            acc.fill (0.0f);
            for (int s = 0; s < c.numActiveSlots; ++s)
            {
                const auto& sl = c.slots[(size_t) s];
                acc[(size_t) sl.dst] += src[sl.src] * (sl.via == SNone ? 1.0f : src[sl.via]) * sl.amt;
            }
            if (fxModOut != nullptr)   // the first active voice reports per-voice sources to FX dests
                for (int d = DFxFirst; d < dstCount; ++d) fxModOut[d - DFxFirst] = acc[(size_t) d];

            // pitch -------------------------------------------------------------
            pitch += (target - pitch) * glideCoef;
            const float bendSemis = c.bend * v[P::Voice + P::Bend];
            const float basePitch = pitch + bendSemis + acc[DPitchAll] * 48.0f;
            const bool eco = v[P::Voice + P::Eco] > 0.5f;

            // buses: 0 dry, 1 -> F1, 2 -> F2
            float bus[3][2][ctrlBlock];
            std::memset (bus, 0, sizeof (bus));
            const bool serial = v[P::FRoute] > 0.5f;
            auto busFor = [&] (bool f1, bool f2, int& a, int& b) { a = f1 ? 1 : (f2 ? 2 : 0); b = (f1 && f2 && ! serial) ? 2 : -1; };

            const bool aUses = v[P::osc (0) + P::WarpMode] >= 9, bUses = v[P::osc (1) + P::WarpMode] >= 9;
            const bool aFirst = ! (aUses && ! bUses);
            for (int k = 0; k < 2; ++k)
            {
                const int o = aFirst ? k : 1 - k;
                const int b = P::osc (o);
                if (v[b + P::On] < 0.5f || c.tables[(size_t) o] == nullptr) { std::fill (other[o], other[o] + n, 0.0f); continue; }
                const int d0 = o == 0 ? DOscA : DOscB;
                const float level = juce::jlimit (0.0f, 1.0f, v[b + P::Level] * 0.01f + acc[(size_t) (d0 + DLevel)]);
                const float pan = juce::jlimit (-1.0f, 1.0f, v[b + P::Pan] * 0.01f + acc[(size_t) (d0 + DPan)] * 2.0f);
                const float semis = basePitch + 12.0f * v[b + P::Oct] + v[b + P::Semi] + v[b + P::Fine] * 0.01f + acc[(size_t) (d0 + DPitch)] * 48.0f;
                const float pos = juce::jlimit (0.0f, 1.0f, v[b + P::Pos] * 0.01f + acc[(size_t) (d0 + DPos)]);
                const float warp = juce::jlimit (0.0f, 1.0f, v[b + P::Warp] * 0.01f + acc[(size_t) (d0 + DWarp)]);
                const float detune = juce::jlimit (0.0f, 1.0f, v[b + P::Detune] * 0.01f + acc[(size_t) (d0 + DDetune)]);
                const float blend = juce::jlimit (0.0f, 1.0f, v[b + P::Blend] * 0.01f + acc[(size_t) (d0 + DBlend)]);
                const float width = juce::jlimit (0.0f, 1.0f, v[b + P::Width] * 0.01f + acc[(size_t) (d0 + DWidth)]);
                const int uni = juce::jlimit (1, maxUnison, (int) v[b + P::Uni]);
                const int warpMode = (int) v[b + P::WarpMode];

                int ba, bb;
                busFor (v[b + P::ToF1] > 0.5f, v[b + P::ToF2] > 0.5f, ba, bb);
                if (kt.on && kt.use[(size_t) o])
                    steer (c, o, semis, v[b + P::ToF1] > 0.5f, v[b + P::ToF2] > 0.5f, serial, phases[(size_t) o].data(), uni, n);
                std::fill (other[o], other[o] + n, 0.0f);
                renderOsc (*c.tables[(size_t) o], o, semis, pos, warpMode, warp, detune, blend, width, uni, level, pan,
                           eco, other[1 - o], bus[ba][0], bus[ba][1], bb >= 0 ? bus[bb][0] : nullptr, bb >= 0 ? bus[bb][1] : nullptr,
                           other[o], n, c.sampleRate);
            }

            // sub ----------------------------------------------------------------
            if (v[P::Sub + P::SOn] > 0.5f)
            {
                const float lvl = juce::jlimit (0.0f, 1.0f, v[P::Sub + P::SLevel] * 0.01f + acc[DSubLevel]);
                const float semis = basePitch + 12.0f * v[P::Sub + P::SOct];
                const float inc = (float) (440.0 * std::pow (2.0, (semis - 69.0f) / 12.0) / c.sampleRate);
                const float* t = Library::get().sub()->get ((int) v[P::Sub + P::SWave], Wavetable::mipFor (inc));
                float gl, gr; panGains (v[P::Sub + P::SPan] * 0.01f, gl, gr);
                int ba, bb; busFor (v[P::Sub + P::SF1] > 0.5f, v[P::Sub + P::SF2] > 0.5f, ba, bb);
                if (kt.on && kt.use[2])
                    steer (c, 2, semis, v[P::Sub + P::SF1] > 0.5f, v[P::Sub + P::SF2] > 0.5f, serial, &subPhase, 1, n);
                for (int i = 0; i < n; ++i)
                {
                    const float s = read1 (t, subPhase) * lvl;
                    subPhase += inc; subPhase -= (float) (int) subPhase;
                    bus[ba][0][i] += s * gl; bus[ba][1][i] += s * gr;
                    if (bb >= 0) { bus[bb][0][i] += s * gl; bus[bb][1][i] += s * gr; }
                }
            }

            // noise ----------------------------------------------------------------
            if (v[P::Noise + P::NOn] > 0.5f)
                renderNoise (v, juce::jlimit (0.0f, 1.0f, v[P::Noise + P::NLevel] * 0.01f + acc[DNoiseLevel]),
                             juce::jlimit (0.0f, 1.0f, v[P::Noise + P::NColor] * 0.01f + acc[DNoiseColor]),
                             basePitch, bus, serial, n, c.sampleRate);

            // filters ----------------------------------------------------------------
            const float keyOffset = ((float) note - 60.0f);
            for (int f = 0; f < numFilters; ++f)
            {
                const int b = P::filt (f);
                const int d0 = f == 0 ? DF1Cut : DF2Cut;
                const bool on = v[b + P::FOn] > 0.5f;
                filterOn[(size_t) f] = on;
                if (! on) continue;
                const float cutN = normFromCutoff (v[b + P::FCut]) + acc[(size_t) d0] + env[1] * v[P::FEnv + f] * 0.01f;
                const float cutHz = cutoffFromNorm (cutN) * std::pow (2.0f, keyOffset * v[b + P::FKey] * 0.01f / 12.0f);
                kt.cut[(size_t) f] = cutHz; kt.cutValid = true;
                filters[(size_t) f].update ((int) v[b + P::FType], cutHz,
                                            juce::jlimit (0.0f, 1.0f, v[b + P::FRes] * 0.01f + acc[(size_t) (d0 + 1)]),
                                            juce::jlimit (0.0f, 1.0f, v[b + P::FDrive] * 0.01f + acc[(size_t) (d0 + 2)]),
                                            juce::jlimit (0.0f, 1.0f, v[b + P::FMix] * 0.01f + acc[(size_t) (d0 + 3)]), c.sampleRate);
            }

            for (int ch = 0; ch < 2; ++ch)
            {
                if (filterOn[0])
                    for (int i = 0; i < n; ++i) bus[1][ch][i] = filters[0].process (ch, bus[1][ch][i]);
                if (serial)
                    for (int i = 0; i < n; ++i) bus[2][ch][i] += bus[1][ch][i];
                if (filterOn[1])
                    for (int i = 0; i < n; ++i) bus[2][ch][i] = filters[1].process (ch, bus[2][ch][i]);
                if (! serial)
                    for (int i = 0; i < n; ++i) bus[0][ch][i] += bus[1][ch][i];
                for (int i = 0; i < n; ++i) bus[0][ch][i] += bus[2][ch][i];
            }

            // amp ------------------------------------------------------------------
            const float velGain = 1.0f - v[P::Voice + P::VelAmp] * 0.01f * (1.0f - velocity);
            const float ampMod = juce::jmax (0.0f, 1.0f + acc[DAmp]);
            const float g0 = ampStart * lastAmpMod, g1 = ampEnd * velGain * ampMod;
            const float stepG = (g1 - g0) / (float) n;
            float g = g0;
            for (int i = 0; i < n; ++i)
            {
                g += stepG;
                outL[i] += bus[0][0][i] * g;
                outR[i] += bus[0][1][i] * g;
            }
            lastAmp = ampEnd;
            lastAmpMod = velGain * ampMod;
            if (kt.on)
            {
                kt.t += dt;
                if (c.kick == nullptr || kt.t > juce::jmin (c.kickTo, c.kick->lengthSeconds() - 0.005) + 0.01) kt.on = false;
            }
            filtersFresh = false;
            if (! isActive()) isActiveBefore = false;
        }

        float polyAfter = 0.0f;
        float getPitch() const noexcept { return pitch; }
        const std::array<float, dstCount>& getMods() const noexcept { return acc; }
        float getEnv (int e) const noexcept       { return envOut[e]; }
        float getLfo (int l) const noexcept       { return lfoOut[l]; }
        float getLfoPhase (int l) const noexcept  { return lfos[(size_t) l].phase; }
        float envOut[numEnvs] {}, lfoOut[numLfos] {};

    private:
        static inline float read1 (const float* t, float ph) noexcept
        {
            const float x = ph * (float) tableSize;
            const int i = (int) x;
            const float f = x - (float) i;
            return t[i] + f * (t[i + 1] - t[i]);
        }

        static inline void panGains (float pan, float& l, float& r) noexcept
        {
            const float a = (juce::jlimit (-1.0f, 1.0f, pan) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            l = std::cos (a) * 1.41421f; r = std::sin (a) * 1.41421f;
        }

        static inline float wrap (float p) noexcept { return p - std::floor (p); }

        bool filtersFresh = false;
        struct KickTrack
        {
            bool on = false, cutValid = false;
            double t = 0.0, t0 = 0.0, adj = 0.0, hz = 0.0;
            std::array<double, 3> sysArg {};   // phase the table + filters gave the fundamental at the last block
            std::array<std::complex<double>, 3> harm {};
            std::array<bool, 3> use {}, catching {};
            std::array<float, 3> freeP {};
            std::array<float, numFilters> cut {};
            juce::uint32 id = 0;
        } kt;

        /** One control block of KICK LOCK on one path: compares the oscillator's phase with the
            phase the kick fundamental asks for at this moment and moves it a little - never a jump.
            While catching (a retriggered, sounding voice) it slides at the Glide rate; after that it
            follows the kick with a strength set by Follow x the kick weight (window, level, pitch
            match), limited to a few cents so it is heard as phase, not as pitch. */
        void steer (const Context& c, int path, float semis, bool f1, bool f2, bool serial, float* ph, int uni, int n) noexcept
        {
            const auto* ref = c.kick;
            if (ref == nullptr) { kt.on = false; return; }
            const double sr = c.sampleRate, dt = (double) n / sr;
            const double hz = 440.0 * std::pow (2.0, ((double) semis - 69.0) / 12.0);
            const float* v = c.v;

            auto resp = [&] (int f)
            {
                const int b = P::filt (f);
                if (v[b + P::FOn] < 0.5f) return std::complex<double> (1.0, 0.0);
                float cut = kt.cut[(size_t) f];
                if (! kt.cutValid)
                    cut = cutoffFromNorm (normFromCutoff (v[b + P::FCut])) * std::pow (2.0f, ((float) note - 60.0f) * v[b + P::FKey] * 0.01f / 12.0f);
                return filterResponse ((int) v[b + P::FType], cut, v[b + P::FRes] * 0.01f, v[b + P::FMix] * 0.01f, hz, sr);
            };
            std::complex<double> path2 (1.0, 0.0);
            if (f1 && serial) path2 = resp (1) * resp (0);
            else if (f1 && f2) path2 = resp (0) + resp (1);
            else if (f1) path2 = resp (0);
            else if (f2) path2 = resp (1);
            const auto sys = kt.harm[(size_t) path] * path2;
            if (std::abs (sys) < 1.0e-6) return;

            // the filters moved the fundamental's phase since the last block (Env 2 / LFO / matrix sweeping the
            // cutoff): undo exactly that on the oscillator. It cancels a wobble the filter itself made, so it is
            // not a pitch change and needs no cents limit.
            {
                const double d = std::remainder (std::arg (sys) - kt.sysArg[(size_t) path], kick::twoPi);
                kt.sysArg[(size_t) path] = std::arg (sys);
                if (d != 0.0)
                    for (int u = 0; u < uni; ++u) ph[u] = wrap (ph[u] - (float) (d / kick::twoPi));
            }

            // where the oscillator should be now (cycles)
            // kt.adj: the phase the plugin measured on its real output beyond this model (FX, warp, unison...)
            const double want = (ref->phaseAt (kt.t) + c.kickTrim - std::arg (sys) - kt.adj) / kick::twoPi;
            if (path == firstPath()) kt.hz = hz;
            const int r = (uni - 1) / 2;
            double err = std::remainder (want - (double) ph[r], 1.0);
            const double errFree = std::remainder (want - (double) kt.freeP[(size_t) path], 1.0);
            kt.freeP[(size_t) path] = wrap (kt.freeP[(size_t) path] + (float) (hz * dt));

            double delta = 0.0;
            const double w = ref->weight (kt.t, hz, c.kickFrom, c.kickTo);
            if (kt.catching[(size_t) path])
            {
                const double glide = kt.t - kt.t0 < 0.004 ? c.kickGlide : juce::jmax (0.008, c.kickGlide);   // output corrections always slide
                const double lim = glide <= 1.0e-4 ? 1.0 : 0.5 * dt / glide;   // half a cycle per Glide
                delta = juce::jlimit (-lim, lim, err);
                if (std::abs (err - delta) < 0.004) kt.catching[(size_t) path] = false;
            }
            else if (c.kickFollow > 0.0f && w > 0.0)
            {
                const double g = (1.0 - std::exp (-dt / 0.012)) * (double) c.kickFollow * juce::jmin (1.0, w * 1.6);
                const double cents = 20.0 + 100.0 * (double) c.kickFollow;   // 90 cents at the default 70 %
                const double lim = hz * dt * (std::pow (2.0, cents / 1200.0) - 1.0);
                delta = juce::jlimit (-lim, lim, err * g);
            }
            if (delta != 0.0)
                for (int u = 0; u < uni; ++u) ph[u] = wrap (ph[u] + (float) delta);
            err -= delta;

            // display trace (first reported path of the newest locked note)
            if (auto* tr = c.kickTrace)
                if (tr->owner.load (std::memory_order_relaxed) == kt.id && path == firstPath())
                {
                    const int idx = (int) ((kt.t - kt.t0) / KickTrace::step);
                    if (idx >= 0 && idx < KickTrace::n)
                    {
                        tr->locked[(size_t) idx].store ((float) (err * 360.0), std::memory_order_relaxed);
                        tr->free[(size_t) idx].store ((float) (errFree * 360.0), std::memory_order_relaxed);
                        tr->weight[(size_t) idx].store ((float) w, std::memory_order_relaxed);
                        tr->filled.store (juce::jmax (tr->filled.load (std::memory_order_relaxed), idx + 1), std::memory_order_relaxed);
                    }
                }
        }
        int firstPath() const noexcept { for (int k = 0; k < 3; ++k) if (kt.use[(size_t) k]) return k; return -1; }

        void renderOsc (const Wavetable& tbl, int o, float semis, float pos, int warpMode, float warp, float detune, float blend,
                        float width, int uni, float level, float pan, bool eco, const float* mod,
                        float* l1, float* r1, float* l2, float* r2, float* monoOut, int n, double sr) noexcept
        {
            const float fpos = pos * (float) (tbl.frames - 1);
            int f0 = (int) fpos;
            float ft = fpos - (float) f0;
            int f1 = juce::jmin (tbl.frames - 1, f0 + 1);
            if (eco) { f0 = juce::roundToInt (fpos); f1 = f0; ft = 0.0f; }

            const float syncRatio = warpMode == 1 ? 1.0f + 7.0f * warp : 1.0f;
            const float baseInc = (float) (440.0 * std::pow (2.0, (semis - 69.0f) / 12.0) / sr);
            const float maxDet = detune * detune * 1.2f;   // semitones at the outer voices

            // unison gains (normalised to keep loudness steady as voices are added)
            float gl[maxUnison], gr[maxUnison], incs[maxUnison];
            float norm = 0.0f;
            for (int u = 0; u < uni; ++u)
            {
                const float spread = uni > 1 ? 2.0f * (float) u / (float) (uni - 1) - 1.0f : 0.0f;
                const float w = std::abs (spread);
                const float gain = uni > 1 ? (1.0f - blend) * (1.0f - w) + blend * juce::jmax (w, 0.35f) : 1.0f;
                incs[u] = baseInc * std::pow (2.0f, spread * maxDet / 12.0f);
                float l, r; panGains (pan + spread * width, l, r);
                gl[u] = l * gain; gr[u] = r * gain;
                norm += gain * gain;
            }
            const float k = level / std::sqrt (juce::jmax (1.0e-4f, norm));
            const int mip = Wavetable::mipFor (baseInc * std::pow (2.0f, maxDet / 12.0f) * syncRatio);
            const float* t0 = tbl.get (f0, mip);
            const float* t1 = tbl.get (f1, mip);
            auto& ph = phases[(size_t) o];

            auto readF = [=] (float p) noexcept
            {
                const float x = p * (float) tableSize;
                const int i = (int) x;
                const float f = x - (float) i;
                const float a = t0[i] + f * (t0[i + 1] - t0[i]);
                if (ft == 0.0f) return a;
                const float b = t1[i] + f * (t1[i + 1] - t1[i]);
                return a + ft * (b - a);
            };

            const float bendExp = 1.0f + warp * 4.0f;
            const float pwmW = 1.0f - warp * 0.95f;
            const float asymC = 0.5f - warp * 0.49f;
            const float qSteps = std::pow (2.0f, 1.0f + (1.0f - warp) * 10.0f);
            const float flipAt = 1.0f - warp * 0.999f;

            for (int u = 0; u < uni; ++u)
            {
                float p = ph[(size_t) u];
                const float inc = incs[u], L = gl[u] * k, R = gr[u] * k;
                for (int i = 0; i < n; ++i)
                {
                    float s;
                    switch (warpMode)
                    {
                        case 1: s = readF (wrap (p * syncRatio)); break;
                        case 2: case 3:
                        {
                            const float q = 2.0f * p - 1.0f;
                            const float e = warpMode == 2 ? bendExp : 1.0f / bendExp;
                            s = readF (juce::jlimit (0.0f, 0.99999f, 0.5f + 0.5f * (q < 0 ? -1.0f : 1.0f) * std::pow (std::abs (q), e)));
                            break;
                        }
                        case 4: s = p < pwmW ? readF (p / pwmW) : 0.0f; break;
                        case 5: s = readF (p < asymC ? p * 0.5f / asymC : 0.5f + (p - asymC) * 0.5f / (1.0f - asymC)); break;
                        case 6: { const float m = p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p; const float a = readF (p); s = a + warp * (readF (juce::jmin (0.99999f, m)) - a); break; }
                        case 7: s = readF (std::floor (p * qSteps) / qSteps); break;
                        case 8: s = p < flipAt ? readF (p) : -readF (p); break;
                        case 9: s = readF (wrap (p + warp * 1.5f * mod[i])); break;
                        case 10: { const float a = readF (p); s = a * (1.0f - warp + warp * mod[i]); break; }
                        default: s = readF (p); break;
                    }
                    p += inc;
                    p -= (float) (int) p;
                    l1[i] += s * L; r1[i] += s * R;
                    if (l2 != nullptr) { l2[i] += s * L; r2[i] += s * R; }
                    monoOut[i] += s;
                }
                ph[(size_t) u] = p;
            }
            const float mn = 1.0f / (float) uni;
            for (int i = 0; i < n; ++i) monoOut[i] *= mn;
        }

        void renderNoise (const float* v, float level, float color, float basePitch, float (&bus)[3][2][ctrlBlock], bool serial, int n, double sr) noexcept
        {
            const int type = (int) v[P::Noise + P::NType];
            float gl, gr; panGains (v[P::Noise + P::NPan] * 0.01f, gl, gr);
            const bool f1 = v[P::Noise + P::NF1] > 0.5f, f2 = v[P::Noise + P::NF2] > 0.5f;
            const int ba = f1 ? 1 : (f2 ? 2 : 0), bb = (f1 && f2 && ! serial) ? 2 : -1;
            // color: < 0.5 darker (one-pole LP), > 0.5 brighter (one-pole HP)
            const float lpA = color < 0.5f ? 1.0f - std::exp (-juce::MathConstants<float>::twoPi * (150.0f * std::pow (100.0f, color * 2.0f)) / (float) sr) : 1.0f;
            const float hpA = color > 0.5f ? 1.0f - std::exp (-juce::MathConstants<float>::twoPi * (20.0f * std::pow (250.0f, (color - 0.5f) * 2.0f)) / (float) sr) : 0.0f;
            const float pinc = (float) (440.0 * std::pow (2.0, (basePitch - 69.0f) / 12.0) / sr);

            for (int i = 0; i < n; ++i)
                for (int ch = 0; ch < 2; ++ch)
                {
                    float w = rng.nextFloat() * 2.0f - 1.0f, s;
                    auto& st = noiseState[(size_t) ch];
                    switch (type)
                    {
                        case 1:
                            st[0] = 0.99765f * st[0] + w * 0.0990460f; st[1] = 0.96300f * st[1] + w * 0.2965164f;
                            st[2] = 0.57000f * st[2] + w * 1.0526913f; s = (st[0] + st[1] + st[2] + w * 0.1848f) * 0.25f; break;
                        case 2: st[0] = juce::jlimit (-1.0f, 1.0f, st[0] * 0.998f + w * 0.05f); s = st[0] * 2.5f; break;
                        case 3: s = rng.nextFloat() < 0.002f + 0.02f * color ? (w > 0 ? 1.0f : -1.0f) : 0.0f; break;
                        case 4:
                            if (ch == 0) { pitchedNoisePhase += pinc; if (pitchedNoisePhase >= 1.0f) { pitchedNoisePhase -= 1.0f; st[3] = w; noiseState[1][3] = rng.nextFloat() * 2.0f - 1.0f; } }
                            s = st[3]; break;
                        default: s = w; break;
                    }
                    st[4] += lpA * (s - st[4]); s = st[4];
                    st[5] += hpA * (s - st[5]); s -= st[5];
                    s *= level * (ch == 0 ? gl : gr);
                    bus[ba][ch][i] += s;
                    if (bb >= 0) bus[bb][ch][i] += s;
                }
        }

        Env amp;
        std::array<Env, numEnvs> envs;      // [0] unused (amp has its own)
        std::array<Lfo, numLfos> lfos;
        std::array<VoiceFilter, numFilters> filters;
        std::array<bool, numFilters> filterOn {};
        std::array<std::array<float, maxUnison>, numOsc> phases {}, prevPhases {};
        float prevSub = 0.0f;
        std::array<std::array<float, 6>, 2> noiseState {};
        std::array<float, dstCount> acc {};
        float other[2][ctrlBlock] {};
        juce::Random rng;
        float pitch = 60.0f, target = 60.0f, subPhase = 0.0f, pitchedNoisePhase = 0.0f, randomValue = 0.0f;
        float lastAmp = 0.0f, lastAmpMod = 1.0f;
        bool isActiveBefore = false;
    };
}
