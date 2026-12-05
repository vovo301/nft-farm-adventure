#pragma once
#include "XpertCommon.h"

namespace sx
{
    namespace id
    {
        inline constexpr const char* attack  = "attack";    // + band number (1..4)
        inline constexpr const char* length  = "length";
        inline constexpr const char* release = "release";
        inline constexpr const char* sens    = "sens";
        inline constexpr const char* gain    = "out";
        inline constexpr const char* live    = "live";
        inline constexpr const char* mix     = "mix";
        inline constexpr const char* output  = "output";
    }

    inline constexpr float lookaheadMs = 2.0f;

    //==========================================================================
    /** Transient detector + gain envelope for one band (stereo linked).

        A hit is an onset of the fast envelope over the slow one (+3.5 dB)
        above Sensitivity. From the hit, Attack gain is held for Length ms,
        then the gain glides to Release gain, which stays until the next hit
        (that is the tail / sustain of the sound). */
    class EnvelopeShaperBand
    {
    public:
        void prepare (double sampleRate)
        {
            fs = sampleRate;
            fastAttack = coef (0.0002); fastRelease = coef (0.030);
            slowAttack = coef (0.020);  slowRelease = coef (0.180);
            reset();
        }

        void reset()
        {
            envFast = envSlow = 0.0f;
            gain = stage = 1.0f;
            phase = Phase::idle;
            armed = true;
            counter = 0;
        }

        void setParameters (float attackDb, float lengthMs, float releaseDb, float sensitivityDb, bool live)
        {
            attackGain = juce::Decibels::decibelsToGain (attackDb);
            releaseGain = juce::Decibels::decibelsToGain (releaseDb);
            lengthSamples = juce::jmax (1, (int) (lengthMs * 0.001 * fs));
            threshold = juce::Decibels::decibelsToGain (sensitivityDb);
            riseCoef = coef (live ? 0.00025 : 0.0004);   // per stage (two stages)
            fallCoef = coef (fallTimeMs (lengthMs) * 0.0005);
        }

        /** Time constant of the attack-to-release glide (also drawn by the editor). */
        static float fallTimeMs (float lengthMs) { return juce::jlimit (3.0f, 60.0f, lengthMs * 0.3f); }

        inline float process (float detector) noexcept
        {
            envFast = detector > envFast ? fastAttack * envFast + (1.0f - fastAttack) * detector
                                         : fastRelease * envFast + (1.0f - fastRelease) * detector;
            envSlow = envFast > envSlow ? slowAttack * envSlow + (1.0f - slowAttack) * envFast
                                        : slowRelease * envSlow + (1.0f - slowRelease) * envFast;

            if (armed && envFast > threshold && envFast > envSlow * 1.5f)
            {
                phase = Phase::attack;
                counter = lengthSamples;
                armed = false;
                ++triggers;
            }
            else if (! armed && envFast < envSlow * 1.12f)
                armed = true;

            float target = 1.0f, c = fallCoef;
            if (phase == Phase::attack)
            {
                target = attackGain;
                c = riseCoef;
                if (--counter <= 0)
                    phase = Phase::release;
            }
            else if (phase == Phase::release)
                target = releaseGain;

            // Two cascaded one-pole stages: S-shaped transitions, no sharp corners (no spikes).
            stage = c * stage + (1.0f - c) * target;
            gain = c * gain + (1.0f - c) * stage;
            return gain;
        }

        float getGain() const noexcept     { return gain; }
        int getTriggerCount() const noexcept { return triggers; }

    private:
        enum class Phase { idle, attack, release };

        float coef (double seconds) const { return (float) std::exp (-1.0 / (juce::jmax (1.0e-6, seconds) * fs)); }

        double fs = 44100.0;
        float fastAttack = 0, fastRelease = 0, slowAttack = 0, slowRelease = 0, riseCoef = 0, fallCoef = 0;
        float envFast = 0, envSlow = 0, gain = 1, stage = 1, threshold = 0.015f, attackGain = 1, releaseGain = 1;
        int lengthSamples = 1, counter = 0, triggers = 0;
        bool armed = true;
        Phase phase = Phase::idle;
    };

    //==========================================================================
    struct BandSetting
    {
        float attack = 0.0f, length = 60.0f, release = 0.0f, sens = -36.0f, out = 0.0f;
        bool solo = false, mute = false, bypass = false;
    };

    inline xpert::FactoryPreset makePreset (const juce::String& category, const juce::String& name,
                                            std::array<float, 3> crossovers, std::array<BandSetting, 4> bands,
                                            float mix = 100.0f, float output = 0.0f, bool live = false)
    {
        xpert::FactoryPreset p { category, name, {} };
        for (int i = 0; i < 3; ++i)
            p.values.push_back ({ "xover" + juce::String (i + 1), crossovers[(size_t) i] });
        for (int b = 0; b < 4; ++b)
        {
            const auto& s = bands[(size_t) b];
            p.values.push_back ({ xpert::bandId (id::attack, b),  s.attack });
            p.values.push_back ({ xpert::bandId (id::length, b),  s.length });
            p.values.push_back ({ xpert::bandId (id::release, b), s.release });
            p.values.push_back ({ xpert::bandId (id::sens, b),    s.sens });
            p.values.push_back ({ xpert::bandId (id::gain, b),    s.out });
            p.values.push_back ({ xpert::bandId ("solo", b),      s.solo ? 1.0f : 0.0f });
            p.values.push_back ({ xpert::bandId ("mute", b),      s.mute ? 1.0f : 0.0f });
            p.values.push_back ({ xpert::bandId ("bypass", b),    s.bypass ? 1.0f : 0.0f });
        }
        p.values.push_back ({ id::mix, mix });
        p.values.push_back ({ id::output, output });
        p.values.push_back ({ id::live, live ? 1.0f : 0.0f });
        return p;
    }

