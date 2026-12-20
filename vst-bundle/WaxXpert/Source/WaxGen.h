#pragma once
// WaxXpert generators, both fully offline:
//   * Prompt engine: a short description ("laser", "organic strings", "dark evolving pad")
//     is read for sound types and descriptors and turned into a patch.
//   * Voice engine: text is turned into phonemes and each phoneme into a formant
//     spectrum, giving a wavetable that "speaks" as WT Pos moves from 0 to 100 %.
#include <JuceHeader.h>
#include <functional>
#include <map>
#include "WaxParams.h"
#include "WaxTables.h"
#include "XpertCommon.h"

namespace wax::gen
{
    /** Lower case without accents, so Portuguese and English prompts read the same. */
    inline juce::String fold (juce::String s)
    {
        s = s.toLowerCase();
        static const char* m[][2] { { "\xc3\xa1", "a" }, { "\xc3\xa0", "a" }, { "\xc3\xa2", "a" }, { "\xc3\xa3", "a" }, { "\xc3\xa4", "a" },
                                    { "\xc3\xa9", "e" }, { "\xc3\xaa", "e" }, { "\xc3\xa8", "e" }, { "\xc3\xab", "e" },
                                    { "\xc3\xad", "i" }, { "\xc3\xae", "i" }, { "\xc3\xaf", "i" },
                                    { "\xc3\xb3", "o" }, { "\xc3\xb4", "o" }, { "\xc3\xb5", "o" }, { "\xc3\xb6", "o" },
                                    { "\xc3\xba", "u" }, { "\xc3\xbb", "u" }, { "\xc3\xbc", "u" }, { "\xc3\xa7", "s" }, { "\xc3\xb1", "nh" } };
        for (auto& p : m) s = s.replace (juce::String::fromUTF8 (p[0]), p[1]);
        return s;
    }

    //==========================================================================
    //  PROMPT ENGINE
    //==========================================================================
    struct Patch
    {
        std::map<juce::String, float> v;
        int slots = 0;
        void set (const juce::String& id, float x) { v[id] = x; }
        float get (const juce::String& id, float def) const { auto it = v.find (id); return it == v.end() ? def : it->second; }
        void mul (const juce::String& id, float def, float k, float lo, float hi) { set (id, juce::jlimit (lo, hi, get (id, def) * k)); }
        void mod (int src, int dst, float amt, int via = SNone)
        {
            if (slots >= numSlots) return;
            const juce::String p = "m" + juce::String (++slots);
            set (p + "Src", (float) src); set (p + "Dst", (float) dst); set (p + "Amt", amt); set (p + "Via", (float) via);
        }
        void env (int e, float a, float d, float s, float r, float dc = 50.0f, float ac = 0.0f)
        {
            const juce::String p = "e" + juce::String (e);
            set (p + "Att", a); set (p + "Dec", d); set (p + "Sus", s); set (p + "Rel", r); set (p + "DCurve", dc); set (p + "ACurve", ac);
        }
        /** sync < 0: free rate in Hz; otherwise a syncNames() index. */
        void lfo (int l, int shape, float hz, int sync = -1, int mode = 1, float rise = 0.0005f)
        {
            const juce::String p = "l" + juce::String (l);
            set (p + "Shape", (float) shape); set (p + "Rate", hz); set (p + "Sync", sync < 0 ? 0.0f : (float) sync);
            set (p + "Mode", (float) mode); set (p + "Rise", rise);
        }
    };

    struct PromptResult
    {
        xpert::FactoryPreset preset;
        juce::String sound;          // the sound type that was recognised
        juce::StringArray tags;      // the descriptors that were applied
    };

    class Prompt
    {
    public:
        /** Words are matched whole; a pattern ending in '*' matches any word that starts with it;
            a pattern with a space is looked for as a phrase. */
        static bool has (const juce::StringArray& words, const juce::String& text, std::initializer_list<const char*> pats)
        {
            for (auto* pc : pats)
            {
                const juce::String pat (pc);
                if (pat.containsChar (' ')) { if (text.contains (pat)) return true; continue; }
                const bool prefix = pat.endsWithChar ('*');
                const auto stem = prefix ? pat.dropLastCharacters (1) : pat;
                for (auto& w : words)
                    if (prefix ? w.startsWith (stem) : w == stem) return true;
            }
            return false;
        }

