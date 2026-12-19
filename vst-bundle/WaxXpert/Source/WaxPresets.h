#pragma once
// Factory presets (plain values; anything not listed keeps its default).
#include "XpertCommon.h"
#include "WaxParams.h"

namespace wax
{
    inline std::vector<xpert::FactoryPreset> factoryPresets()
    {
        using V = std::vector<std::pair<juce::String, float>>;
        auto slot = [] (int s, int src, int dst, float amt, int via = SNone) -> V
        {
            const juce::String p = "m" + juce::String (s);
            return { { p + "Src", (float) src }, { p + "Dst", (float) dst }, { p + "Amt", amt }, { p + "Via", (float) via } };
        };
        auto join = [] (std::initializer_list<V> parts) { V out; for (auto& p : parts) out.insert (out.end(), p.begin(), p.end()); return out; };
        const float aPitch = (float) (DOscA + DPitch), aPos = (float) (DOscA + DPos), bPos = (float) (DOscB + DPos);
        juce::ignoreUnused (aPitch);

        std::vector<xpert::FactoryPreset> p;
        p.push_back ({ "Init", "Init", {} });

        p.push_back ({ "Bass", "Psy Rolling Bass", join ({
            V { { "aTable", 0 }, { "aPos", 67 }, { "aLevel", 80 },
                { "subOn", 1 }, { "subWave", 0 }, { "subOct", -1 }, { "subLevel", 55 }, { "subF1", 0 },
                { "f1Type", 1 }, { "f1Cut", 160 }, { "f1Res", 22 }, { "f1Key", 50 },
                { "e1Att", 0.0005f }, { "e1Dec", 0.18f }, { "e1Sus", 0 }, { "e1Rel", 0.03f }, { "e1DCurve", 70 },
                { "e2Att", 0.0005f }, { "e2Dec", 0.11f }, { "e2Sus", 0 }, { "e2Rel", 0.05f }, { "e2DCurve", 75 },
                { "mono", 1 }, { "master", -4 } },
            slot (1, SEnv2, DF1Cut, 42), slot (2, SVel, DF1Cut, 10) }) });

        p.push_back ({ "Bass", "Reese Wax", join ({
            V { { "aTable", 0 }, { "aPos", 67 }, { "aUni", 4 }, { "aDetune", 32 }, { "aWidth", 40 },
                { "bOn", 1 }, { "bTable", 0 }, { "bPos", 67 }, { "bFine", 9 }, { "bUni", 4 }, { "bDetune", 28 }, { "bF1", 1 },
                { "subOn", 1 }, { "subLevel", 45 },
                { "f1Type", 1 }, { "f1Cut", 800 }, { "f1Res", 15 }, { "f1Drive", 30 },
                { "l1Shape", 0 }, { "l1Sync", 4 }, { "l1Mode", 0 }, { "mono", 1 }, { "glide", 0.04f }, { "legato", 1 } },
            slot (1, SLfo1, DF1Cut, 12), slot (2, SMac1, DF1Cut, 35) }) });

        p.push_back ({ "Bass", "Acid Squelch", join ({
            V { { "aTable", 7 }, { "aPos", 20 }, { "aLevel", 80 },
                { "f1Type", 12 }, { "f1Cut", 280 }, { "f1Res", 78 }, { "f1Drive", 45 }, { "f1Key", 40 },
                { "e2Dec", 0.16f }, { "e2Sus", 0 }, { "e2DCurve", 60 },
                { "mono", 1 }, { "legato", 1 }, { "glide", 0.06f }, { "glideLegato", 1 },
                { "dstOn", 1 }, { "dstType", 0 }, { "dstDrive", 28 }, { "dstMix", 70 },
                { "dlyOn", 1 }, { "dlyDiv", 10 }, { "dlyMix", 14 } },
            slot (1, SEnv2, DF1Cut, 48), slot (2, SVel, DF1Res, 15), slot (3, SMac1, aPos, 60) }) });

        p.push_back ({ "Drums", "Psy Kick Body", join ({
            V { { "aTable", 0 }, { "aPos", 0 }, { "aLevel", 100 }, { "aRand", 0 }, { "aF1", 0 }, { "f1On", 0 },
                { "e1Att", 0.0005f }, { "e1Dec", 0.32f }, { "e1Sus", 0 }, { "e1Rel", 0.04f }, { "e1DCurve", 40 },
                { "e2Att", 0.0005f }, { "e2Dec", 0.055f }, { "e2Sus", 0 }, { "e2DCurve", 85 },
                { "mono", 1 }, { "velAmp", 0 },
                { "dstOn", 1 }, { "dstType", 1 }, { "dstDrive", 22 } },
            slot (1, SEnv2, DPitchAll, 75) }) });

        p.push_back ({ "Lead", "Supersaw Wax Lead", join ({
            V { { "aTable", 0 }, { "aPos", 67 }, { "aUni", 9 }, { "aDetune", 36 }, { "aBlend", 82 },
                { "bOn", 1 }, { "bTable", 2 }, { "bPos", 70 }, { "bOct", 1 }, { "bUni", 5 }, { "bLevel", 40 }, { "bF1", 1 },
                { "f1Type", 0 }, { "f1Cut", 7500 }, { "f1Res", 5 },
                { "e1Att", 0.004f }, { "e1Sus", 85 }, { "e1Rel", 0.25f },
                { "glide", 0.03f },
                { "dlyOn", 1 }, { "dlyDiv", 10 }, { "dlyMix", 20 },
                { "revOn", 1 }, { "revMix", 16 }, { "revSize", 70 } },
            slot (1, SWheel, DOscA + DDetune, 40), slot (2, SMac1, DF1Cut, -30) }) });

        p.push_back ({ "Lead", "Fold Screamer", join ({
            V { { "aTable", 6 }, { "aPos", 35 }, { "aWarpMode", 2 }, { "aWarp", 30 }, { "aUni", 3 }, { "aDetune", 15 },
                { "f1Type", 4 }, { "f1Cut", 1800 }, { "f1Res", 35 }, { "f1Mix", 70 },
                { "l1Sync", 11 }, { "l1Mode", 1 }, { "l1Shape", 1 },
                { "e1Sus", 90 }, { "mono", 1 }, { "legato", 1 }, { "glide", 0.05f },
                { "dstOn", 1 }, { "dstDrive", 35 }, { "dstMix", 60 }, { "dlyOn", 1 }, { "dlyMix", 18 } },
            slot (1, SLfo1, aPos, 30), slot (2, SMac1, DOscA + DWarp, 60) }) });

        p.push_back ({ "Pluck", "Glass Pluck", join ({
            V { { "aTable", 4 }, { "aPos", 35 }, { "aUni", 2 }, { "aDetune", 12 },
                { "f1Type", 1 }, { "f1Cut", 500 }, { "f1Res", 22 }, { "f1Key", 60 },
                { "e1Dec", 0.42f }, { "e1Sus", 0 }, { "e1Rel", 0.3f },
                { "e2Dec", 0.2f }, { "e2Sus", 0 },
                { "dlyOn", 1 }, { "dlyDiv", 10 }, { "dlyFb", 40 }, { "dlyMix", 24 },
                { "revOn", 1 }, { "revMix", 24 } },
            slot (1, SEnv2, DF1Cut, 55), slot (2, SEnv2, aPos, 25) }) });

        p.push_back ({ "Pluck", "Psy Sync Pluck", join ({
            V { { "aTable", 5 }, { "aPos", 25 }, { "aLevel", 80 },
                { "f1Type", 1 }, { "f1Cut", 900 }, { "f1Res", 30 },
                { "e1Dec", 0.16f }, { "e1Sus", 0 }, { "e1Rel", 0.06f },
                { "e2Dec", 0.1f }, { "e2Sus", 0 }, { "e2DCurve", 70 },
                { "dlyOn", 1 }, { "dlyDiv", 13 }, { "dlyMix", 18 }, { "dlyPing", 1 } },
            slot (1, SEnv2, aPos, 45), slot (2, SEnv2, DF1Cut, 40), slot (3, SMac1, DF1Res, 50) }) });

        p.push_back ({ "Pad", "Warm Wax Pad", join ({
            V { { "aTable", 3 }, { "aPos", 20 }, { "aUni", 6 }, { "aDetune", 22 },
                { "bOn", 1 }, { "bTable", 0 }, { "bPos", 33 }, { "bOct", -1 }, { "bLevel", 45 }, { "bF1", 1 },
                { "f1Type", 1 }, { "f1Cut", 2400 }, { "f1Res", 10 },
                { "e1Att", 1.2f }, { "e1Dec", 2.0f }, { "e1Sus", 80 }, { "e1Rel", 2.5f },
                { "l1Rate", 0.08f }, { "l1Sync", 0 }, { "l1Mode", 0 },
                { "choOn", 1 }, { "choMix", 35 }, { "revOn", 1 }, { "revMix", 40 }, { "revSize", 85 } },
            slot (1, SLfo1, aPos, 40), slot (2, SMac1, DF1Cut, 30) }) });

        p.push_back ({ "Pad", "Organ Haze", join ({
            V { { "aTable", 8 }, { "aPos", 40 }, { "aUni", 3 }, { "aDetune", 10 },
                { "f1Cut", 5000 }, { "e1Att", 0.4f }, { "e1Sus", 90 }, { "e1Rel", 1.5f },
                { "l2Rate", 0.15f }, { "l2Sync", 0 }, { "l2Mode", 0 },
                { "hypOn", 1 }, { "hypMix", 45 }, { "revOn", 1 }, { "revMix", 35 } },
            slot (1, SLfo2, aPos, 35) }) });

        p.push_back ({ "FX", "Laser Zap", join ({
            V { { "aTable", 0 }, { "aPos", 10 }, { "aRand", 0 }, { "f1On", 0 }, { "aF1", 0 },
                { "e1Dec", 0.22f }, { "e1Sus", 0 }, { "e1Rel", 0.05f },
                { "e2Dec", 0.18f }, { "e2Sus", 0 }, { "e2DCurve", 60 },
                { "mono", 1 },
                { "dlyOn", 1 }, { "dlyDiv", 14 }, { "dlyFb", 45 }, { "dlyMix", 28 }, { "dlyPing", 1 } },
            slot (1, SEnv2, DPitchAll, 60) }) });

        p.push_back ({ "FX", "Noise Riser", join ({
            V { { "aOn", 0 }, { "noiseOn", 1 }, { "noiseLevel", 80 }, { "noiseType", 1 },
                { "f1Type", 4 }, { "f1Cut", 300 }, { "f1Res", 45 },
                { "e1Att", 0.01f }, { "e1Sus", 100 }, { "e1Rel", 1.0f },
                { "l1Shape", 8 }, { "l1Sync", 2 }, { "l1Mode", 2 }, { "l1Uni", 1 },
                { "revOn", 1 }, { "revMix", 40 }, { "dlyOn", 1 }, { "dlyMix", 20 } },
            slot (1, SLfo1, DF1Cut, 70), slot (2, SLfo1, DNoiseLevel, 0) }) });

        p.push_back ({ "Atmos", "Dark Drone", join ({
            V { { "aTable", 10 }, { "aPos", 50 }, { "aUni", 8 }, { "aDetune", 50 },
                { "bOn", 1 }, { "bTable", 9 }, { "bOct", -1 }, { "bLevel", 50 }, { "bF1", 1 },
                { "f1Type", 1 }, { "f1Cut", 450 }, { "f1Res", 40 },
                { "e1Att", 2.0f }, { "e1Sus", 100 }, { "e1Rel", 4.0f },
                { "l1Rate", 0.05f }, { "l1Sync", 0 }, { "l1Mode", 0 }, { "l1Shape", 7 },
                { "phsOn", 1 }, { "phsMix", 40 }, { "phsRate", 0.08f },
                { "revOn", 1 }, { "revMix", 50 }, { "revSize", 92 } },
            slot (1, SLfo1, DF1Cut, 18), slot (2, SLfo1, aPos, 30) }) });

        p.push_back ({ "Synth", "Gated Sequence", join ({
            V { { "aTable", 1 }, { "aPos", 40 }, { "aUni", 2 },
                { "f1Type", 1 }, { "f1Cut", 2200 }, { "f1Res", 25 },
                { "e1Sus", 100 }, { "e1Rel", 0.1f },
                { "l2Shape", 4 }, { "l2Sync", 14 }, { "l2Mode", 1 }, { "l2Uni", 1 },
                { "l3Shape", 0 }, { "l3Sync", 4 }, { "l3Mode", 0 },
                { "dlyOn", 1 }, { "dlyDiv", 13 }, { "dlyMix", 15 } },
            slot (1, SLfo2, DAmp, -100), slot (2, SLfo3, DF1Cut, 20), slot (3, SLfo3, aPos, 30) }) });

        p.push_back ({ "Synth", "Acid Stab", join ({
            V { { "aTable", 7 }, { "aPos", 55 }, { "aUni", 3 }, { "aDetune", 18 },
                { "f1Type", 1 }, { "f1Cut", 700 }, { "f1Res", 55 }, { "f1Drive", 40 },
                { "e1Dec", 0.25f }, { "e1Sus", 0 }, { "e2Dec", 0.12f }, { "e2Sus", 0 },
                { "cmpOn", 1 }, { "cmpDepth", 40 }, { "revOn", 1 }, { "revMix", 15 } },
            slot (1, SEnv2, DF1Cut, 45) }) });

        p.push_back ({ "Synth", "Vox Morph", join ({
            V { { "aTable", 3 }, { "aPos", 0 }, { "aUni", 3 }, { "aDetune", 14 },
                { "f1Type", 11 }, { "f1Cut", 400 }, { "f1Res", 50 }, { "f1Mix", 80 },
                { "e1Att", 0.02f }, { "e1Sus", 90 }, { "e1Rel", 0.3f },
                { "l1Sync", 10 }, { "l1Mode", 1 }, { "l1Shape", 7 }, { "l1Uni", 1 },
                { "dlyOn", 1 }, { "dlyMix", 15 } },
            slot (1, SLfo1, aPos, 80), slot (2, SLfo1, DF1Cut, 40) }) });

        p.push_back ({ "Synth", "Comb Metal", join ({
            V { { "aTable", 5 }, { "aPos", 50 }, { "bOn", 1 }, { "bTable", 4 }, { "bPos", 60 }, { "bF1", 0 }, { "bF2", 1 },
                { "f1Type", 9 }, { "f1Cut", 220 }, { "f1Res", 80 }, { "f1Key", 100 },
                { "f2On", 1 }, { "f2Type", 1 }, { "f2Cut", 3000 }, { "fRoute", 1 },
                { "e1Dec", 0.6f }, { "e1Sus", 20 },
                { "revOn", 1 }, { "revMix", 22 } },
            slot (1, SEnv2, bPos, 30), slot (2, SMac1, DF1Res, 20) }) });
        juce::ignoreUnused (bPos);
        return p;
    }
}
