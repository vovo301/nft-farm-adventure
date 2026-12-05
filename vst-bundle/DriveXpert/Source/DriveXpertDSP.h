#pragma once
#include "XpertCommon.h"

namespace dx
{
    namespace id
    {
        inline constexpr const char* type  = "type";     // + band number (1..4)
        inline constexpr const char* drive = "drive";
        inline constexpr const char* gate  = "gate";
        inline constexpr const char* width = "width";
        inline constexpr const char* pan   = "pan";
        inline constexpr const char* bmix  = "bmix";
        inline constexpr const char* gain  = "out";
        inline constexpr const char* oversampling = "oversampling";
        inline constexpr const char* autoGain     = "autogain";
        inline constexpr const char* mix          = "mix";
        inline constexpr const char* output       = "output";
    }

    enum Type { tape, tube, dist, amp, dec };
    inline const juce::StringArray& typeNames() { static const juce::StringArray n { "TAPE", "TUBE", "DIST", "AMP", "DEC" }; return n; }

    inline constexpr float maxDriveDb = 36.0f, gateOffDb = -80.0f;

    /** Memoryless transfer curve (unity slope at zero). Shared by the DSP and the curve display. */
    inline float shape (int type, float u) noexcept
    {
        switch (type)
        {
            case tape: return std::tanh (u);
            case tube:
            {
                constexpr float b = 0.22f;
                static const float tb = std::tanh (b), norm = 1.0f / (1.0f - tb * tb);
                return (std::tanh (u + b) - tb) * norm;     // asymmetric: even harmonics
            }
            case dist: return u / std::sqrt (std::sqrt (1.0f + u * u * u * u));   // hard knee
            case amp:
            {
                constexpr float b = 0.15f;
                static const float tb = std::tanh (b), norm = 1.0f / (1.6f * (1.0f - tb * tb));
                const float a = (std::tanh (1.6f * u + b) - tb) * norm;
                return std::tanh (1.4f * a) / 1.4f;           // two stages
            }
            default: return u;
        }
    }

    /** Bit depth of the DEC type for a drive amount (0..1). */
    inline float decBits (float driveNorm) noexcept { return 16.0f - 12.0f * driveNorm; }
    inline float quantise (float x, float bits) noexcept { const float q = std::exp2 (bits - 1.0f); return std::round (x * q) / q; }

    //==========================================================================
    /** Per-band state, running at the oversampled rate. */
    struct BandState
    {
        void prepare (double rate)
        {
            fs = rate;
            dcR = (float) (1.0 - juce::MathConstants<double>::twoPi * 10.0 / rate);
            gateAtt = coef (0.001); gateRel = coef (0.05); gateOpenC = coef (0.0005); gateCloseC = coef (0.03);
            rmsC = coef (0.3); agcC = coef (0.15);
            reset();
        }

        void reset()
        {
            gateEnv = 0.0f; gateGain = 1.0f; gateOpen = true;
            for (int c = 0; c < 2; ++c) { tapeZ[c] = dcX[c] = dcY[c] = hold[c] = 0.0f; }
            holdCount = 0; rmsIn = rmsOut = 0.0f; agc = 1.0f;
        }

        float coef (double s) const { return (float) std::exp (-1.0 / (s * fs)); }

        double fs = 88200.0;
        float dcR = 0.999f, gateAtt = 0, gateRel = 0, gateOpenC = 0, gateCloseC = 0, rmsC = 0, agcC = 0;
        float gateEnv = 0, gateGain = 1; bool gateOpen = true;
        float tapeZ[2] {}, dcX[2] {}, dcY[2] {}, hold[2] {};
        int holdCount = 0;
        float rmsIn = 0, rmsOut = 0, agc = 1;
        float lastDrive = 1, lastMix = 1;   // per-block ramps
    };

    //==========================================================================
    struct BandSetting
    {
        int type = tape;
        float drive = 0, gate = gateOffDb, width = 100, pan = 0, mix = 100, out = 0;
        bool solo = false, mute = false, bypass = false;
    };

    inline BandSetting band (int type, float drive, float width = 100, float mix = 100, float out = 0, float gate = gateOffDb)
    {
        BandSetting s;
        s.type = type; s.drive = drive; s.width = width; s.mix = mix; s.out = out; s.gate = gate;
        return s;
    }

    inline BandSetting muted() { BandSetting s; s.mute = true; return s; }