        static PromptResult build (const juce::String& prompt, int variation)
        {
            const auto text = " " + fold (prompt).trim() + " ";
            juce::StringArray words;
            words.addTokens (text, " ,.;:!?-_/()\"'+&", "");
            words.removeEmptyStrings();

            Patch p;
            PromptResult res;
            base (p);

            const auto H = [&] (std::initializer_list<const char*> pats) { return has (words, text, pats); };
            juce::Random rng ((juce::int64) (text.hashCode64() + variation * 7919));
            const float aPitch = (float) (DOscA + DPitch), bPitch = (float) (DOscB + DPitch);
            const int aPos = DOscA + DPos, bPos = DOscB + DPos;

            // ---- sound type (first match wins: the specific ones come first) ----
            struct Kind { const char* name; std::initializer_list<const char*> keys; std::function<void()> make; };
            const std::vector<Kind> kinds {
                { "Laser", { "laser*", "lazer*", "zap*", "pew", "raio*", "blaster*", "disparo*", "tiro*", "scifi", "sci" }, [&] {
                    p.set ("aTable", 4); p.set ("aPos", 60);
                    p.set ("bOn", 1); p.set ("bTable", 5); p.set ("bPos", 40); p.set ("bLevel", 45); p.set ("bF1", 1);
                    p.set ("f1Type", 0); p.set ("f1Cut", 9000); p.set ("f1Res", 35);
                    p.env (1, 0.0005f, 0.35f, 0, 0.12f, 60); p.env (2, 0.0005f, 0.22f, 0, 0.1f, 70);
                    p.mod (SEnv2, DPitchAll, 62); p.mod (SEnv2, aPos, 40);
                    p.set ("dlyOn", 1); p.set ("dlyDiv", 14); p.set ("dlyFb", 40); p.set ("dlyMix", 22);
                    p.set ("revOn", 1); p.set ("revMix", 14); p.set ("velAmp", 30);
                } },
                { "Kick", { "kick*", "bumbo", "bombo", "bass drum" }, [&] {
                    p.set ("aPos", 0); p.set ("aLevel", 100); p.set ("aRand", 0); p.set ("aF1", 0); p.set ("f1On", 0);
                    p.env (1, 0.0005f, 0.32f, 0, 0.04f, 40); p.env (2, 0.0005f, 0.055f, 0, 0.05f, 85);
                    p.mod (SEnv2, DPitchAll, 75); p.set ("mono", 1); p.set ("velAmp", 0);
                    p.set ("dstOn", 1); p.set ("dstType", 1); p.set ("dstDrive", 22);
                } },
                { "Snare", { "snare*", "caixa*", "clap*", "palma*" }, [&] {
                    p.set ("aPos", 33); p.set ("aLevel", 50); p.set ("aRand", 0);
                    p.set ("noiseOn", 1); p.set ("noiseType", 0); p.set ("noiseLevel", 70); p.set ("noiseF1", 1);
                    p.set ("f1Type", 4); p.set ("f1Cut", 1800); p.set ("f1Res", 10);
                    p.env (1, 0.0005f, 0.18f, 0, 0.1f, 70); p.env (2, 0.0005f, 0.05f, 0, 0.05f, 80);
                    p.mod (SEnv2, DPitchAll, 40); p.set ("dstOn", 1); p.set ("dstType", 1); p.set ("dstDrive", 20);
                    p.set ("revOn", 1); p.set ("revMix", 15); p.set ("revSize", 40);
                } },
                { "Hi-hat", { "hat*", "hihat*", "chimbal*", "prato*", "cymbal*", "shaker*", "hi hat" }, [&] {
                    p.set ("aOn", 0); p.set ("noiseOn", 1); p.set ("noiseType", 0); p.set ("noiseLevel", 90); p.set ("noiseF1", 1);
                    p.set ("f1Type", 3); p.set ("f1Cut", 7000); p.set ("f1Res", 12);
                    const bool open = H ({ "open", "aberto*", "abert*" });
                    p.env (1, 0.0005f, open ? 0.38f : 0.06f, 0, open ? 0.2f : 0.05f, 80);
                } },
                { "Riser", { "riser*", "rise", "subida*", "build*", "sweep*", "uplift*", "whoosh*", "transic*", "swoosh*" }, [&] {
                    p.set ("aTable", 5); p.set ("aPos", 10); p.set ("aUni", 7); p.set ("aDetune", 30);
                    p.set ("noiseOn", 1); p.set ("noiseType", 0); p.set ("noiseLevel", 60); p.set ("noiseF1", 1);
                    p.set ("f1Type", 1); p.set ("f1Cut", 300); p.set ("f1Res", 30);
                    p.env (1, 0.5f, 1, 100, 1.0f); p.env (2, 4.0f, 1, 100, 1.0f, 50, 30);
                    p.mod (SEnv2, DF1Cut, 60); p.mod (SEnv2, aPitch, 25); p.mod (SEnv2, aPos, 80);
                    p.set ("revOn", 1); p.set ("revMix", 35); p.set ("revSize", 80);
                    p.set ("dlyOn", 1); p.set ("dlyDiv", 11); p.set ("dlyMix", 20); p.set ("hypOn", 1); p.set ("hypMix", 40);
                } },
                { "Impact", { "impact*", "boom*", "explos*", "hit", "drop", "downlifter*", "queda*", "trovao*", "thunder*", "impacto*", "estrondo*" }, [&] {
                    p.set ("aPos", 0); p.set ("aLevel", 90); p.set ("aRand", 0);
                    p.set ("noiseOn", 1); p.set ("noiseType", 2); p.set ("noiseLevel", 50); p.set ("noiseF1", 1);
                    p.set ("f1Cut", 2500);
                    p.env (1, 0.0005f, 2.5f, 0, 1.0f, 55); p.env (2, 0.0005f, 1.8f, 0, 1.0f, 70);
                    p.mod (SEnv2, DPitchAll, 50);
                    p.set ("revOn", 1); p.set ("revSize", 90); p.set ("revMix", 35); p.set ("dstOn", 1); p.set ("dstDrive", 25);
                } },
                { "Siren", { "siren*", "sirene*", "alarm*", "alarme*", "police*", "policia*", "ambulanc*" }, [&] {
                    p.set ("aPos", 50); p.set ("mono", 1); p.env (1, 0.01f, 1, 100, 0.2f);
                    p.lfo (1, 1, 0.6f, -1, 0); p.mod (SLfo1, DPitchAll, 14);
                    p.set ("f1Cut", 6000); p.set ("dstOn", 1); p.set ("dstDrive", 25);
                } },
                { "Water", { "agua*", "water*", "bolha*", "bubble*", "gota*", "drip*", "droplet*", "liquid*", "liquido*" }, [&] {
                    p.set ("aPos", 0); p.set ("aRand", 0); p.set ("f1On", 0);
                    p.env (1, 0.0005f, 0.12f, 0, 0.05f, 70); p.env (2, 0.0005f, 0.08f, 0, 0.05f, 60);
                    p.mod (SEnv2, DPitchAll, -25); p.mod (SRandom, DPitchAll, 6);
                    p.set ("revOn", 1); p.set ("revMix", 30); p.set ("dlyOn", 1); p.set ("dlyDiv", 14); p.set ("dlyMix", 15);
                } },
                { "Wind / Ocean", { "vento*", "wind*", "ocean*", "mar", "ondas", "chuva*", "rain*", "tempest*", "storm*", "brisa*", "breeze*" }, [&] {
                    p.set ("aOn", 0); p.set ("noiseOn", 1); p.set ("noiseType", 1); p.set ("noiseLevel", 80); p.set ("noiseF1", 1);
                    p.set ("f1Type", 4); p.set ("f1Cut", 900); p.set ("f1Res", 30);
                    p.env (1, 1.5f, 1, 100, 2.0f);
                    const bool ocean = H ({ "ocean*", "mar", "ondas" });
                    p.lfo (1, 7, ocean ? 0.08f : 0.15f, -1, 0); p.mod (SLfo1, DF1Cut, 30);
                    p.lfo (2, 0, ocean ? 0.1f : 0.05f, -1, 0); if (ocean) p.mod (SLfo2, DAmp, -40);
                    p.set ("revOn", 1); p.set ("revSize", 70); p.set ("revMix", 40);
                } },
                { "Robot", { "robo*", "robot*", "cyborg*", "maquina*", "machine*", "glitch*", "computador*" }, [&] {
                    p.set ("aTable", 9); p.set ("aPos", 50); p.set ("aWarpMode", 7); p.set ("aWarp", 40);
                    p.lfo (1, 6, 2, 14, 0); p.mod (SLfo1, aPos, 50); p.mod (SLfo1, DF1Cut, 25);
                    p.set ("f1Cut", 3000); p.set ("f1Res", 40);
                    p.set ("dstOn", 1); p.set ("dstType", 6); p.set ("dstDrive", 40); p.set ("dstMix", 60);
                } },
                { "Space / Alien", { "alien*", "ufo", "ovni*", "espacia*", "space*", "cosmic*", "cosmo*", "galax*", "et" }, [&] {
                    p.set ("aTable", 4); p.set ("aPos", 70); p.set ("bOn", 1); p.set ("bTable", 3); p.set ("bLevel", 40); p.set ("bF1", 1);
                    p.lfo (1, 7, 3.0f, -1, 0); p.mod (SLfo1, DPitchAll, 5); p.mod (SLfo1, aPos, 30);
                    p.lfo (2, 0, 0.2f, -1, 0); p.mod (SLfo2, bPos, 60);
                    p.env (1, 0.3f, 1, 100, 1.6f);
                    p.set ("revOn", 1); p.set ("revSize", 85); p.set ("revMix", 45); p.set ("dlyOn", 1); p.set ("dlyMix", 25); p.set ("phsOn", 1);
                } },
                { "Strings", { "corda*", "string*", "violin*", "violino*", "viola*", "cello*", "violoncel*", "orquest*", "orchestr*", "arco*", "ensemble*" }, [&] {
                    p.set ("aPos", 67); p.set ("aUni", 5); p.set ("aDetune", 18); p.set ("aBlend", 60); p.set ("aWidth", 70);
                    p.set ("bOn", 1); p.set ("bTable", 1); p.set ("bPos", 30); p.set ("bFine", 7); p.set ("bUni", 3); p.set ("bDetune", 15); p.set ("bLevel", 50); p.set ("bF1", 1);
                    p.set ("f1Cut", 3200); p.set ("f1Res", 8); p.set ("f1Key", 40);
                    p.env (1, 0.28f, 0.8f, 85, 0.7f, 50, -20); p.env (2, 0.4f, 1.2f, 40, 0.8f);
                    p.mod (SEnv2, DF1Cut, 18); p.mod (SWheel, DF1Cut, 25);
                    p.lfo (1, 0, 5.4f, -1, 1, 0.5f); p.mod (SLfo1, aPitch, 0.3f); p.mod (SLfo1, bPitch, 0.3f);
                    p.set ("choOn", 1); p.set ("choMix", 30); p.set ("revOn", 1); p.set ("revSize", 70); p.set ("revMix", 25); p.set ("velAmp", 60);
                } },
                { "Choir", { "coro*", "choir*", "vocal*", "voz", "vozes", "voice*", "aah*", "ooh*", "angel*", "anjo*", "canto*" }, [&] {
                    p.set ("aTable", 3); p.set ("aPos", 20); p.set ("aUni", 6); p.set ("aDetune", 15);
                    p.set ("bOn", 1); p.set ("bTable", 3); p.set ("bPos", 60); p.set ("bLevel", 40); p.set ("bF1", 1);
                    p.lfo (2, 0, 0.2f, -1, 0); p.mod (SLfo2, aPos, 30);
                    p.env (1, 0.4f, 1, 90, 1.2f); p.set ("f1Cut", 5000);
                    p.set ("choOn", 1); p.set ("choMix", 35); p.set ("revOn", 1); p.set ("revSize", 85); p.set ("revMix", 35);
                } },
                { "Pad", { "pad*", "atmosf*", "ambien*", "textur*", "drone*", "cama*", "nuvem*", "cloud*", "dream*", "sonho*", "etereo*", "ethereal*" }, [&] {
                    p.set ("aTable", 2); p.set ("aPos", 45); p.set ("aUni", 7); p.set ("aDetune", 25);
                    p.set ("bOn", 1); p.set ("bTable", 3); p.set ("bPos", 30); p.set ("bLevel", 45); p.set ("bF1", 1);
                    p.env (1, 1.2f, 2, 90, 2.5f); p.set ("f1Cut", 2500);
                    p.lfo (2, 0, 0.15f, -1, 0); p.mod (SLfo2, aPos, 25); p.mod (SLfo2, DF1Cut, 8);
                    p.set ("choOn", 1); p.set ("revOn", 1); p.set ("revSize", 85); p.set ("revMix", 40); p.set ("dlyOn", 1); p.set ("dlyMix", 12);
                } },
                { "Wobble Bass", { "wobble*", "dubstep*", "growl*", "brostep*", "wub*", "riddim*" }, [&] {
                    p.set ("aTable", 6); p.set ("aPos", 40); p.set ("bOn", 1); p.set ("bTable", 7); p.set ("bPos", 50); p.set ("bF1", 1);
                    p.set ("subOn", 1); p.set ("subLevel", 55);
                    p.set ("f1Type", 12); p.set ("f1Cut", 300); p.set ("f1Res", 45); p.set ("f1Drive", 40);
                    p.lfo (1, 0, 2, 11, 1); p.mod (SLfo1, DF1Cut, 45); p.mod (SLfo1, aPos, 40);
                    p.set ("dstOn", 1); p.set ("dstDrive", 40); p.set ("cmpOn", 1); p.set ("mono", 1);
                } },
                { "Bass", { "bass*", "baixo*", "sub", "808*", "reese*", "baixa*" }, [&] {
                    p.set ("aPos", 67); p.set ("subOn", 1); p.set ("subLevel", 60);
                    p.set ("f1Cut", 400); p.set ("f1Res", 20); p.set ("f1Key", 40);
                    p.env (1, 0.0005f, 0.4f, 70, 0.06f); p.env (2, 0.0005f, 0.2f, 10, 0.08f, 65);
                    p.mod (SEnv2, DF1Cut, 35); p.set ("mono", 1); p.set ("glide", 0.03f);
                    if (H ({ "reese*" })) { p.set ("aUni", 4); p.set ("aDetune", 32); p.set ("bOn", 1); p.set ("bPos", 67); p.set ("bFine", 9); p.set ("bF1", 1); }
                    if (H ({ "808*" }))  { p.set ("aPos", 0); p.env (1, 0.0005f, 1.4f, 0, 0.3f, 45); p.mod (SEnv2, DPitchAll, 20); p.set ("dstOn", 1); p.set ("dstDrive", 30); }
                } },
                { "Pluck", { "pluck*", "pizz*", "dedilh*", "harp*", "harpa*", "guitar*", "violao*", "kalimba*", "marimba*", "staccato*", "beliscad*" }, [&] {
                    p.set ("aPos", H ({ "marimba*", "kalimba*" }) ? 15.0f : 67.0f); p.set ("aUni", 3); p.set ("aDetune", 12);
                    p.env (1, 0.0005f, 0.45f, 0, 0.35f, 65); p.env (2, 0.0005f, 0.18f, 0, 0.2f, 70);
                    p.mod (SEnv2, DF1Cut, 55); p.mod (SVel, DF1Cut, 15);
                    p.set ("f1Cut", 600); p.set ("f1Res", 15); p.set ("f1Key", 50);
                    p.set ("dlyOn", 1); p.set ("dlyDiv", 10); p.set ("dlyMix", 18); p.set ("revOn", 1); p.set ("revMix", 18);
                } },
                { "Bell", { "bell*", "sino*", "chime*", "glock*", "sinet*", "celest*", "music box", "caixinha*" }, [&] {
                    p.set ("aTable", 4); p.set ("aPos", 55); p.set ("bOn", 1); p.set ("bTable", 4); p.set ("bOct", 1); p.set ("bPos", 80); p.set ("bLevel", 35); p.set ("bF1", 1);
                    p.env (1, 0.0005f, 2.2f, 0, 1.5f, 60); p.env (2, 0.0005f, 0.8f, 0, 0.5f);
                    p.mod (SEnv2, aPos, -40); p.set ("f1Cut", 12000);
                    p.set ("revOn", 1); p.set ("revMix", 35); p.set ("revSize", 70);
                } },
                { "Keys", { "piano*", "keys", "tecla*", "rhodes*", "epiano*", "wurli*", "teclado*" }, [&] {
                    p.set ("aTable", 2); p.set ("aPos", 25); p.set ("bOn", 1); p.set ("bTable", 4); p.set ("bPos", 20); p.set ("bLevel", 30); p.set ("bF1", 1);
                    p.env (1, 0.001f, 1.6f, 25, 0.4f, 60); p.env (2, 0.0005f, 0.6f, 0, 0.3f);
                    p.mod (SEnv2, DF1Cut, 30); p.mod (SVel, DF1Cut, 25); p.set ("f1Cut", 1800);
                    p.set ("choOn", 1); p.set ("choMix", 20); p.set ("velAmp", 75);
                } },
                { "Organ", { "organ", "orgao*", "hammond*", "igreja*", "church*" }, [&] {
                    p.set ("aTable", 8); p.set ("aPos", 30); p.env (1, 0.005f, 0.1f, 100, 0.08f);
                    p.lfo (1, 0, 6.5f, -1, 0); p.mod (SLfo1, aPitch, 0.15f); p.mod (SLfo1, DOscA + DPan, 25);
                    p.set ("f1Cut", 9000); p.set ("dstOn", 1); p.set ("dstDrive", 15); p.set ("dstMix", 40); p.set ("choOn", 1); p.set ("velAmp", 10);
                } },
                { "Brass", { "brass*", "metais", "trompete*", "trumpet*", "horn*", "trombone*", "sax*", "sopro*", "fanfarra*" }, [&] {
                    p.set ("aPos", 67); p.set ("aUni", 2); p.set ("aDetune", 10);
                    p.env (1, 0.05f, 0.3f, 85, 0.2f); p.env (2, 0.08f, 0.4f, 45, 0.3f);
                    p.mod (SEnv2, DF1Cut, 40); p.mod (SVel, DF1Cut, 20); p.set ("f1Cut", 900); p.set ("f1Res", 10);
                    p.lfo (1, 0, 5.0f, -1, 1, 0.6f); p.mod (SLfo1, aPitch, 0.2f);
                } },
                { "Flute", { "flaut*", "flute*", "assobio*", "whistle*", "ocarina*", "pifano*" }, [&] {
                    p.set ("aPos", 10); p.set ("noiseOn", 1); p.set ("noiseType", 1); p.set ("noiseLevel", 18); p.set ("noiseColor", 70); p.set ("noiseF1", 1);
                    p.set ("f1Type", 0); p.set ("f1Cut", 3000); p.env (1, 0.09f, 0.5f, 90, 0.25f);
                    p.lfo (1, 0, 5.2f, -1, 1, 0.4f); p.mod (SLfo1, aPitch, 0.25f);
                    p.set ("revOn", 1); p.set ("revMix", 30);
                } },
                { "Lead", { "lead*", "solo*", "supersaw*", "trance*", "melod*", "hook*" }, [&] {
                    p.set ("aPos", 67); p.set ("aUni", 7); p.set ("aDetune", 30); p.set ("aBlend", 75);
                    p.set ("bOn", 1); p.set ("bPos", 67); p.set ("bOct", 1); p.set ("bLevel", 35); p.set ("bF1", 1);
                    p.set ("f1Cut", 6000); p.set ("f1Res", 10); p.env (1, 0.005f, 0.3f, 80, 0.25f);
                    p.set ("glide", 0.04f); p.lfo (1, 0, 5.5f, -1, 1, 0.4f); p.mod (SLfo1, aPitch, 0.2f);
                    p.set ("dlyOn", 1); p.set ("dlyDiv", 10); p.set ("dlyMix", 18); p.set ("revOn", 1); p.set ("revMix", 18);
                } },
            };

            bool found = false;
            for (auto& k : kinds)
                if (has (words, text, k.keys)) { k.make(); res.sound = k.name; found = true; break; }
            if (! found)
            {
                // unknown sound: pick a playable starting point from the words themselves
                static const int tables[] { 0, 2, 3, 4, 5, 7, 8 };
                p.set ("aTable", (float) tables[(size_t) ((juce::uint64) text.hashCode64() % 7)]);
                p.set ("aPos", 20.0f + rng.nextFloat() * 60.0f); p.set ("aUni", 3); p.set ("aDetune", 18);
                p.set ("f1Cut", 4000); p.env (1, 0.01f, 0.6f, 70, 0.4f);
                p.set ("revOn", 1); p.set ("revMix", 20);
                res.sound = "Synth";
            }

            // ---- descriptors ----
            auto tag = [&] (const char* t) { res.tags.add (t); };
            if (H ({ "bright*", "brilhant*", "claro", "clara", "aereo*", "airy", "agud*" }))
                { tag ("bright"); p.mul ("f1Cut", 20000, 2.5f, 20, 20000); p.set ("eqOn", 1); p.set ("eqHiG", 4); }
            if (H ({ "dark*", "escur*", "sombri*", "abafad*", "muffled", "fechad*", "sinistr*" }))
                { tag ("dark"); p.mul ("f1Cut", 20000, 0.35f, 120, 20000); p.set ("eqOn", 1); p.set ("eqHiG", -4); }
            if (H ({ "warm*", "quent*", "analog*", "vintage", "fat", "gordo*" }))
                { tag ("warm"); p.set ("dstOn", 1); p.set ("dstType", 0); p.set ("dstDrive", juce::jmax (15.0f, p.get ("dstDrive", 0))); p.set ("dstMix", 50);
                  p.mul ("f1Cut", 20000, 0.7f, 120, 20000); p.lfo (4, 7, 0.4f, -1, 0); p.mod (SLfo4, DPitchAll, 0.1f); }
            if (H ({ "organic*", "organico*", "natural*", "acustic*", "acoustic*", "real", "realista*", "vivo" }))
                { tag ("organic"); p.set ("noiseOn", 1); p.set ("noiseType", 1); p.set ("noiseLevel", juce::jmax (12.0f, p.get ("noiseLevel", 0))); p.set ("noiseF1", 1);
                  p.set ("aRand", 100); p.set ("velAmp", 70); p.lfo (3, 7, 0.7f, -1, 0); p.mod (SLfo3, DPitchAll, 0.08f); p.mod (SLfo3, DF1Cut, 4); }
            if (H ({ "wide", "larg*", "estereo*", "stereo*", "amplo*", "aberto" }))
                { tag ("wide"); p.set ("aWidth", 100); p.set ("aUni", juce::jmax (3.0f, p.get ("aUni", 1)));
                  p.set ("choOn", 1); p.set ("choMix", 35); p.set ("revWidth", 100); p.set ("hypOn", 1); p.set ("hypMix", 30); }
            if (H ({ "mono", "monofonic*" })) { tag ("mono"); p.set ("mono", 1); }
            if (H ({ "short", "curt*", "seco", "seca", "tight", "punch*" }))
                { tag ("short"); p.mul ("e1Dec", 1, 0.4f, 0.01f, 20); p.mul ("e1Sus", 100, 0.3f, 0, 100); p.mul ("e1Rel", 0.05f, 0.4f, 0.005f, 20); }
            if (H ({ "long", "long*", "longo*", "sustain*", "sustentad*", "infinit*" }))
                { tag ("long"); p.mul ("e1Rel", 0.05f, 2.5f, 0.05f, 20); p.mul ("e1Dec", 1, 2.0f, 0.05f, 20); }
            if (H ({ "slow", "lent*", "devagar", "suave entrada", "swell*" }))
                { tag ("slow"); p.set ("e1Att", juce::jmax (0.5f, p.get ("e1Att", 0.0005f) * 2.0f)); p.mul ("l1Rate", 2, 0.5f, 0.01f, 40); p.mul ("l2Rate", 2, 0.5f, 0.01f, 40); }
            if (H ({ "fast", "rapid*", "veloz*", "quick" }))
                { tag ("fast"); p.mul ("l1Rate", 2, 2.0f, 0.01f, 40); p.mul ("l2Rate", 2, 2.0f, 0.01f, 40); }
            if (H ({ "aggressive", "agressiv*", "suj*", "dirty", "distort*", "saturad*", "pesad*", "heavy", "hard", "brutal*", "raivos*" }))
                { tag ("aggressive"); p.set ("dstOn", 1); p.set ("dstType", 0); p.set ("dstDrive", 55); p.set ("dstMix", 80); p.set ("f1Drive", 40); p.set ("cmpOn", 1); p.set ("cmpDepth", 60); }
            if (H ({ "soft", "suave*", "delicad*", "gentle", "calm*", "macio*", "doce" }))
                { tag ("soft"); p.mul ("f1Cut", 20000, 0.7f, 120, 20000); p.set ("dstOn", 0); p.set ("e1Att", juce::jmax (0.02f, p.get ("e1Att", 0.0005f))); p.set ("velAmp", 70); }
            if (H ({ "metal*", "metalic*", "metallic*", "aco", "steel" }))
                { tag ("metallic"); p.set ("aWarpMode", 9); p.set ("aWarp", 35); p.set ("bOn", 1); p.set ("bTable", 4);
                  p.set ("flgOn", 1); p.set ("flgMix", 30); p.set ("flgFb", 70); }
            if (H ({ "glass*", "vidro*", "cristal*", "crystal*", "glassy" }))
                { tag ("glassy"); p.set ("bOn", 1); p.set ("bTable", 4); p.set ("bOct", 2); p.set ("bLevel", 25); p.set ("bF1", 1); p.set ("eqOn", 1); p.set ("eqHiG", 5); }
            if (H ({ "evolv*", "evoluti*", "moviment*", "moving", "animad*", "morph*", "vivo", "pulsant*" }))
                { tag ("evolving"); p.lfo (3, 0, 0.1f, -1, 0); p.mod (SLfo3, aPos, 35); p.mod (SLfo3, bPos, -25); p.mod (SLfo3, DF1Cut, 10); }
            if (H ({ "huge", "enorme*", "epic*", "gigante*", "massive", "massiv*", "big", "grande*", "cinemat*" }))
                { tag ("huge"); p.set ("aUni", 9); p.set ("aDetune", 35); p.set ("bOn", 1); p.set ("bF1", 1);
                  p.set ("revOn", 1); p.set ("revSize", 85); p.set ("revMix", juce::jmax (30.0f, p.get ("revMix", 0))); p.set ("cmpOn", 1); }
            if (H ({ "lofi", "lo fi", "retro*", "old", "antigo*", "velho*", "cassete*", "tape" }))
                { tag ("lo-fi"); p.set ("dstOn", 1); p.set ("dstType", 6); p.set ("dstDrive", 30); p.set ("dstMix", 40); p.mul ("f1Cut", 20000, 0.6f, 120, 20000);
                  p.lfo (4, 7, 0.5f, -1, 0); p.mod (SLfo4, DPitchAll, 0.12f); }
            if (H ({ "8bit", "8 bit", "chiptune*", "chip", "game*", "videogame*", "arcade*", "nintendo*" }))
                { tag ("8-bit"); p.set ("aTable", 1); p.set ("aPos", 50); p.set ("aUni", 1); p.set ("f1On", 0); p.set ("dstOn", 1); p.set ("dstType", 6); p.set ("dstMix", 50); }
            if (H ({ "psy*", "psytrance*", "goa" }))
                { tag ("psy"); p.set ("f1Type", 12); p.set ("f1Res", juce::jmax (30.0f, p.get ("f1Res", 10))); }
            if (H ({ "acid*", "acido*", "303", "squelch*" }))
                { tag ("acid"); p.set ("aTable", 7); p.set ("f1Type", 12); p.set ("f1Res", 75); p.set ("f1Cut", 280); p.env (2, 0.0005f, 0.16f, 0, 0.1f, 60);
                  p.mod (SEnv2, DF1Cut, 48); p.set ("mono", 1); p.set ("legato", 1); p.set ("glide", 0.06f); p.set ("glideLegato", 1); }
            if (H ({ "reverb*", "hall*", "cave*", "caverna*", "catedral*", "cathedral*", "espaco*", "room", "sala*" }))
                { tag ("reverb"); p.set ("revOn", 1); p.set ("revSize", 85); p.set ("revMix", 40); }
            if (H ({ "echo*", "eco", "delay*", "atraso*", "repeat*" }))
                { tag ("echo"); p.set ("dlyOn", 1); p.set ("dlyMix", 28); p.set ("dlyFb", 45); }
            if (H ({ "high", "alto", "aguda", "agudo", "fino", "fina" }))  { tag ("high"); p.set ("aOct", p.get ("aOct", 0) + 1); }
            if (H ({ "low", "grave", "graves", "profund*", "deep" }) && res.sound != "Bass") { tag ("low"); p.set ("aOct", p.get ("aOct", 0) - 1); p.set ("subOn", 1); }
            if (H ({ "detun*", "desafin*" })) { tag ("detuned"); p.set ("aUni", juce::jmax (5.0f, p.get ("aUni", 1))); p.set ("aDetune", 45); }
            if (H ({ "arp*", "arpej*" })) { tag ("arp"); p.set ("arpOn", 1); p.set ("arpRate", 14); p.set ("arpOct", 2); }
            if (H ({ "vibrato*" })) { tag ("vibrato"); p.lfo (1, 0, 5.5f, -1, 1, 0.3f); p.mod (SLfo1, aPitch, 0.4f); }
            if (H ({ "noise*", "ruido*", "chiado*", "hiss*" }))
                { tag ("noisy"); p.set ("noiseOn", 1); p.set ("noiseLevel", juce::jmax (35.0f, p.get ("noiseLevel", 0))); p.set ("noiseF1", 1); }

            // ---- variation: nudge the continuous values a little, differently for each press ----
            if (variation > 0)
            {
                for (auto id : { "aPos", "bPos", "aDetune", "f1Cut", "f1Res", "e1Dec", "e1Rel", "revSize", "l1Rate", "l2Rate", "l3Rate" })
                    if (p.v.count (id) > 0)
                        p.v[id] *= 1.0f + (rng.nextFloat() * 2.0f - 1.0f) * 0.22f;
                if (p.get ("aTable", 0) < 9 && rng.nextFloat() < 0.35f && res.sound != "Kick")
                    p.set ("bTable", (float) rng.nextInt (9));
            }

            res.preset.category = "Generated";
            auto shown = prompt.trim();
            if (shown.length() > 26) shown = shown.substring (0, 25) + "...";
            res.preset.name = "GEN: " + shown + (variation > 0 ? " #" + juce::String (variation + 1) : juce::String());
            for (auto& kv : p.v) res.preset.values.push_back ({ kv.first, kv.second });
            return res;
        }