    inline BandSetting band (float attack, float length, float release, float sens = -40.0f, float out = 0.0f)
    {
        BandSetting s;
        s.attack = attack; s.length = length; s.release = release; s.sens = sens; s.out = out;
        return s;
    }

    inline std::vector<xpert::FactoryPreset> factoryPresets()
    {
        const BandSetting flat;
        return {
            makePreset ("Basic", "Init", { 150, 1500, 6000 }, { flat, flat, flat, flat }),
            makePreset ("Basic", "Gentle Punch", { 150, 1500, 6000 }, { band (2, 40, 0), band (2, 35, 0), band (2, 25, 0), band (1, 20, 0) }),
            makePreset ("Basic", "Gentle Smooth", { 150, 1500, 6000 }, { band (-2, 40, 1), band (-2, 35, 1), band (-3, 25, 0), band (-3, 20, 0) }),

            makePreset ("Drums", "Punchy Kick", { 90, 400, 4000 }, { band (6, 40, -2), band (2, 30, -4), band (3, 20, 0, -45), band (0, 60, 0) }),
            makePreset ("Drums", "Snare Crack", { 180, 1200, 6000 }, { band (0, 60, -2), band (5, 25, -3, -38), band (7, 15, -2, -42), band (3, 10, 0, -45) }),
            makePreset ("Drums", "Tight Drums", { 120, 1000, 6000 }, { band (3, 30, -6), band (3, 30, -6), band (3, 25, -6), band (2, 20, -5) }),
            makePreset ("Drums", "Drum Bus Smack", { 100, 800, 5000 }, { band (4, 50, 0, -38), band (3, 35, -1, -38), band (4, 25, -1), band (2, 20, 0, -42) }, 70.0f),
            makePreset ("Drums", "Parallel Punch", { 120, 1000, 6000 }, { band (8, 40, -3, -42), band (8, 35, -3, -42), band (7, 25, -3, -42), band (5, 20, -2, -42) }, 50.0f),
            makePreset ("Drums", "Room Killer", { 200, 2000, 8000 }, { band (1, 40, -12, -45), band (1, 40, -12, -45), band (1, 35, -12, -45), band (1, 30, -10, -45) }),
            makePreset ("Drums", "More Room", { 200, 2000, 8000 }, { band (-2, 30, 8, -48), band (-2, 30, 8, -48), band (-2, 25, 7, -48), band (-1, 20, 6, -48) }, 80.0f),
            makePreset ("Drums", "Gated Tails", { 150, 1500, 6000 }, { band (0, 90, -18, -38), band (0, 80, -18, -38), band (0, 70, -16, -38), band (0, 60, -14, -38) }),
            makePreset ("Drums", "Hi-Hat Tamer", { 150, 2000, 7000 }, { flat, flat, band (-5, 15, 0), band (-7, 10, 0, -42) }),
            makePreset ("Drums", "Clap Snap", { 300, 2000, 7000 }, { flat, band (5, 15, -2), band (6, 12, -2), band (3, 10, 0, -45) }),
            makePreset ("Drums", "Loop Revive", { 120, 1000, 6000 }, { band (4, 35, -2), band (4, 35, -2), band (4, 25, -2), band (3, 20, -1) }, 75.0f),

            makePreset ("Instruments", "Bass Pluck Definition", { 80, 400, 2500 }, { flat, band (5, 30, 0), band (6, 20, -1), band (2, 15, 0, -45) }),
            makePreset ("Instruments", "808 Sustain", { 60, 250, 2000 }, { band (-2, 40, 6, -48), band (-1, 40, 4, -48), band (0, 40, 0, -48), band (-3, 20, -2) }),
            makePreset ("Instruments", "Acoustic Guitar Pick", { 200, 2000, 7000 }, { flat, band (2, 20, 0), band (4, 15, -1), band (3, 12, 0, -45) }),
            makePreset ("Instruments", "Piano Soften Attack", { 250, 1500, 5000 }, { band (-4, 25, 1, -45), band (-4, 25, 1, -45), band (-4, 20, 1, -45), band (-4, 15, 0, -45) }),
            makePreset ("Instruments", "Pluck Sharpener", { 300, 2500, 8000 }, { flat, band (4, 20, -2), band (6, 15, -3), band (4, 10, -2) }),
            makePreset ("Instruments", "Pad Swell", { 200, 2000, 8000 }, { band (-10, 150, 3, -50), band (-10, 150, 3, -50), band (-10, 120, 3, -50), band (-8, 100, 2, -50) }),

            makePreset ("Mix & Master", "Master Glue Punch", { 120, 1000, 6000 }, { band (2, 50, 0, -30), band (2, 45, 0, -30), band (2, 35, 0, -30), band (1, 25, 0, -30) }, 60.0f, -0.5f),
            makePreset ("Mix & Master", "Smooth Mix Bus", { 120, 1000, 6000 }, { band (-2, 40, 1, -36), band (-2, 40, 1, -36), band (-2, 30, 1, -36), band (-3, 25, 0, -36) }, 70.0f),
            makePreset ("Mix & Master", "Vocal Plosive Tamer", { 150, 1000, 6000 }, { band (-8, 40, -2, -36), flat, flat, flat }),
            makePreset ("Mix & Master", "Dialogue Room Reduce", { 250, 2500, 7000 }, { band (0, 40, -8, -45), band (0, 40, -6, -45), band (0, 40, -6, -45), band (0, 40, -4, -45) }),
            makePreset ("Mix & Master", "Live Transient Boost", { 120, 1000, 6000 }, { band (4, 30, 0), band (4, 25, 0), band (4, 20, 0), band (3, 15, 0) }, 100.0f, 0.0f, true),
        };
    }
}
