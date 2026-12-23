#pragma once
// WaxXpert parameter table. Every parameter lives in one flat list, in the order
// of the index constants below, so the audio thread reads them by index.
#include <JuceHeader.h>
#include "XpertCommon.h"
#include <vector>

namespace wax
{
    constexpr int numOsc = 2, numFilters = 2, numEnvs = 4, numLfos = 4, numMacros = 4, numSlots = 16;

    namespace P
    {
        enum OscK  { On, Table, Pos, WarpMode, Warp, Oct, Semi, Fine, Level, Pan, Uni, Detune, Blend, Width, Phase, Rand, ToF1, ToF2, oscN };
        enum SubK  { SOn, SWave, SOct, SLevel, SPan, SF1, SF2, subN };
        enum NoiseK{ NOn, NType, NColor, NLevel, NPan, NF1, NF2, noiseN };
        enum FiltK { FOn, FType, FCut, FRes, FDrive, FKey, FMix, filtN };
        enum EnvK  { Att, Hold, Dec, Sus, Rel, ACurve, DCurve, RCurve, envN };
        enum LfoK  { LShape, LRate, LSync, LMode, LRise, LPhase, LSmooth, LUni, lfoN };
        enum MtxK  { MSrc, MVia, MAmt, MDst, mtxN };
        enum VoiceK{ Poly, Mono, Legato, Glide, GlideLegato, Bend, VelAmp, Eco, Master, voiceN };
        enum FxK
        {
            HypOn, HypRate, HypDepth, HypMix,
            DstOn, DstType, DstDrive, DstMix,
            FlgOn, FlgRate, FlgDepth, FlgFb, FlgMix,
            PhsOn, PhsRate, PhsDepth, PhsFreq, PhsFb, PhsMix,
            ChoOn, ChoRate, ChoDepth, ChoFb, ChoMix,
            DlyOn, DlySync, DlyDiv, DlyMs, DlyFb, DlyPing, DlyLoCut, DlyHiCut, DlyMix,
            CmpOn, CmpMulti, CmpDepth, CmpSpeed, CmpGain,
            RevOn, RevSize, RevDamp, RevWidth, RevMix,
            EqOn, EqLoF, EqLoG, EqMidF, EqMidG, EqMidQ, EqHiF, EqHiG,
            fxN
        };

        constexpr int osc (int o)    { return o * oscN; }
        constexpr int Sub            = 2 * oscN;
        constexpr int Noise          = Sub + subN;
        constexpr int filt (int f)   { return Noise + noiseN + f * filtN; }
        constexpr int FRoute         = Noise + noiseN + 2 * filtN;
        constexpr int env (int e)    { return FRoute + 1 + e * envN; }
        constexpr int lfo (int l)    { return FRoute + 1 + 4 * envN + l * lfoN; }
        constexpr int Macro          = FRoute + 1 + 4 * envN + 4 * lfoN;
        constexpr int slot (int s)   { return Macro + 4 + s * mtxN; }
        constexpr int Voice          = Macro + 4 + numSlots * mtxN;
        constexpr int Fx             = Voice + voiceN;
        enum ArpK  { ArpOn, ArpMode, ArpRate, ArpOct, ArpGate, ArpSwing, ArpLatch, ArpSteps, Transpose, NoteLo, NoteHi, VelCurve, arpN };
        constexpr int numSteps       = 16;
        constexpr int Arp            = Fx + fxN;
        constexpr int stepOn (int i)   { return Arp + arpN + i; }
        constexpr int stepNote (int i) { return Arp + arpN + numSteps + i; }
        constexpr int stepVel (int i)  { return Arp + arpN + 2 * numSteps + i; }
        enum KickK { KOn, KOffset, KTrim, KFrom, KLen, KGlide, KFollow, kickN };
        constexpr int Kick           = Arp + arpN + 3 * numSteps;
        enum FEnvK { F1Env, F2Env, fenvN };              // Env 2 -> cutoff shortcut (above each cutoff knob)
        constexpr int FEnv           = Kick + kickN;
        constexpr int count          = FEnv + fenvN;
    }