    private:
        static void base (Patch& p)
        {
            p.set ("aOn", 1); p.set ("aTable", 0); p.set ("aPos", 67); p.set ("aLevel", 75);
            p.set ("f1On", 1); p.set ("f1Type", 1); p.set ("f1Cut", 20000);
            p.env (1, 0.002f, 1.0f, 100, 0.2f);
            p.set ("master", -6);
        }
    };

    //==========================================================================
    //  VOICE ENGINE (text -> speaking wavetable)
    //==========================================================================
    struct Phone
    {
        const char* sym;
        float F[3], amp[3];
        float voiced, noise, nLo, nHi;   // noise band in Hz
        float loud, dur;
    };

    inline const Phone& phone (const juce::String& s)
    {
        static const Phone table[] {
            { "A",  { 730, 1090, 2440 }, { 1, 0.55f, 0.3f },  1, 0, 0, 0,        1.0f, 3.0f },
            { "E",  { 530, 1840, 2480 }, { 1, 0.5f, 0.3f },   1, 0, 0, 0,        0.95f, 3.0f },
            { "I",  { 300, 2300, 3000 }, { 1, 0.4f, 0.3f },   1, 0, 0, 0,        0.85f, 3.0f },
            { "O",  { 570, 840, 2410 },  { 1, 0.6f, 0.2f },   1, 0, 0, 0,        0.95f, 3.0f },
            { "U",  { 320, 870, 2240 },  { 1, 0.4f, 0.12f },  1, 0, 0, 0,        0.85f, 3.0f },
            { "M",  { 250, 1100, 2300 }, { 1, 0.12f, 0.06f }, 1, 0, 0, 0,        0.55f, 1.6f },
            { "N",  { 250, 1700, 2600 }, { 1, 0.18f, 0.08f }, 1, 0, 0, 0,        0.55f, 1.6f },
            { "L",  { 360, 1300, 2700 }, { 1, 0.45f, 0.2f },  1, 0, 0, 0,        0.7f, 1.6f },
            { "R",  { 420, 1300, 1600 }, { 1, 0.6f, 0.4f },   1, 0, 0, 0,        0.7f, 1.4f },
            { "W",  { 300, 610, 2200 },  { 1, 0.5f, 0.1f },   1, 0, 0, 0,        0.7f, 1.4f },
            { "Y",  { 260, 2070, 3020 }, { 1, 0.45f, 0.3f },  1, 0, 0, 0,        0.7f, 1.4f },
            { "S",  { 0, 0, 0 },         { 0, 0, 0 },         0, 1, 4000, 9000,  0.45f, 2.0f },
            { "SH", { 0, 0, 0 },         { 0, 0, 0 },         0, 1, 2000, 5000,  0.5f, 2.0f },
            { "F",  { 0, 0, 0 },         { 0, 0, 0 },         0, 1, 1000, 8000,  0.25f, 1.8f },
            { "TH", { 0, 0, 0 },         { 0, 0, 0 },         0, 1, 1200, 7000,  0.22f, 1.6f },
            { "H",  { 0, 0, 0 },         { 0, 0, 0 },         0, 1, 500, 4000,   0.25f, 1.2f },
            { "Z",  { 250, 1700, 2600 }, { 1, 0.1f, 0.05f },  0.45f, 1, 4000, 9000, 0.5f, 1.8f },
            { "ZH", { 250, 1700, 2600 }, { 1, 0.1f, 0.05f },  0.45f, 1, 2000, 5000, 0.5f, 1.8f },
            { "V",  { 250, 1100, 2300 }, { 1, 0.1f, 0.05f },  0.5f, 1, 1000, 7000, 0.45f, 1.6f },
            { "_P", { 0, 0, 0 },         { 0, 0, 0 },         0, 0, 0, 0,        0.02f, 0.8f },   // closure, unvoiced
            { "_B", { 250, 900, 2300 },  { 1, 0.05f, 0.02f }, 1, 0, 0, 0,        0.15f, 0.8f },   // closure, voiced
            { "P",  { 0, 0, 0 },         { 0, 0, 0 },         0, 1, 300, 3000,   0.35f, 0.7f },
            { "T",  { 0, 0, 0 },         { 0, 0, 0 },         0, 1, 3000, 8000,  0.4f, 0.7f },
            { "K",  { 0, 0, 0 },         { 0, 0, 0 },         0, 1, 1500, 4000,  0.4f, 0.7f },
            { "B",  { 250, 900, 2300 },  { 1, 0.2f, 0.1f },   0.5f, 1, 300, 3000,  0.3f, 0.7f },
            { "D",  { 250, 1700, 2600 }, { 1, 0.2f, 0.1f },   0.5f, 1, 3000, 8000, 0.3f, 0.7f },
            { "G",  { 250, 1500, 2400 }, { 1, 0.2f, 0.1f },   0.5f, 1, 1500, 4000, 0.3f, 0.7f },
            { " ",  { 0, 0, 0 },         { 0, 0, 0 },         0, 0, 0, 0,        0.0f, 1.5f },
        };
        for (auto& p : table) if (s == p.sym) return p;
        return table[0];
    }