    inline xpert::FactoryPreset makePreset (const juce::String& category, const juce::String& name, std::array<float, 3> xo,
                                            std::array<BandSetting, 4> bands, float mix = 100, float output = 0,
                                            int oversampling = 1, bool autoGain = true)
    {
        xpert::FactoryPreset p { category, name, {} };
        for (int i = 0; i < 3; ++i)
            p.values.push_back ({ "xover" + juce::String (i + 1), xo[(size_t) i] });
        for (int b = 0; b < 4; ++b)
        {
            const auto& s = bands[(size_t) b];
            p.values.push_back ({ xpert::bandId (id::type, b),  (float) s.type });
            p.values.push_back ({ xpert::bandId (id::drive, b), s.drive });
            p.values.push_back ({ xpert::bandId (id::gate, b),  s.gate });
            p.values.push_back ({ xpert::bandId (id::width, b), s.width });
            p.values.push_back ({ xpert::bandId (id::pan, b),   s.pan });
            p.values.push_back ({ xpert::bandId (id::bmix, b),  s.mix });
            p.values.push_back ({ xpert::bandId (id::gain, b),  s.out });
            p.values.push_back ({ xpert::bandId ("solo", b),    s.solo ? 1.0f : 0.0f });
            p.values.push_back ({ xpert::bandId ("mute", b),    s.mute ? 1.0f : 0.0f });
            p.values.push_back ({ xpert::bandId ("bypass", b),  s.bypass ? 1.0f : 0.0f });
        }
        p.values.push_back ({ id::mix, mix });
        p.values.push_back ({ id::output, output });
        p.values.push_back ({ id::oversampling, (float) oversampling });
        p.values.push_back ({ id::autoGain, autoGain ? 1.0f : 0.0f });
        return p;
    }

    inline std::vector<xpert::FactoryPreset> factoryPresets()
    {
        const BandSetting clean;
        return {
            makePreset ("Basic", "Init", { 120, 1000, 6000 }, { clean, clean, clean, clean }),
            makePreset ("Basic", "Subtle Harmonics", { 120, 1000, 6000 }, { band (tube, 3), band (tube, 3), band (tube, 3), band (tube, 3) }, 50),

            makePreset ("Mix & Master", "Warm Tape Bus", { 120, 1000, 6000 }, { band (tape, 6), band (tape, 4), band (tape, 3), band (tape, 2) }),
            makePreset ("Mix & Master", "Tape Glue Master", { 120, 1000, 6000 }, { band (tape, 3), band (tape, 2.5f), band (tape, 2), band (tape, 1.5f) }, 80),
            makePreset ("Mix & Master", "Master Warmth", { 150, 1200, 7000 }, { band (tube, 4), band (tube, 3), band (tape, 2), band (tape, 1) }),
            makePreset ("Mix & Master", "Aggressive Mix Bus", { 120, 1000, 6000 }, { band (tape, 8, 0), band (tube, 10, 100, 100, -1), band (amp, 8, 110, 80, -1.5f, -60), band (tape, 6, 130) }, 70),

            makePreset ("Drums", "Drum Crush", { 120, 800, 5000 }, { band (tape, 10), band (dist, 16), band (dist, 14), band (tape, 8) }, 60),
            makePreset ("Drums", "Parallel Drum Smash", { 120, 1000, 6000 }, { band (dist, 24), band (dist, 24), band (dist, 24), band (dist, 20) }, 40),
            makePreset ("Drums", "Lo-Fi Beat", { 150, 1200, 5000 }, { band (tape, 8), band (dec, 12), band (dec, 18, 80), band (dec, 22, 100, 100, -4) }),
            makePreset ("Drums", "Bitcrushed Hats", { 200, 2000, 7000 }, { clean, clean, band (dec, 20), band (dec, 26) }),
            makePreset ("Drums", "Snare Grit", { 150, 1200, 6000 }, { clean, band (amp, 14), band (dist, 10), clean }),

            makePreset ("Bass", "Gritty Bass", { 100, 600, 3000 }, { band (tape, 4, 0), band (dist, 14, 0), band (amp, 16), band (tube, 6, 100, 70) }),
            makePreset ("Bass", "Fat 808", { 80, 300, 2000 }, { band (tube, 10, 0), band (tape, 12, 0), band (dist, 18, 100, 60), band (tape, 0, 100, 100, -6) }),
            makePreset ("Bass", "Mono Bass Saturate", { 150, 1000, 6000 }, { band (tape, 6, 0), clean, clean, clean }),

            makePreset ("Vocals", "Tube Vocal Glow", { 200, 2500, 8000 }, { band (tape, 2), band (tube, 6), band (tube, 5), band (tape, 3, 110) }),
            makePreset ("Vocals", "Vocal Presence Bite", { 200, 2500, 7000 }, { clean, clean, band (tube, 10), band (tape, 6) }),
            makePreset ("Vocals", "Radio Voice", { 400, 1200, 4000 }, { muted(), band (amp, 14, 0), band (dist, 12, 0), muted() }, 100, 4),

            makePreset ("Guitars & Synths", "Guitar Amp Crunch", { 150, 1000, 5000 }, { band (amp, 10), band (amp, 18), band (amp, 16), band (tape, 6, 100, 100, -3) }),
            makePreset ("Guitars & Synths", "Distorted Synth", { 150, 1000, 5000 }, { band (tube, 10), band (dist, 20), band (dist, 20), band (dist, 14, 140) }, 100, 0, 2),
            makePreset ("Guitars & Synths", "Broken Speaker", { 300, 1500, 5000 }, { muted(), band (dec, 16), band (dist, 24), muted() }),

            makePreset ("Stereo & FX", "Wide Air Exciter", { 150, 2000, 8000 }, { clean, clean, band (tube, 8, 140, 50), band (tape, 10, 160, 50) }),
            makePreset ("Stereo & FX", "Stereo Widen Highs", { 150, 2000, 7000 }, { band (tape, 0, 0), clean, band (tape, 0, 150), band (tape, 2, 180) }),
        };
    }
}