    //==========================================================================
    inline juce::StringArray warpNames()  { return { "Off", "Sync", "Bend +", "Bend -", "PWM", "Asym", "Mirror", "Quantize", "Flip", "FM (other)", "RM (other)" }; }
    inline juce::StringArray filterNames(){ return { "LP 12", "LP 24", "HP 12", "HP 24", "BP 12", "BP 24", "Notch", "Peak", "All-pass", "Comb +", "Comb -", "Formant", "Psy LP" }; }
    inline juce::StringArray subNames()   { return { "SIN", "TRI", "SAW", "SQR", "PLS" }; }
    inline juce::StringArray noiseNames() { return { "White", "Pink", "Brown", "Crackle", "Pitched" }; }
    inline juce::StringArray lfoShapeNames() { return { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Steps", "S&H", "Smooth Rnd", "Exp Rise", "Exp Fall", "Custom" }; }
    inline juce::StringArray lfoModeNames()  { return { "Free", "Retrig", "Envelope" }; }
    inline juce::StringArray syncNames()     { return { "Hz", "8 Bar", "4 Bar", "2 Bar", "1 Bar", "1/2", "1/2T", "1/4D", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16D", "1/16", "1/16T", "1/32", "1/64" }; }
    inline double syncBeats (int i)
    {
        static const double b[] { 0, 32, 16, 8, 4, 2, 4.0 / 3, 1.5, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.375, 0.25, 1.0 / 6, 0.125, 0.0625 };
        return b[juce::jlimit (0, 17, i)];
    }
    inline juce::StringArray arpModeNames() { return { "Up", "Down", "Up/Down", "Down/Up", "As Played", "Random", "Chord" }; }
    inline juce::String noteName (float v, int) { return juce::MidiMessage::getMidiNoteName (juce::roundToInt (v), true, true, 4); }
    inline juce::StringArray distNames()  { return { "Tube", "Soft Clip", "Hard Clip", "Diode", "Fold", "Rectify", "Bitcrush" }; }

    enum Src { SNone, SEnv1, SEnv2, SEnv3, SEnv4, SLfo1, SLfo2, SLfo3, SLfo4, SVel, SNote, SWheel, SAfter, SBend,
               SMac1, SMac2, SMac3, SMac4, SRandom, srcCount };
    inline juce::StringArray srcNames()
    {
        return { "-", "Env 1 (Amp)", "Env 2", "Env 3", "Env 4", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "Velocity", "Note",
                 "Mod Wheel", "Aftertouch", "Pitch Bend", "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Random" };
    }

    // Per-oscillator destinations repeat with this stride (A then B).
    enum OscDest { DLevel, DPan, DPitch, DPos, DWarp, DDetune, DBlend, DWidth, oscDestN };
    enum Dst
    {
        DNone,
        DOscA = 1, DOscB = DOscA + oscDestN,
        DSubLevel = DOscB + oscDestN, DNoiseLevel, DNoiseColor,
        DF1Cut, DF1Res, DF1Drive, DF1Mix, DF2Cut, DF2Res, DF2Drive, DF2Mix,
        DLfo1Rate, DLfo2Rate, DLfo3Rate, DLfo4Rate,
        DPitchAll, DAmp,
        DFxFirst, DHypMix = DFxFirst, DDstDrive, DDstMix, DFlgMix, DPhsMix, DChoMix, DDlyMix, DDlyFb, DRevMix, DRevSize, DCmpDepth, DMaster,
        dstCount
    };
    inline juce::StringArray dstNames()
    {
        juce::StringArray s { "-" };
        for (auto o : { "A", "B" })
            for (auto d : { "Level", "Pan", "Pitch", "WT Pos", "Warp", "Detune", "Blend", "Width" })
                s.add (juce::String (o) + " " + d);
        s.addArray ({ "Sub Level", "Noise Level", "Noise Color",
                      "F1 Cutoff", "F1 Reso", "F1 Drive", "F1 Mix", "F2 Cutoff", "F2 Reso", "F2 Drive", "F2 Mix",
                      "LFO 1 Rate", "LFO 2 Rate", "LFO 3 Rate", "LFO 4 Rate", "Pitch (all)", "Amp",
                      "FX Hyper Mix", "FX Dist Drive", "FX Dist Mix", "FX Flanger Mix", "FX Phaser Mix", "FX Chorus Mix",
                      "FX Delay Mix", "FX Delay Feedback", "FX Reverb Mix", "FX Reverb Size", "FX Comp Depth", "Master Volume" });
        return s;
    }

    //==========================================================================
    // Value ranges with a log feel (cutoff, LFO rate, times).
    inline juce::NormalisableRange<float> logRange (float lo, float hi)
    {
        return { lo, hi,
                 [] (float a, float b, float t) { return a * std::pow (b / a, t); },
                 [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
                 [] (float a, float b, float v) { return juce::jlimit (a, b, v); } };
    }
    inline float cutoffFromNorm (float n) { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, n)); }
    inline float normFromCutoff (float hz) { return std::log (juce::jmax (20.0f, hz) / 20.0f) / std::log (1000.0f); }

    inline juce::String secText (float v, int)
    {
        if (v < 0.01f) return juce::String (v * 1000.0f, 1) + " ms";
        if (v < 1.0f) return juce::String (juce::roundToInt (v * 1000.0f)) + " ms";
        return juce::String (v, 2) + " s";
    }
    inline float secFromText (const juce::String& t)
    {
        const float v = xpert::numberFromText (t);
        return t.containsIgnoreCase ("ms") ? v * 0.001f : v;
    }
    inline juce::String stText (float v, int)   { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " st"; }
    inline juce::String octText (float v, int)  { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " oct"; }
    inline juce::String ctText (float v, int)   { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " ct"; }
    inline juce::String intText (float v, int)  { return juce::String (juce::roundToInt (v)); }
    inline juce::String bipctText (float v, int){ return (v > 0.4f ? "+" : "") + juce::String (juce::roundToInt (v)) + " %"; }
    inline juce::String rateText (float v, int) { return juce::String (v, v < 1.0f ? 2 : (v < 10.0f ? 2 : 1)) + " Hz"; }
    inline juce::String degText (float v, int)  { return juce::String (juce::roundToInt (v)) + juce::String::fromUTF8 ("\xc2\xb0"); }
    inline juce::String panText (float v, int)
    {
        const int k = juce::roundToInt (v);
        return k == 0 ? juce::String ("C") : (k < 0 ? "L" : "R") + juce::String (std::abs (k));
    }

    //==========================================================================
    /** Builds the layout in exactly the order of the P:: indices. */
    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout (juce::StringArray& ids)
    {
        using namespace juce;
        std::vector<std::unique_ptr<RangedAudioParameter>> list;

        auto addF = [&] (const String& id, const String& name, NormalisableRange<float> r, float def,
                         std::function<String (float, int)> txt, std::function<float (const String&)> from = xpert::numberFromText)
        {
            list.push_back (xpert::floatParam (id, name, r, def, std::move (txt), std::move (from)));
        };
        auto addC = [&] (const String& id, const String& name, const StringArray& c, int def)
        {
            list.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def));
        };
        auto addB = [&] (const String& id, const String& name, bool def) { list.push_back (xpert::boolParam (id, name, def)); };
        auto pct  = [] (float def) { return std::make_pair (NormalisableRange<float> (0.0f, 100.0f, 0.1f), def); };

        juce::StringArray tables { "Wax Basic", "Pulse Width", "Harmonic Stack", "Vowel Morph", "FM Bells", "Hard Sync",
                                   "Fold Growl", "Psy Acid", "Organ Bars", "Digital Steps", "Grit", "User WAV" };

        for (int o = 0; o < numOsc; ++o)
        {
            const String p = o == 0 ? "a" : "b", n = o == 0 ? "A " : "B ";
            addB (p + "On", n + "On", o == 0);
            addC (p + "Table", n + "Wavetable", tables, o == 0 ? 0 : 5);
            addF (p + "Pos", n + "WT Pos", pct (0).first, 0.0f, xpert::pctText);
            addC (p + "WarpMode", n + "Warp Mode", warpNames(), 0);
            addF (p + "Warp", n + "Warp", pct (0).first, 0.0f, xpert::pctText);
            addF (p + "Oct", n + "Octave", NormalisableRange<float> (-4.0f, 4.0f, 1.0f), 0.0f, octText);
            addF (p + "Semi", n + "Semi", NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 0.0f, stText);
            addF (p + "Fine", n + "Fine", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, ctText);
            addF (p + "Level", n + "Level", pct (75).first, 75.0f, xpert::pctText);
            addF (p + "Pan", n + "Pan", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, panText);
            addF (p + "Uni", n + "Unison", NormalisableRange<float> (1.0f, 16.0f, 1.0f), 1.0f, intText);
            addF (p + "Detune", n + "Detune", pct (25).first, 25.0f, xpert::pctText);
            addF (p + "Blend", n + "Blend", pct (75).first, 75.0f, xpert::pctText);
            addF (p + "Width", n + "Width", pct (100).first, 100.0f, xpert::pctText);
            addF (p + "Phase", n + "Phase", NormalisableRange<float> (0.0f, 360.0f, 1.0f), 0.0f, degText);
            addF (p + "Rand", n + "Random Phase", pct (100).first, 100.0f, xpert::pctText);
            addB (p + "F1", n + "To Filter 1", true);
            addB (p + "F2", n + "To Filter 2", false);
        }

        addB ("subOn", "Sub On", false);
        addC ("subWave", "Sub Wave", subNames(), 0);
        addF ("subOct", "Sub Octave", NormalisableRange<float> (-2.0f, 1.0f, 1.0f), -1.0f, octText);
        addF ("subLevel", "Sub Level", pct (75).first, 75.0f, xpert::pctText);
        addF ("subPan", "Sub Pan", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, panText);
        addB ("subF1", "Sub To Filter 1", false);
        addB ("subF2", "Sub To Filter 2", false);

        addB ("noiseOn", "Noise On", false);
        addC ("noiseType", "Noise Type", noiseNames(), 0);
        addF ("noiseColor", "Noise Color", pct (50).first, 50.0f, xpert::pctText);
        addF ("noiseLevel", "Noise Level", pct (30).first, 30.0f, xpert::pctText);
        addF ("noisePan", "Noise Pan", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, panText);
        addB ("noiseF1", "Noise To Filter 1", true);
        addB ("noiseF2", "Noise To Filter 2", false);

        for (int f = 0; f < numFilters; ++f)
        {
            const String p = "f" + String (f + 1), n = "F" + String (f + 1) + " ";
            addB (p + "On", n + "On", f == 0);
            addC (p + "Type", n + "Type", filterNames(), f == 0 ? 1 : 2);
            addF (p + "Cut", n + "Cutoff", logRange (20.0f, 20000.0f), f == 0 ? 20000.0f : 20.0f, xpert::hzText, xpert::hzFromText);
            addF (p + "Res", n + "Resonance", pct (10).first, 10.0f, xpert::pctText);
            addF (p + "Drive", n + "Drive", pct (0).first, 0.0f, xpert::pctText);
            addF (p + "Key", n + "Key Track", pct (0).first, 0.0f, xpert::pctText);
            addF (p + "Mix", n + "Mix", pct (100).first, 100.0f, xpert::pctText);
        }
        addC ("fRoute", "Filter Routing", { "PARALLEL", "SERIAL" }, 0);

        for (int e = 0; e < numEnvs; ++e)
        {
            const String p = "e" + String (e + 1), n = "Env" + String (e + 1) + " ";
            auto times = logRange (0.0005f, 20.0f);
            addF (p + "Att", n + "Attack", times, e == 0 ? 0.0005f : 0.01f, secText, secFromText);
            addF (p + "Hold", n + "Hold", logRange (0.0005f, 10.0f), 0.0005f, secText, secFromText);
            addF (p + "Dec", n + "Decay", times, e == 0 ? 1.0f : 0.5f, secText, secFromText);
            addF (p + "Sus", n + "Sustain", pct (e == 0 ? 100 : 0).first, e == 0 ? 100.0f : 0.0f, xpert::pctText);
            addF (p + "Rel", n + "Release", times, e == 0 ? 0.05f : 0.3f, secText, secFromText);
            addF (p + "ACurve", n + "Attack Curve", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, bipctText);
            addF (p + "DCurve", n + "Decay Curve", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 50.0f, bipctText);
            addF (p + "RCurve", n + "Release Curve", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 50.0f, bipctText);
        }

        for (int l = 0; l < numLfos; ++l)
        {
            const String p = "l" + String (l + 1), n = "LFO" + String (l + 1) + " ";
            addC (p + "Shape", n + "Shape", lfoShapeNames(), 0);
            addF (p + "Rate", n + "Rate", logRange (0.01f, 40.0f), 2.0f, rateText);
            addC (p + "Sync", n + "Sync", syncNames(), 8);
            addC (p + "Mode", n + "Mode", lfoModeNames(), 1);
            addF (p + "Rise", n + "Rise", logRange (0.0005f, 10.0f), 0.0005f, secText, secFromText);
            addF (p + "Phase", n + "Phase", NormalisableRange<float> (0.0f, 360.0f, 1.0f), 0.0f, degText);
            addF (p + "Smooth", n + "Smooth", pct (0).first, 0.0f, xpert::pctText);
            addB (p + "Uni", n + "Unipolar", false);
        }

        for (int m = 0; m < numMacros; ++m)
            addF ("macro" + String (m + 1), "Macro " + String (m + 1), pct (0).first, 0.0f, xpert::pctText);

        for (int s = 0; s < numSlots; ++s)
        {
            const String p = "m" + String (s + 1), n = "Mod" + String (s + 1) + " ";
            addC (p + "Src", n + "Source", srcNames(), 0);
            addC (p + "Via", n + "Via", srcNames(), 0);
            addF (p + "Amt", n + "Amount", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, bipctText);
            addC (p + "Dst", n + "Destination", dstNames(), 0);
        }

        addF ("poly", "Polyphony", NormalisableRange<float> (1.0f, 32.0f, 1.0f), 16.0f, intText);
        addB ("mono", "Mono", false);
        addB ("legato", "Legato", false);
        addF ("glide", "Glide", logRange (0.0005f, 5.0f), 0.0005f, secText, secFromText);
        addB ("glideLegato", "Glide Legato Only", false);
        addF ("bend", "Bend Range", NormalisableRange<float> (0.0f, 24.0f, 1.0f), 2.0f, stText);
        addF ("velAmp", "Velocity To Amp", pct (50).first, 50.0f, xpert::pctText);
        addB ("eco", "Eco Mode", false);
        addF ("master", "Master", NormalisableRange<float> (-48.0f, 6.0f, 0.1f), -6.0f, xpert::dbText);

        // FX
        addB ("hypOn", "Hyper On", false);
        addF ("hypRate", "Hyper Rate", logRange (0.05f, 8.0f), 0.6f, rateText);
        addF ("hypDepth", "Hyper Depth", pct (50).first, 50.0f, xpert::pctText);
        addF ("hypMix", "Hyper Mix", pct (50).first, 50.0f, xpert::pctText);

        addB ("dstOn", "Dist On", false);
        addC ("dstType", "Dist Type", distNames(), 0);
        addF ("dstDrive", "Dist Drive", pct (30).first, 30.0f, xpert::pctText);
        addF ("dstMix", "Dist Mix", pct (100).first, 100.0f, xpert::pctText);

        addB ("flgOn", "Flanger On", false);
        addF ("flgRate", "Flanger Rate", logRange (0.02f, 10.0f), 0.25f, rateText);
        addF ("flgDepth", "Flanger Depth", pct (60).first, 60.0f, xpert::pctText);
        addF ("flgFb", "Flanger Feedback", NormalisableRange<float> (-95.0f, 95.0f, 0.1f), 50.0f, bipctText);
        addF ("flgMix", "Flanger Mix", pct (50).first, 50.0f, xpert::pctText);

        addB ("phsOn", "Phaser On", false);
        addF ("phsRate", "Phaser Rate", logRange (0.02f, 10.0f), 0.3f, rateText);
        addF ("phsDepth", "Phaser Depth", pct (70).first, 70.0f, xpert::pctText);
        addF ("phsFreq", "Phaser Freq", logRange (100.0f, 8000.0f), 800.0f, xpert::hzText, xpert::hzFromText);
        addF ("phsFb", "Phaser Feedback", NormalisableRange<float> (-95.0f, 95.0f, 0.1f), 40.0f, bipctText);
        addF ("phsMix", "Phaser Mix", pct (50).first, 50.0f, xpert::pctText);

        addB ("choOn", "Chorus On", false);
        addF ("choRate", "Chorus Rate", logRange (0.02f, 8.0f), 0.8f, rateText);
        addF ("choDepth", "Chorus Depth", pct (40).first, 40.0f, xpert::pctText);
        addF ("choFb", "Chorus Feedback", pct (10).first, 10.0f, xpert::pctText);
        addF ("choMix", "Chorus Mix", pct (40).first, 40.0f, xpert::pctText);

        addB ("dlyOn", "Delay On", false);
        addB ("dlySync", "Delay Sync", true);
        addC ("dlyDiv", "Delay Time (sync)", syncNames(), 12);
        addF ("dlyMs", "Delay Time", logRange (1.0f, 2000.0f), 330.0f, xpert::msText);
        addF ("dlyFb", "Delay Feedback", NormalisableRange<float> (0.0f, 95.0f, 0.1f), 35.0f, xpert::pctText);
        addB ("dlyPing", "Delay Ping-Pong", true);
        addF ("dlyLo", "Delay Low Cut", logRange (20.0f, 2000.0f), 150.0f, xpert::hzText, xpert::hzFromText);
        addF ("dlyHi", "Delay High Cut", logRange (1000.0f, 20000.0f), 9000.0f, xpert::hzText, xpert::hzFromText);
        addF ("dlyMix", "Delay Mix", pct (25).first, 25.0f, xpert::pctText);

        addB ("cmpOn", "Squash On", false);
        addB ("cmpMulti", "Squash Multiband", true);
        addF ("cmpDepth", "Squash Depth", pct (50).first, 50.0f, xpert::pctText);
        addF ("cmpSpeed", "Squash Speed", pct (50).first, 50.0f, xpert::pctText);
        addF ("cmpGain", "Squash Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, xpert::dbText);

        addB ("revOn", "Reverb On", false);
        addF ("revSize", "Reverb Size", pct (60).first, 60.0f, xpert::pctText);
        addF ("revDamp", "Reverb Damping", pct (50).first, 50.0f, xpert::pctText);
        addF ("revWidth", "Reverb Width", pct (100).first, 100.0f, xpert::pctText);
        addF ("revMix", "Reverb Mix", pct (20).first, 20.0f, xpert::pctText);

        addB ("eqOn", "EQ On", false);
        addF ("eqLoF", "EQ Low Freq", logRange (20.0f, 1000.0f), 100.0f, xpert::hzText, xpert::hzFromText);
        addF ("eqLoG", "EQ Low Gain", NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f, xpert::dbText);
        addF ("eqMidF", "EQ Mid Freq", logRange (100.0f, 12000.0f), 1000.0f, xpert::hzText, xpert::hzFromText);
        addF ("eqMidG", "EQ Mid Gain", NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f, xpert::dbText);
        addF ("eqMidQ", "EQ Mid Q", logRange (0.3f, 10.0f), 1.0f, [] (float v, int) { return juce::String (v, 2); });
        addF ("eqHiF", "EQ High Freq", logRange (1000.0f, 20000.0f), 8000.0f, xpert::hzText, xpert::hzFromText);
        addF ("eqHiG", "EQ High Gain", NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f, xpert::dbText);

        // MIDI / arpeggiator
        addB ("arpOn", "Arp On", false);
        addC ("arpMode", "Arp Mode", arpModeNames(), 0);
        addC ("arpRate", "Arp Rate", syncNames(), 14);
        addF ("arpOct", "Arp Octaves", NormalisableRange<float> (1.0f, 4.0f, 1.0f), 1.0f, intText);
        addF ("arpGate", "Arp Gate", NormalisableRange<float> (5.0f, 100.0f, 1.0f), 60.0f, xpert::pctText);
        addF ("arpSwing", "Arp Swing", NormalisableRange<float> (0.0f, 75.0f, 1.0f), 0.0f, xpert::pctText);
        addB ("arpLatch", "Arp Latch", false);
        addF ("arpSteps", "Arp Steps", NormalisableRange<float> (1.0f, 16.0f, 1.0f), 16.0f, intText);
        addF ("transpose", "Transpose", NormalisableRange<float> (-24.0f, 24.0f, 1.0f), 0.0f, stText);
        addF ("noteLo", "Note Low", NormalisableRange<float> (0.0f, 127.0f, 1.0f), 0.0f, noteName);
        addF ("noteHi", "Note High", NormalisableRange<float> (0.0f, 127.0f, 1.0f), 127.0f, noteName);
        addF ("velCurve", "Velocity Curve", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, bipctText);
        for (int i = 0; i < P::numSteps; ++i) addB ("st" + String (i + 1) + "On", "Step " + String (i + 1) + " On", true);
        for (int i = 0; i < P::numSteps; ++i)
            addF ("st" + String (i + 1) + "Note", "Step " + String (i + 1) + " Transpose", NormalisableRange<float> (-24.0f, 24.0f, 1.0f), 0.0f, stText);
        for (int i = 0; i < P::numSteps; ++i)
            addF ("st" + String (i + 1) + "Vel", "Step " + String (i + 1) + " Velocity", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, xpert::pctText);

        // KICK LOCK
        addB ("kickOn", "Kick Lock", false);
        addF ("kickOffset", "Kick Offset", NormalisableRange<float> (-50.0f, 50.0f, 0.1f), 0.0f, [] (float v, int) { return String (v, 1) + " ms"; });
        addF ("kickTrim", "Kick Phase Trim", NormalisableRange<float> (-180.0f, 180.0f, 1.0f), 0.0f, [] (float v, int) { return String (juce::roundToInt (v)) + juce::String::fromUTF8 ("\xc2\xb0"); });
        // the piece of the kick the bass is aligned to (ms after the hit), 0.1 ms steps
        auto msText = [] (float v, int) { return String (v, 1) + " ms"; };
        addF ("kickFrom", "Kick Window Start", NormalisableRange<float> (0.0f, 300.0f, 0.1f), 20.0f, msText);
        addF ("kickLen", "Kick Window Length", NormalisableRange<float> (10.0f, 500.0f, 0.1f, 0.6f), 200.0f, msText);
        // how the correction is applied: glide = time to slide into phase when a sounding note is
        // retriggered (no jump); follow = how hard the bass is held on the kick while the window lasts
        addF ("kickGlide", "Kick Lock Glide", NormalisableRange<float> (0.0f, 80.0f, 0.1f), 12.0f, msText);
        addF ("kickFollow", "Kick Follow", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f, xpert::pctText);
        // filter envelope shortcut: Env 2 -> cutoff, 100 % = the whole 20 Hz - 20 kHz range
        addF ("f1Env", "F1 Env 2 > Cutoff", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, bipctText);
        addF ("f2Env", "F2 Env 2 > Cutoff", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, bipctText);

        jassert ((int) list.size() == P::count);
        ids.clear();
        for (auto& p : list)
            ids.add (p->getParameterID());

        AudioProcessorValueTreeState::ParameterLayout layout;
        for (auto& p : list)
            layout.add (std::move (p));
        return layout;
    }
}