    /** Spelling to phonemes: a small rule set that reads Portuguese and English well enough
        for a wavetable (a wavetable is a timbre, not a sentence). */
    inline juce::StringArray phonemes (const juce::String& input)
    {
        const auto t = fold (input);
        juce::StringArray out;
        auto isV = [] (juce::juce_wchar c) { return juce::String ("aeiouy").containsChar (c); };
        auto add = [&] (const char* s) { out.add (s); };
        auto plosive = [&] (const char* burst, bool voiced) { add (voiced ? "_B" : "_P"); add (burst); };
        const int n = t.length();
        for (int i = 0; i < n; ++i)
        {
            const auto c = t[i];
            const auto nx = i + 1 < n ? t[i + 1] : (juce::juce_wchar) ' ';
            const auto pv = i > 0 ? t[i - 1] : (juce::juce_wchar) ' ';
            const bool wordStart = ! juce::CharacterFunctions::isLetter (pv);
            if (! juce::CharacterFunctions::isLetterOrDigit (c))
            {
                if (! out.isEmpty() && out[out.size() - 1] != " ") add (" ");
                continue;
            }
            auto two = t.substring (i, i + 2);
            if (two == "sh" || two == "ch") { add ("SH"); ++i; continue; }
            if (two == "th") { add ("TH"); ++i; continue; }
            if (two == "ph") { add ("F"); ++i; continue; }
            if (two == "nh") { add ("N"); add ("Y"); ++i; continue; }
            if (two == "lh") { add ("L"); add ("Y"); ++i; continue; }
            if (two == "qu") { plosive ("K", false); ++i; continue; }
            if (two == "ck") { plosive ("K", false); ++i; continue; }
            if (two == "ee") { add ("I"); ++i; continue; }
            if (two == "oo") { add ("U"); ++i; continue; }
            if (two == "rr" || two == "ss" || two == "ll" || two == "tt" || two == "pp" || two == "mm" || two == "nn") continue;
            switch ((char) c)
            {
                case 'a': add ("A"); break;
                case 'e': add ("E"); break;
                case 'i': add ("I"); break;
                case 'o': add ("O"); break;
                case 'u': add ("U"); break;
                case 'y': add (isV (nx) ? "Y" : "I"); break;
                case 'w': add ("W"); break;
                case 'm': add ("M"); break;
                case 'n': add ("N"); break;
                case 'l': add ("L"); break;
                case 'r': add ("R"); break;
                case 'f': add ("F"); break;
                case 'v': add ("V"); break;
                case 'z': add ("Z"); break;
                case 'j': add ("ZH"); break;
                case 'h': if (wordStart) add ("H"); break;
                case 's': add (isV (pv) && isV (nx) ? "Z" : "S"); break;
                case 'x': if (wordStart) add ("SH"); else { plosive ("K", false); add ("S"); } break;
                case 'c': if (nx == 'e' || nx == 'i' || nx == 'y') add ("S"); else plosive ("K", false); break;
                case 'g': if (nx == 'e' || nx == 'i') add ("ZH"); else plosive ("G", true); break;
                case 'k': case 'q': plosive ("K", false); break;
                case 'p': plosive ("P", false); break;
                case 't': plosive ("T", false); break;
                case 'b': plosive ("B", true); break;
                case 'd': plosive ("D", true); break;
                default: break;   // digits and anything else
            }
        }
        while (! out.isEmpty() && out[out.size() - 1] == " ") out.remove (out.size() - 1);
        return out;
    }

    struct Speech
    {
        std::vector<std::vector<float>> cycles;
        juce::StringArray phones;
        float seconds = 0.0f;   // suggested time to sweep WT Pos 0 -> 100 %
    };

    /** frames: wavetable frames; the phonemes are laid out along them in time. */
    inline Speech speak (const juce::String& text, int frames = 64)
    {
        Speech sp;
        sp.phones = phonemes (text);
        if (sp.phones.isEmpty()) sp.phones.add ("A");

        constexpr int K = 96;              // harmonics used
        constexpr float f0 = 120.0f;       // the pitch the formants are tuned for
        const int P = sp.phones.size();

        // amplitude spectra per phoneme, scaled to the phoneme's loudness
        std::vector<std::array<float, K + 1>> voiced ((size_t) P), noisy ((size_t) P);
        std::vector<float> centre ((size_t) P);
        float total = 0.0f;
        for (int i = 0; i < P; ++i)
        {
            const auto& ph = phone (sp.phones[i]);
            auto& v = voiced[(size_t) i];
            auto& nz = noisy[(size_t) i];
            v.fill (0.0f); nz.fill (0.0f);
            double energy = 0.0;
            for (int h = 1; h <= K; ++h)
            {
                const float hz = f0 * (float) h;
                if (ph.voiced > 0.0f)
                {
                    float env = 0.03f;
                    for (int j = 0; j < 3; ++j)
                    {
                        if (ph.F[j] <= 0.0f) continue;
                        const float bw = 110.0f + 45.0f * (float) j;
                        const float d = (hz - ph.F[j]) / bw;
                        env += ph.amp[j] / (1.0f + d * d);
                    }
                    v[(size_t) h] = ph.voiced * env / std::pow ((float) h, 0.55f) * (hz > 5500.0f ? 0.0f : 1.0f);
                }
                if (ph.noise > 0.0f)
                {
                    const float edge = 0.25f * (ph.nHi - ph.nLo);
                    float w = hz >= ph.nLo && hz <= ph.nHi ? 1.0f : 0.0f;
                    if (hz < ph.nLo) w = std::exp (-std::pow ((ph.nLo - hz) / edge, 2.0f));
                    if (hz > ph.nHi) w = std::exp (-std::pow ((hz - ph.nHi) / edge, 2.0f));
                    nz[(size_t) h] = ph.noise * w;
                }
                energy += 0.5 * ((double) v[(size_t) h] * v[(size_t) h] + (double) nz[(size_t) h] * nz[(size_t) h]);
            }
            const float rms = (float) std::sqrt (energy);
            const float k = rms > 1.0e-6f ? ph.loud * 0.35f / rms : 0.0f;
            for (int h = 0; h <= K; ++h) { v[(size_t) h] *= k; nz[(size_t) h] *= k; }
            centre[(size_t) i] = total + 0.5f * ph.dur;
            total += ph.dur;
        }
        sp.seconds = juce::jlimit (0.15f, 8.0f, total * 0.07f);

        // fixed random phases for the noisy part (the same every time for the same text)
        std::array<int, K + 1> nPhase {};
        juce::Random r (text.hashCode64());
        for (auto& x : nPhase) x = r.nextInt (tableSize);
        static const std::vector<float> sinTab = [] {
            std::vector<float> s ((size_t) tableSize);
            for (int i = 0; i < tableSize; ++i) s[(size_t) i] = std::sin (juce::MathConstants<float>::twoPi * (float) i / (float) tableSize);
            return s;
        }();

        frames = juce::jlimit (2, 256, frames);
        sp.cycles.assign ((size_t) frames, std::vector<float> ((size_t) tableSize, 0.0f));
        for (int f = 0; f < frames; ++f)
        {
            const float tm = ((float) f + 0.5f) / (float) frames * total;
            int a = 0;
            while (a + 1 < P && centre[(size_t) (a + 1)] <= tm) ++a;
            int b = juce::jmin (P - 1, a + 1);
            float w = 0.0f;
            if (b != a && tm > centre[(size_t) a])
            {
                const float frac = (tm - centre[(size_t) a]) / (centre[(size_t) b] - centre[(size_t) a]);
                const float hold = 0.3f;
                w = juce::jlimit (0.0f, 1.0f, (frac - hold) / (1.0f - 2.0f * hold));
                w = w * w * (3.0f - 2.0f * w);
            }
            if (tm < centre[0]) { a = b = 0; w = 0.0f; }
            auto& cyc = sp.cycles[(size_t) f];
            for (int h = 1; h <= K; ++h)
            {
                const float av = voiced[(size_t) a][(size_t) h] + w * (voiced[(size_t) b][(size_t) h] - voiced[(size_t) a][(size_t) h]);
                const float an = noisy[(size_t) a][(size_t) h] + w * (noisy[(size_t) b][(size_t) h] - noisy[(size_t) a][(size_t) h]);
                if (av < 1.0e-6f && an < 1.0e-6f) continue;
                for (int i = 0; i < tableSize; ++i)
                {
                    const int idx = (h * i) & tableMask;
                    cyc[(size_t) i] += av * sinTab[(size_t) ((idx + tableSize / 4) & tableMask)]   // voiced: cosine phase (glottal pulse)
                                     + an * sinTab[(size_t) ((idx + nPhase[(size_t) h]) & tableMask)];
                }
            }
        }
        return sp;
    }

    inline std::unique_ptr<Wavetable> speechTable (const juce::String& text, Speech* info = nullptr)
    {
        auto sp = speak (text);
        auto t = Wavetable::fromCycles ("Voice: " + text.trim().substring (0, 24), sp.cycles);
        if (info != nullptr) *info = std::move (sp);
        return t;
    }
}
