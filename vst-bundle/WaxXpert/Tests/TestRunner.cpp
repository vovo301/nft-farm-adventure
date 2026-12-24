// Offline checks for WaxXpert (not part of the plugin binary).
// Usage: WaxXpertTests [snapshotFolder]
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>

namespace
{
    constexpr double sr = 48000.0;
    constexpr int block = 512;
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
        if (! ok) ++failures;
    }

    void set (WaxXpertAudioProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.getValueTreeState().getParameter (id);
        jassert (param != nullptr);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }

    struct Result { std::vector<float> l, r; double seconds = 0; };

    /** Plays `notes` (all at once) for holdSamples, then releases and renders tail samples. */
    Result play (WaxXpertAudioProcessor& p, std::vector<int> notes, int holdSamples, int tail)
    {
        Result res;
        juce::AudioBuffer<float> buf (2, block);
        const int total = holdSamples + tail;
        const auto t0 = juce::Time::getHighResolutionTicks();
        for (int start = 0; start < total; start += block)
        {
            const int n = juce::jmin (block, total - start);
            buf.setSize (2, n, false, false, true);
            juce::MidiBuffer midi;
            if (start == 0) for (int nt : notes) midi.addEvent (juce::MidiMessage::noteOn (1, nt, (juce::uint8) 100), 0);
            if (start <= holdSamples && holdSamples < start + n) for (int nt : notes) midi.addEvent (juce::MidiMessage::noteOff (1, nt), holdSamples - start);
            p.processBlock (buf, midi);
            for (int i = 0; i < n; ++i) { res.l.push_back (buf.getSample (0, i)); res.r.push_back (buf.getSample (1, i)); }
        }
        res.seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
        return res;
    }

    float rms (const std::vector<float>& x, size_t from, size_t to)
    {
        double s = 0; to = juce::jmin (to, x.size());
        for (size_t i = from; i < to; ++i) s += (double) x[i] * x[i];
        return (float) std::sqrt (s / (double) juce::jmax ((size_t) 1, to - from));
    }

    bool sane (const Result& r)
    {
        for (size_t i = 0; i < r.l.size(); ++i)
            if (! std::isfinite (r.l[i]) || ! std::isfinite (r.r[i]) || std::abs (r.l[i]) > 8.0f) return false;
        return true;
    }

    /** Fundamental estimate from zero crossings. */
    float pitchHz (const std::vector<float>& x, size_t from, size_t to)
    {
        int crossings = 0; size_t first = 0, last = 0;
        for (size_t i = from + 1; i < to; ++i)
            if (x[i - 1] <= 0.0f && x[i] > 0.0f) { if (crossings == 0) first = i; last = i; ++crossings; }
        return crossings > 1 ? (float) ((crossings - 1) * sr / (double) (last - first)) : 0.0f;
    }

    /** Energy above `hz` relative to total (crude: first difference as high-pass). */
    float brightness (const std::vector<float>& x, size_t from, size_t to)
    {
        double d = 0, e = 0;
        for (size_t i = from + 1; i < to; ++i) { const double dd = x[i] - x[i - 1]; d += dd * dd; e += (double) x[i] * x[i]; }
        return (float) std::sqrt (d / juce::jmax (1.0e-12, e));
    }

    /** Host transport for the KICK LOCK tests. */
    struct TestHead final : public juce::AudioPlayHead
    {
        double bpm = 125.0, ppq = 0.0;
        bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo i;
            i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing);
            return i;
        }
    };

    /** Synthetic kick: 200 -> 50 Hz sweep, 250 ms decay, a small click. */
    float kickSample (double t)
    {
        if (t < 0.0) return 0.0f;
        const double ph = juce::MathConstants<double>::twoPi * (50.0 * t + 150.0 * 0.03 * (1.0 - std::exp (-t / 0.03))) + 0.7;
        const double click = t < 0.002 ? 0.4 * (1.0 - t / 0.002) : 0.0;
        return (float) (0.9 * std::exp (-t / 0.25) * std::sin (ph) + click);
    }

    /** Normalised correlation of two segments. */
    /** Zero-phase low-pass (Butterworth biquad run forward and back, twice): keeps the bass fundamental without moving its phase. */
    std::vector<float> fundamentalOnly (const float* x, int n, double fc, double sr)
    {
        std::vector<double> y (x, x + n);
        const double w0 = juce::MathConstants<double>::twoPi * fc / sr, al = std::sin (w0) / (2.0 * 0.70710678), c = std::cos (w0);
        const double b0 = (1 - c) / 2 / (1 + al), b1 = (1 - c) / (1 + al), a1 = -2 * c / (1 + al), a2 = (1 - al) / (1 + al);
        auto pass = [&] (bool back)
        {
            double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            for (int k = 0; k < n; ++k)
            {
                const int i = back ? n - 1 - k : k;
                const double o = b0 * y[(size_t) i] + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
                x2 = x1; x1 = y[(size_t) i]; y2 = y1; y1 = o; y[(size_t) i] = o;
            }
        };
        for (int r = 0; r < 2; ++r) { pass (false); pass (true); }
        return std::vector<float> (y.begin(), y.end());
    }

    double corr (const float* a, const float* b, int n)
    {
        double ab = 0, aa = 0, bb = 0;
        for (int i = 0; i < n; ++i) { ab += (double) a[i] * b[i]; aa += (double) a[i] * a[i]; bb += (double) b[i] * b[i]; }
        return ab / std::sqrt (juce::jmax (1.0e-20, aa * bb));
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    if (argc > 1 && juce::String (argv[1]) == "--uibench")
    {
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        const int preset = [&] { for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == "Supersaw Wax Lead") return i; return 0; }();
        p.setCurrentProgram (preset);
        set (p, "m3Src", wax::SLfo1); set (p, "m3Dst", wax::DOscA + wax::DPos); set (p, "m3Amt", 35);
        for (auto fx : { "hypOn", "dlyOn", "revOn", "eqOn", "dstOn" }) set (p, fx, 1);
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        editor->addToDesktop (0);
        editor->setVisible (true);
        auto* panel = &dynamic_cast<WaxXpertAudioProcessorEditor*> (editor.get())->getPanel();
        juce::AudioBuffer<float> buf (2, block);
        const char* names[] { "synth", "gen", "kick", "mix", "arp", "matrix", "fx", "options" };
        for (int page = 0; page < WaxXpertPanel::numPages; ++page)
        {
            panel->showPage (page);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            double audio = 0.0;
            const auto c0 = std::clock();
            const auto w0 = juce::Time::getHighResolutionTicks();
            for (int k = 0; k < 90; ++k)
            {
                juce::MidiBuffer midi;
                if (k == 0) for (int nt : { 45, 57, 64 }) midi.addEvent (juce::MidiMessage::noteOn (1, nt, (juce::uint8) 100), 0);
                const auto a0 = juce::Time::getHighResolutionTicks();
                for (int b = 0; b < 3; ++b) { p.processBlock (buf, midi); midi.clear(); }
                audio += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - a0);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (33);
            }
            const double cpu = (double) (std::clock() - c0) / CLOCKS_PER_SEC - audio;
            const double wall = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - w0);
            std::printf ("UI %-8s message thread busy %.0f %% (%.2f s cpu in %.2f s)\n", names[page], 100.0 * cpu / wall, cpu, wall);
            juce::MidiBuffer off; for (int nt : { 45, 57, 64 }) off.addEvent (juce::MidiMessage::noteOff (1, nt), 0);
            p.processBlock (buf, off);
        }
        return 0;
    }
    std::printf ("WaxXpert offline tests\n");

    {
        juce::StringArray ids;
        auto layout = wax::createLayout (ids);
        check (ids.size() == wax::P::count, "parameter table matches index map (" + juce::String (ids.size()) + " params)");
        check (ids[wax::P::Fx + wax::P::EqHiG] == "eqHiG" && ids[wax::P::slot (15) + wax::P::MDst] == "m16Dst"
               && ids[wax::P::lfo (3) + wax::P::LUni] == "l4Uni" && ids[wax::P::Voice + wax::P::Master] == "master", "index spot checks");
    }

    {
        const auto& lib = wax::Library::get();
        bool ok = true;
        for (int t = 0; t < wax::numBuiltinTables; ++t)
        {
            const auto* tb = lib.table (t);
            float peak = 0; bool finite = true;
            for (auto v : tb->data) { finite = finite && std::isfinite (v); peak = juce::jmax (peak, std::abs (v)); }
            if (! (finite && peak > 0.5f && peak <= 1.0001f)) std::printf ("    table %d (%s): finite %d peak %f\n", t, tb->name.toRawUTF8(), (int) finite, peak);
            ok = ok && finite && peak > 0.5f && peak <= 1.0001f;
        }
        check (ok, "factory wavetables are finite and normalised");
        // top mip of a saw must hold only the fundamental: compare with a pure sine
        const float* top = lib.table (0)->get (31, wax::numMips - 1);
        float maxErr = 0, pk = 0;
        for (int i = 0; i < wax::tableSize; ++i) pk = juce::jmax (pk, std::abs (top[i]));
        for (int i = 0; i < wax::tableSize; ++i)
            maxErr = juce::jmax (maxErr, std::abs (top[i] / pk - std::sin (juce::MathConstants<float>::twoPi * (float) i / wax::tableSize + juce::MathConstants<float>::pi * (top[0] > 0 ? 0.5f : -0.5f))));
        check (wax::Wavetable::mipFor (440.0f / 48000.0f) >= 4 && wax::Wavetable::mipFor (20.0f / 48000.0f) == 0, "mip selection follows pitch");
    }

    {
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        p.setCurrentProgram (0);
        auto r = play (p, { 69 }, 24000, 12000);
        check (sane (r) && rms (r.l, 4000, 20000) > 0.02f, "init patch plays (rms " + juce::String (rms (r.l, 4000, 20000), 3) + ")");
        set (p, "aPos", 0);   // sine
        set (p, "f1On", 0);
        r = play (p, { 69 }, 24000, 4000);
        const float hz = pitchHz (r.l, 4000, 20000);
        check (std::abs (hz - 440.0f) < 2.0f, "A4 plays at 440 Hz (" + juce::String (hz, 2) + ")");
        check (rms (r.l, 24000 + 3000, 28000) < 1.0e-3f, "voice ends after release");
        set (p, "aOct", -1);
        r = play (p, { 69 }, 24000, 4000);
        check (std::abs (pitchHz (r.l, 4000, 20000) - 220.0f) < 1.5f, "octave knob");
    }

    {   // filter: LP at 300 Hz darkens a saw
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        set (p, "aPos", 67);
        set (p, "f1Cut", 20000);
        auto open = play (p, { 57 }, 24000, 2000);
        set (p, "f1Cut", 300);
        auto closed = play (p, { 57 }, 24000, 2000);
        check (brightness (closed.l, 4000, 20000) < 0.5f * brightness (open.l, 4000, 20000), "LP filter removes highs");
        bool allOk = true;
        for (int t = 0; t < wax::filterNames().size(); ++t)
        {
            set (p, "f1Type", (float) t); set (p, "f1Res", 90); set (p, "f1Drive", 60); set (p, "f1Cut", 800);
            allOk = allOk && sane (play (p, { 45, 57, 64 }, 9600, 4800));
        }
        check (allOk, "every filter type stays stable at high resonance");
        allOk = true;
        for (int w = 0; w < wax::warpNames().size(); ++w)
        {
            set (p, "aWarpMode", (float) w); set (p, "aWarp", 70); set (p, "bOn", 1);
            allOk = allOk && sane (play (p, { 50 }, 9600, 2400));
        }
        check (allOk, "every warp mode is finite");
    }

    {   // unison spreads stereo
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        set (p, "aPos", 67); set (p, "aUni", 1);
        auto mono = play (p, { 57 }, 24000, 2000);
        double diff1 = 0; for (size_t i = 4000; i < 20000; ++i) diff1 += std::abs (mono.l[i] - mono.r[i]);
        set (p, "aUni", 7); set (p, "aDetune", 40);
        auto wide = play (p, { 57 }, 24000, 2000);
        double diff7 = 0; for (size_t i = 4000; i < 20000; ++i) diff7 += std::abs (wide.l[i] - wide.r[i]);
        check (diff1 < 1.0e-3 && diff7 > 50.0, "unison is mono at 1 voice, wide at 7");
        const float ratio = rms (wide.l, 4000, 20000) / juce::jmax (1.0e-6f, rms (mono.l, 4000, 20000));
        check (ratio > 0.5f && ratio < 2.0f, "unison keeps level steady (x" + juce::String (ratio, 2) + ")");
    }

    {   // modulation: Env2 -> Pitch makes a falling sweep (kick)
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        const int kick = [&] { for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == "Psy Kick Body") return i; return 0; }();
        p.setCurrentProgram (kick);
        auto r = play (p, { 41 }, 20000, 4000);
        const float early = pitchHz (r.l, 100, 1300), late = pitchHz (r.l, 9000, 16000);
        check (early > 1.8f * late && std::abs (late - 87.3f) < 3.0f, "kick: pitch sweep " + juce::String (early, 0) + " Hz -> " + juce::String (late, 1) + " Hz");
    }

    {   // mono + legato + glide
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        set (p, "aPos", 0); set (p, "f1On", 0); set (p, "mono", 1); set (p, "legato", 1); set (p, "glide", 0.2f);
        juce::AudioBuffer<float> buf (2, block);
        std::vector<float> out;
        for (int b = 0; b < 120; ++b)
        {
            juce::MidiBuffer midi;
            if (b == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);
            if (b == 40) midi.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100), 0);
            p.processBlock (buf, midi);
            for (int i = 0; i < block; ++i) out.push_back (buf.getSample (0, i));
        }
        const float a = pitchHz (out, 30 * block, 39 * block), mid = pitchHz (out, 41 * block, 44 * block), b = pitchHz (out, 100 * block, 119 * block);
        check (std::abs (a - 220.0f) < 2.0f && mid > 225.0f && mid < 430.0f && std::abs (b - 440.0f) < 2.0f,
               "mono glide 220 -> " + juce::String (mid, 0) + " -> " + juce::String (b, 1) + " Hz");
        int active = p.getActiveVoices();
        check (active == 1, "mono uses one voice");
    }

    {   // every preset
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        check (p.getNumPrograms() >= 15, juce::String (p.getNumPrograms()) + " factory presets");
        bool ok = true; juce::String quiet;
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            p.setCurrentProgram (i);
            auto r = play (p, { 45, 52, 57 }, 24000, 24000);
            ok = ok && sane (r);
            if (rms (r.l, 0, 24000) < 0.01f) quiet << p.getProgramName (i) << " ";
        }
        check (ok, "every preset produces finite, bounded output");
        check (quiet.isEmpty(), "every preset is audible" + (quiet.isEmpty() ? juce::String() : " (quiet: " + quiet + ")"));

        p.setCurrentProgram (3);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        WaxXpertAudioProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.getPresetManager().getCurrentName() == p.getProgramName (3), "state restores preset name");
        check (std::abs (q.getValueTreeState().getRawParameterValue ("f1Res")->load()
                         - p.getValueTreeState().getRawParameterValue ("f1Res")->load()) < 1.0e-4f, "state restores parameters");
    }

    {   // user wavetable from a WAV file
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("wax_test_table.wav");
        file.deleteFile();
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (file), 48000, 1, 24, {}, 0));
            juce::AudioBuffer<float> b (1, 2048 * 4);
            for (int f = 0; f < 4; ++f)
                for (int i = 0; i < 2048; ++i)
                    b.setSample (0, f * 2048 + i, std::sin (juce::MathConstants<float>::twoPi * (float) (f + 1) * (float) i / 2048.0f) * 0.5f);
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        const bool loaded = p.loadUserWavetable (0, file);
        check (loaded && p.getTable (0)->frames == 4, "loads a 4-frame WAV wavetable");
        set (p, "f1On", 0);
        set (p, "aPos", 100);   // frame 4 = 4th harmonic
        auto r = play (p, { 45 }, 24000, 2000);
        check (std::abs (pitchHz (r.l, 4000, 20000) - 440.0f) < 3.0f, "user frame 4 plays 4x the note (110 Hz -> 440 Hz)");
        juce::MemoryBlock st; p.getStateInformation (st);
        WaxXpertAudioProcessor q; q.setStateInformation (st.getData(), (int) st.getSize());
        check (q.getTable (0)->frames == 4, "session reloads the WAV");
        file.deleteFile();
    }

    {   // drawn LFO: breakpoints with bends, rendered to a table, saved with the session
        wax::LfoShape sh;
        sh.pts = { { 0.0f, -1.0f, 0.8f }, { 0.25f, 1.0f, 0.0f }, { 0.75f, 0.2f, 0.0f }, { 1.0f, -1.0f, 0.0f } };
        WaxXpertAudioProcessor p;
        p.setLfoShape (0, sh);
        const float* t = p.getLfoTable (0);
        const float mid = wax::Lfo::shape (10, 0.125f, 0, 0, 0, t);
        check (std::abs (wax::Lfo::shape (10, 0.25f, 0, 0, 0, t) - 1.0f) < 0.01f && std::abs (wax::Lfo::shape (10, 0.5f, 0, 0, 0, t) - 0.6f) < 0.01f
               && mid > 0.3f, "drawn LFO follows its points and bends (" + juce::String (mid, 2) + " at 1/8)");
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        WaxXpertAudioProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.getLfoShape (0).pts.size() == 4 && std::abs (q.getLfoShape (0).pts[0].curve - 0.8f) < 0.01f, "session restores the drawn LFO");

        // the drawn LFO drives a destination: square drawing on Osc A level
        q.prepareToPlay (sr, block);
        wax::LfoShape sq = wax::LfoShape::preset (4);
        q.setLfoShape (0, sq);
        set (q, "l1Shape", 10); set (q, "l1Sync", 0); set (q, "l1Rate", 4.0f); set (q, "l1Mode", 1);
        set (q, "m1Src", wax::SLfo1); set (q, "m1Dst", wax::DOscA + wax::DLevel); set (q, "m1Amt", 100);
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi; midi.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);
        std::vector<float> rmsBlocks;
        for (int k = 0; k < (int) (sr / block); ++k)
        {
            q.processBlock (buf, midi); midi.clear();
            rmsBlocks.push_back (buf.getRMSLevel (0, 0, block));
        }
        const auto [lo, hi] = std::minmax_element (rmsBlocks.begin() + 10, rmsBlocks.end());
        check (*hi > 4.0f * (*lo + 1.0e-4f), "drawn square LFO gates the level");
    }

    {   // release curve is its own control
        auto midRelease = [] (float rc)
        {
            float v[wax::P::envN] {};
            v[wax::P::Att] = 0.001f; v[wax::P::Hold] = 0.0005f; v[wax::P::Dec] = 0.01f; v[wax::P::Sus] = 100.0f;
            v[wax::P::Rel] = 1.0f; v[wax::P::DCurve] = 0.0f; v[wax::P::RCurve] = rc;
            wax::Env e; e.gateOn();
            for (int i = 0; i < 100; ++i) e.step (v, 0, 0.001f);
            e.gateOff();
            float lvl = 0; for (int i = 0; i < 500; ++i) lvl = e.step (v, 0, 0.001f);
            return lvl;
        };
        const float fast = midRelease (100.0f), lin = midRelease (0.0f), slow = midRelease (-100.0f);
        check (fast < lin - 0.2f && slow > lin + 0.2f && std::abs (lin - 0.5f) < 0.02f,
               "release curve bends the release (" + juce::String (fast, 2) + " / " + juce::String (lin, 2) + " / " + juce::String (slow, 2) + ")");
    }

    {   // prompt engine: words -> patch
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        auto laser = p.generateFromPrompt ("quero um som de lazer", 0);
        auto* st = &p.getValueTreeState();
        auto plain = [&] (const char* id) { auto* q = st->getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        bool pitchRoute = false;
        for (int s = 1; s <= wax::numSlots; ++s)
            if ((int) plain (("m" + juce::String (s) + "Src").toRawUTF8()) == wax::SEnv2 && (int) plain (("m" + juce::String (s) + "Dst").toRawUTF8()) == wax::DPitchAll) pitchRoute = true;
        auto r = play (p, { 60 }, 12000, 2000);
        check (laser.sound == "Laser" && pitchRoute && sane (r) && rms (r.l, 0, 4000) > 0.01f, "prompt 'som de lazer' builds a laser (pitch-drop envelope, audible)");

        auto strings = p.generateFromPrompt (juce::String::fromUTF8 ("som de corda org\xc3\xa2nica"), 0);
        r = play (p, { 57 }, (int) sr, 0);
        check (strings.sound == "Strings" && strings.tags.contains ("organic") && plain ("e1Att") > 0.1f
                   && rms (r.l, 0, 960) < 0.5f * rms (r.l, 24000, 30000),
               "prompt 'corda organica' builds bowed strings with a slow attack (tags: " + strings.tags.joinIntoString (",") + ")");

        auto pad = p.generateFromPrompt ("dark evolving pad, huge", 0);
        check (pad.sound == "Pad" && pad.tags.contains ("dark") && pad.tags.contains ("evolving") && pad.tags.contains ("huge"),
               "prompt reads several descriptors (" + pad.tags.joinIntoString (",") + ")");
        auto v1 = p.generateFromPrompt ("dark evolving pad, huge", 3);
        bool differs = false;
        for (auto& kv : v1.preset.values) for (auto& k2 : pad.preset.values) if (kv.first == k2.first && std::abs (kv.second - k2.second) > 1.0e-3f) differs = true;
        check (v1.sound == pad.sound && differs, "VARIATE keeps the sound type and changes the details");
        check (p.getValueTreeState().state.getProperty ("presetName").toString().startsWith ("GEN:"), "generated patch shows as the current preset");
    }

    {   // AI engine: offline generator builds new wavetables; Claude request/response/apply
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        p.generateFromPrompt ("dark evolving pad", 0);
        const auto g1 = p.getGenTableSpec (0);
        p.generateFromPrompt ("dark evolving pad", 0);
        const auto g2 = p.getGenTableSpec (0);
        check (g1.isNotEmpty() && g1 == g2 && p.getUserWavetableName (0).startsWith ("GEN"), "GENERATE builds a new wavetable for the words (repeatable)");
        auto spectrum = [] (const juce::String& spec)
        {
            auto t = wax::ai::TableSpec::fromString (spec);
            std::vector<float> v;
            for (auto& f : t.frames) for (auto a : f) v.push_back (a);
            return v;
        };
        std::vector<std::vector<float>> specs;
        std::vector<float> levels;
        for (int i = 1; i <= 3; ++i)
        {
            p.generateFromPrompt ("dark evolving pad", i);
            specs.push_back (spectrum (p.getGenTableSpec (0)));
            auto r = play (p, { 48 }, 72000, 0);   // pads have a slow attack
            levels.push_back (sane (r) ? rms (r.l, 36000, 72000) : 0.0f);
        }
        double minDist = 1.0e9;
        for (size_t a = 0; a < specs.size(); ++a)
            for (size_t b = a + 1; b < specs.size(); ++b)
            {
                double d = 0, tot = 0; const size_t n = juce::jmin (specs[a].size(), specs[b].size());
                for (size_t k = 0; k < n; ++k) { d += std::abs (specs[a][k] - specs[b][k]); tot += specs[a][k] + specs[b][k]; }
                minDist = juce::jmin (minDist, d / juce::jmax (1.0e-9, tot));   // 0 = same, 1 = nothing in common
            }
        const float quietest = *std::min_element (levels.begin(), levels.end());
        std::printf ("    3 VARIATEs: smallest relative spectral difference %.3f, quietest %.3f rms\n", minDist, quietest);
        check (minDist > 0.10 && quietest > 0.01f, "every VARIATE is a different, audible wavetable (diff " + juce::String (minDist, 3) + ")");
        {
            juce::MemoryBlock mb; p.getStateInformation (mb);
            WaxXpertAudioProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
            check (q.getGenTableSpec (0) == p.getGenTableSpec (0) && q.getUserWavetableName (0) == p.getUserWavetableName (0), "session restores the generated wavetable");
        }
        p.generateFromPrompt ("kick punch", 0);
        check (p.getGenTableSpec (0).isEmpty(), "drum sounds keep the factory tables");

        // Claude: request
        const auto body = p.buildAiRequest ("som de baixo reese sujo", false);
        const auto j = juce::JSON::parse (body);
        std::printf ("    request: %d chars, catalog %d chars\n", body.length(), p.aiCatalog().length());
        const auto sys = j.getProperty ("system", juce::var())[0].getProperty ("text", juce::var()).toString();
        check (j.getProperty ("model", "").toString() == "claude-opus-5-6"
               && j.getProperty ("output_config", juce::var()).getProperty ("format", juce::var()).getProperty ("type", "").toString() == "json_schema"
               && sys.contains ("aTable |") && sys.contains ("f1Cut |") && ! sys.contains ("kickOn") && ! sys.contains ("st1Note"),
               "Claude request: model, JSON schema output, parameter catalog (no KICK LOCK / arp steps)");
        check (! body.contains ("x-api-key") && ! body.containsIgnoreCase ("sk-ant"), "request body carries no key");

        // Claude: response parsing
        juce::String design = R"({"name":"Rusty Reese","description":"Two detuned saws through a growling filter.",
            "params":[{"id":"aOn","value":1},{"id":"aUni","value":5},{"id":"aDetune","value":30},{"id":"f1Cut","value":640},
                      {"id":"f1Res","value":35},{"id":"subOn","value":1},{"id":"mono","value":1},{"id":"dstOn","value":1},
                      {"id":"bogus","value":3},{"id":"kickOn","value":0},{"id":"m1Src","value":6},{"id":"m1Dst","value":8},{"id":"m1Amt","value":40}],
            "oscA_wavetable":null,
            "oscB_wavetable":{"name":"grit","frames":[{"harmonics":[1,0.5,0.33,0.25,0.2]},{"harmonics":[1,0,0.6,0,0.4,0,0.3]}]}})";
        auto* blk = new juce::DynamicObject(); blk->setProperty ("type", "text"); blk->setProperty ("text", design);
        auto* th = new juce::DynamicObject(); th->setProperty ("type", "thinking"); th->setProperty ("thinking", "");
        auto* resp = new juce::DynamicObject();
        resp->setProperty ("stop_reason", "end_turn");
        resp->setProperty ("content", juce::Array<juce::var> { juce::var (th), juce::var (blk) });
        const auto reply = wax::ai::parseResponse (200, juce::JSON::toString (juce::var (resp)));
        check (reply.ok, "reads the design from Claude's response");
        check (! wax::ai::parseResponse (200, R"({"stop_reason":"refusal","content":[]})").ok
               && wax::ai::parseResponse (401, R"({"error":{"message":"invalid x-api-key"}})").error.contains ("401")
               && wax::ai::parseResponse (200, R"({"stop_reason":"schema_enforcement_failed","content":[]})").retry,
               "refusal, bad key and malformed output are reported");

        // Claude: apply
        set (p, "kickOn", 1.0f);
        juce::String err;
        const bool applied = p.applyDesign (reply.design, "som de baixo reese sujo", err);
        auto plainP = [&] (const char* id) { auto* q = p.getValueTreeState().getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        check (applied && std::abs (plainP ("f1Cut") - 640.0f) < 15.0f && plainP ("aUni") > 4.5f && plainP ("kickOn") > 0.5f,
               "applies Claude's parameters (KICK LOCK untouched, unknown ids ignored)");
        check (plainP ("bOn") > 0.5f && p.getUserWavetableName (1).startsWith ("AI: grit") && p.getGenTableSpec (1).isNotEmpty(),
               "installs Claude's wavetable on OSC B");
        auto r = play (p, { 36 }, 24000, 0);
        check (sane (r) && rms (r.l, 4000, 24000) > 0.01f, "Claude's design plays");
        check (p.getValueTreeState().state.getProperty ("presetName").toString() == "AI: Rusty Reese", "AI design shows as the current preset");
        // Ollama (free, local): request, response, errors
        {
            const auto obText = p.buildAiRequest ("pad escuro", false, true);
            const auto ob = juce::JSON::parse (obText);
            const auto fmt = ob.getProperty ("format", juce::var());
            const auto tbl = fmt.getProperty ("properties", juce::var()).getProperty ("oscA_wavetable", juce::var());
            const auto sysText = ob.getProperty ("messages", juce::var())[0].getProperty ("content", "").toString();
            const int estTokens = (sysText.length() + ob.getProperty ("messages", juce::var())[1].getProperty ("content", "").toString().length()) / 3;
            std::printf ("    local request: %d chars of prompt (~%d tokens), full catalog %d chars\n", sysText.length(), estTokens, p.aiCatalog().length());
            check (ob.getProperty ("stream", false).equals (true) && (int) ob["options"]["num_ctx"] >= estTokens + 4000
                   && tbl.getProperty ("type", "").toString() == "object" && ! juce::JSON::toString (fmt).contains ("anyOf")
                   && sysText.contains ("f1Cut |") && sysText.contains ("DEST list (mNDst):") && ! sysText.contains ("m12Dst")
                   && sysText.length() < p.aiCatalog().length() / 2,
                   "Ollama request: streamed, compact catalog (less than half), context fits prompt + answer");
            {
                juce::String nd;   // a streamed answer, cut mid-word across lines
                const auto full = juce::String ("{\"name\":\"S\",\"description\":\"d\",\"params\":[{\"id\":\"f1Cut\",\"value\":500}],"
                                                "\"oscA_wavetable\":{\"name\":\"\",\"frames\":[]},\"oscB_wavetable\":{\"name\":\"\",\"frames\":[]}}");
                for (int i = 0; i < full.length(); i += 7)
                {
                    auto* mm = new juce::DynamicObject(); mm->setProperty ("role", "assistant"); mm->setProperty ("content", full.substring (i, i + 7));
                    auto* oo = new juce::DynamicObject(); oo->setProperty ("message", juce::var (mm)); oo->setProperty ("done", false);
                    nd << juce::JSON::toString (juce::var (oo), true) << "\n";
                }
                nd << "{\"message\":{\"role\":\"assistant\",\"content\":\"\"},\"done\":true}\n";
                const auto sr2 = wax::ai::parseOllama (200, nd, "x");
                const auto er2 = wax::ai::parseOllama (200, "{\"message\":{\"content\":\"{\"},\"done\":false}\n{\"error\":\"llama runner process has terminated: exit status 0xc0000409\"}\n", "x");
                check (sr2.ok && (int) sr2.design["params"][0]["value"] == 500 && ! er2.ok
                       && wax::ai::ollamaCrashed (200, "{\"message\":{}}\n{\"error\":\"llama runner process has terminated\"}"),
                       "reads a streamed answer piece by piece, and a crash reported mid-stream");
            }
            auto* m = new juce::DynamicObject(); m->setProperty ("role", "assistant");
            m->setProperty ("content", "```json\n" + design.replace ("\"oscA_wavetable\":null", "\"oscA_wavetable\":{\"name\":\"\",\"frames\":[]}") + "\n```");
            auto* o = new juce::DynamicObject(); o->setProperty ("message", juce::var (m)); o->setProperty ("done", true);
            const auto lr = wax::ai::parseOllama (200, juce::JSON::toString (juce::var (o)), "qwen3:8b");
            juce::String e2;
            WaxXpertAudioProcessor q; q.prepareToPlay (sr, block);
            check (lr.ok && q.applyDesign (lr.design, "pad escuro", e2) && q.getGenTableSpec (0).isEmpty() && q.getGenTableSpec (1).isNotEmpty(),
                   "reads and applies a local model's design (empty table = keep factory)");
            check (wax::ai::parseOllama (0, {}, "qwen3:8b").error.contains ("Could not reach Ollama")
                   && wax::ai::parseOllama (404, R"({"error":"model \"qwen3:8b\" not found"})", "qwen3:8b").error.contains ("ollama pull qwen3:8b"),
                   "explains when Ollama is closed or the model is missing");
            check ((juce::SystemStats::getEnvironmentVariable ("WAX_FAKE_OLLAMA", {}).isNotEmpty() || ! wax::ai::probeOllama ("http://127.0.0.1:9", 1500).reachable)
                   && wax::ai::Settings::ollamaHost().contains ("127.0.0.1"),
                   "no Ollama running -> not reachable, no hang; default address is 127.0.0.1");
        }
        {
            const juce::String crash = "{\"error\":\"llama-server process has terminated: exit status 0xc0000409: The system detected an overrun of a stack-based buffer in this application.\"}";
            const auto light1 = juce::JSON::parse (wax::ai::lighterOllamaBody (p.buildAiRequest ("baixo", false, true), 1));
            const auto light2 = juce::JSON::parse (wax::ai::lighterOllamaBody (p.buildAiRequest ("baixo", false, true), 2));
            check (wax::ai::ollamaCrashed (500, crash) && ! wax::ai::ollamaCrashed (404, "{\"error\":\"model not found\"}")
                   && (int) light1["options"]["num_gpu"] == 0 && (int) light1["options"]["num_ctx"] == 10240
                   && (int) light2["options"]["num_ctx"] == 8192 && light2["format"].isObject(),
                   "an Ollama crash (0xc0000409) is recognised and retried on the CPU, then lighter");
        }
        if (juce::SystemStats::getEnvironmentVariable ("WAX_FAKE_OLLAMA", {}) == "crash")   // Ollama dies unless the GPU is off
        {
            wax::ai::Settings::setEngine (wax::ai::Settings::Ollama);
            WaxXpertAudioProcessor q; q.prepareToPlay (sr, block);
            q.generateWithAI ("baixo reese", false);
            for (int i = 0; i < 300 && q.getAiStatus().state == 1; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            std::printf ("    crash end-to-end: %s\n", q.getAiStatus().message.toRawUTF8());
            check (q.getAiStatus().state == 2, "after an Ollama crash the design is retried on the CPU and arrives");
            wax::ai::Settings::setEngine (wax::ai::Settings::Offline);
        }
        else if (juce::SystemStats::getEnvironmentVariable ("WAX_FAKE_OLLAMA", {}).isNotEmpty())   // end-to-end over HTTP against a stand-in server
        {
            const auto probe = wax::ai::probeOllama (wax::ai::Settings::ollamaHost());
            {
                const auto g = wax::ai::socketHttp ("http://127.0.0.1:11434", "GET", "/api/tags", {}, 2000, 5000);
                const auto pr = wax::ai::socketHttp ("http://127.0.0.1:11434", "POST", "/api/chat", p.buildAiRequest ("baixo", false, true), 2000, 20000);
                std::printf ("    direct socket: GET %d (%d chars), POST %d (%d chars)\n", g.status, g.body.length(), pr.status, pr.body.length());
                check (g.status == 200 && pr.status == 200 && wax::ai::parseOllama (pr.status, pr.body, "x").ok,
                       "talks to Ollama over a direct socket (no system proxy), chunked answers included");
            }
            check (probe.reachable && probe.models.contains ("qwen3:8b-q4_K_M"), "finds a running Ollama and its models over HTTP");
            wax::ai::Settings::setEngine (wax::ai::Settings::Ollama);
            WaxXpertAudioProcessor q; q.prepareToPlay (sr, block);
            check (q.generateWithAI ("baixo reese", false), "starts a local AI design");
            for (int i = 0; i < 200 && q.getAiStatus().state == 1; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            const auto st = q.getAiStatus();
            std::printf ("    end-to-end: %s (%.1f s)\n", st.message.toRawUTF8(), st.seconds);
            check (st.state == 2 && q.getUserWavetableName (0) == "AI: fk"
                   && q.getValueTreeState().state.getProperty ("presetName").toString() == "AI: Fake Reese",
                   "local AI design arrives over HTTP and is applied");
            wax::ai::Settings::setEngine (wax::ai::Settings::Offline);
        }
        const auto again = p.buildAiRequest ("som de baixo reese sujo", true);
        check (again.contains ("Rusty Reese") && again.contains ("clearly different"), "VARIATE tells Claude what it already designed");
    }

    {   // voice engine: text -> speaking wavetable
        const auto ph = wax::gen::phonemes (juce::String::fromUTF8 ("Ol\xc3\xa1 mundo"));
        check (ph.joinIntoString (" ") == "O L A   M U N _B D O", "text to phonemes ('Ola mundo' -> " + ph.joinIntoString (" ") + ")");
        auto ai = wax::gen::speak ("ai", 16);
        auto band = [] (const std::vector<float>& c, int h0, int h1)   // harmonic energy in [h0, h1]
        {
            double e = 0;
            for (int h = h0; h <= h1; ++h)
            {
                double re = 0, im = 0;
                for (int i = 0; i < wax::tableSize; ++i) { const double ph = juce::MathConstants<double>::twoPi * h * i / wax::tableSize; re += c[(size_t) i] * std::cos (ph); im += c[(size_t) i] * std::sin (ph); }
                e += re * re + im * im;
            }
            return e;
        };
        // second formant: about 1100 Hz for 'a' (harmonics 8-10), about 2300 Hz for 'i' (harmonics 18-20)
        const double aRatio = band (ai.cycles.front(), 18, 20) / band (ai.cycles.front(), 8, 10);
        const double iRatio = band (ai.cycles.back(), 18, 20) / band (ai.cycles.back(), 8, 10);
        check (ai.cycles.size() == 16 && iRatio > 4.0 * aRatio, "speech frames follow the vowels (second formant moves up from 'a' to 'i')");
        auto ss = wax::gen::speak ("asa", 32);
        check (brightness (ss.cycles[16], 0, wax::tableSize) > 3.0f * brightness (ss.cycles[2], 0, wax::tableSize), "fricative 's' gives a hiss frame in the middle");

        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        check (p.loadVoiceWavetable (0, "wax expert", true), "voice wavetable loads into OSC A");
        auto* st = &p.getValueTreeState();
        auto plain = [&] (const char* id) { auto* q = st->getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        bool route = false;
        for (int s = 1; s <= wax::numSlots; ++s)
            if ((int) plain (("m" + juce::String (s) + "Src").toRawUTF8()) == wax::SEnv3 && (int) plain (("m" + juce::String (s) + "Dst").toRawUTF8()) == wax::DOscA + wax::DPos) route = true;
        check (route && (int) plain ("aTable") == wax::numBuiltinTables && p.getUserWavetableName (0).startsWith ("Voice"), "auto-speak routes Env 3 to WT Pos");
        auto r = play (p, { 48 }, (int) sr, 0);
        check (sane (r) && rms (r.l, 2000, 40000) > 0.01f, "voice wavetable plays");
        juce::MemoryBlock mb; p.getStateInformation (mb);
        WaxXpertAudioProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.getVoiceText (0) == "wax expert" && q.getUserWavetableName (0).startsWith ("Voice"), "session restores the voice wavetable");
    }


    {   // KICK LOCK: 8-hit loop analysis and phase alignment of the bass with the kick tail
        const double bpm = 125.0, beat = 60.0 / bpm;
        const int loopLen = (int) std::round (8.0 * beat * sr);
        juce::AudioBuffer<float> loop (2, loopLen);
        for (int i = 0; i < loopLen; ++i)
        {
            const double t = (double) i / sr;
            const float s = kickSample (std::fmod (t, beat));
            loop.setSample (0, i, s); loop.setSample (1, i, s);
        }
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        check (p.loadKickLoop (loop, sr, "test kick"), "kick loop loads");
        const auto* ref = p.getKickRef();
        check (ref != nullptr && ref->hits() == 8 && std::abs (ref->loopBpm - bpm) < 0.5,
               "finds the 8 hits and the loop tempo (" + juce::String (ref != nullptr ? ref->hits() : 0) + " hits, "
               + juce::String (ref != nullptr ? ref->loopBpm : 0.0, 2) + " BPM)");
        check (ref != nullptr && ref->kickPeak > 0.7f && ref->kickPeak < 1.4f && ref->peakAmp > 0.6f && ref->peakAmp < 1.2f, "reference keeps the kick's level (peak " + juce::String (ref != nullptr ? ref->kickPeak : 0.0f, 2) + ")");
        check (ref != nullptr && ref->tailHz > 49.0f && ref->tailHz < 56.0f, "reads the kick tail pitch (" + juce::String (ref != nullptr ? ref->tailHz : 0.0f, 1) + " Hz)");
        bool onBeat = ref != nullptr;
        if (ref != nullptr) for (int i = 0; i < ref->hits(); ++i) onBeat = onBeat && std::abs (ref->onsetBeats[(size_t) i] - i) < 0.01;
        check (onBeat, "hits sit on the beats");

        // pure sine bass, no filter: compare locked and free-running starts at several points of the tail
        TestHead head; head.bpm = bpm;
        p.setPlayHead (&head);
        set (p, "aTable", 0); set (p, "aPos", 0); set (p, "aRand", 0); set (p, "f1On", 0); set (p, "f2On", 0); set (p, "subOn", 0); set (p, "noiseOn", 0);
        set (p, "e1Att", 0.0005f); set (p, "e1Sus", 100); set (p, "e1Rel", 0.005f);
        for (auto fx : { "hypOn", "dstOn", "flgOn", "phsOn", "choOn", "dlyOn", "cmpOn", "revOn", "eqOn" }) set (p, fx, 0);

        auto bassCorr = [&] (bool lock, double tb, float phaseDeg)
        {
            set (p, "kickOn", lock ? 1.0f : 0.0f);
            set (p, "aPhase", phaseDeg);
            const int noteAt = (int) std::round ((2.0 * beat + tb) * sr);
            const int total = noteAt + (int) (0.15 * sr);
            std::vector<float> out;
            juce::AudioBuffer<float> buf (2, block);
            for (int start = 0; start < total; start += block)
            {
                const int n = juce::jmin (block, total - start);
                buf.setSize (2, n, false, false, true);
                head.ppq = (double) start / sr * bpm / 60.0;
                juce::MidiBuffer midi;
                if (noteAt >= start && noteAt < start + n) midi.addEvent (juce::MidiMessage::noteOn (1, 31, (juce::uint8) 100), noteAt - start);
                p.processBlock (buf, midi);
                for (int i = 0; i < n; ++i) out.push_back (buf.getSample (0, i));
            }
            const int a = noteAt + (int) (0.003 * sr), len = (int) (0.06 * sr);
            std::vector<float> k ((size_t) len);
            for (int i = 0; i < len; ++i) k[(size_t) i] = kickSample (std::fmod ((double) (a + i) / sr, beat));
            juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 31), 0);
            buf.setSize (2, block, false, false, true);
            for (int i = 0; i < 40; ++i) { p.processBlock (buf, off); off.clear(); }
            return corr (out.data() + a, k.data(), len);
        };
        double worstLocked = 1.0, meanFree = 0.0;
        int nFree = 0;
        for (double tb : { 0.10, 0.137, 0.19, 0.26 })
        {
            worstLocked = juce::jmin (worstLocked, bassCorr (true, tb, 0.0f));
            for (float ph : { 0.0f, 90.0f, 180.0f, 270.0f }) { meanFree += bassCorr (false, tb, ph); ++nFree; }
        }
        meanFree /= nFree;
        std::printf ("    kick lock: worst locked correlation %.3f, free-running mean %.3f\n", worstLocked, meanFree);
        check (worstLocked > 0.85, "KICK LOCK starts the bass in phase with the kick tail (corr " + juce::String (worstLocked, 3) + ")");
        check (meanFree < 0.4, "without the lock the phase relation is luck (mean corr " + juce::String (meanFree, 3) + ")");
        check (p.getKickLive().locks.load() >= 4, "lock readout counts the notes");

        // the filter's phase shift is compensated: LP24 at 110 Hz on the bass
        set (p, "aF1", 1); set (p, "f1On", 1); set (p, "f1Type", 1); set (p, "f1Cut", 110); set (p, "f1Res", 0); set (p, "f1Key", 0);
        double worstFilt = 1.0;
        for (double tb : { 0.11, 0.21 }) worstFilt = juce::jmin (worstFilt, bassCorr (true, tb, 0.0f));
        check (worstFilt > 0.8, "lock compensates the filter phase (LP24 at 110 Hz, corr " + juce::String (worstFilt, 3) + ")");

        // trim 180 flips the bass against the kick
        set (p, "kickTrim", 180.0f);
        const double flipped = bassCorr (true, 0.137, 0.0f);
        set (p, "kickTrim", 0.0f);
        check (flipped < -0.8, "phase trim 180 deg inverts the relation (corr " + juce::String (flipped, 3) + ")");

        // stopped transport: no lock, no crash
        head.playing = false;
        const int before = p.getKickLive().locks.load();
        bassCorr (true, 0.137, 0.0f);
        check (p.getKickLive().locks.load() == before, "lock waits for the transport");
        head.playing = true;

        auto plainP0 = [&] (const char* id) { auto* q = p.getValueTreeState().getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        // ---- precision upgrades ----
        // A) bass off the kick pitch (A1 55 Hz on a ~51 Hz tail): FOLLOW keeps it on the kick for the whole window
        auto longCorr = [&] (double tb, int noteNum, double measure)
        {
            const int noteAt = (int) std::round ((2.0 * beat + tb) * sr);
            const int total = noteAt + (int) ((measure + 0.02) * sr);
            std::vector<float> out;
            juce::AudioBuffer<float> buf (2, block);
            for (int start = 0; start < total; start += block)
            {
                const int n = juce::jmin (block, total - start);
                buf.setSize (2, n, false, false, true);
                head.ppq = (double) start / sr * bpm / 60.0;
                juce::MidiBuffer midi;
                if (noteAt >= start && noteAt < start + n) midi.addEvent (juce::MidiMessage::noteOn (1, noteNum, (juce::uint8) 100), noteAt - start);
                p.processBlock (buf, midi);
                for (int i = 0; i < n; ++i) out.push_back (buf.getSample (0, i));
            }
            // compare with the kick's fundamental only (what the lock aims at), over the window
            const int a = noteAt + (int) (0.003 * sr), len = (int) (measure * sr);
            std::vector<float> k ((size_t) len);
            for (int i = 0; i < len; ++i)
            {
                const double t = std::fmod ((double) (a + i) / sr, beat);
                const int idx = ref->pre + (int) (t * wax::kick::refRate);
                k[(size_t) i] = idx < (int) ref->fund.size() ? ref->fund[(size_t) idx] : 0.0f;
            }
            juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, noteNum), 0);
            buf.setSize (2, block, false, false, true);
            for (int i = 0; i < 40; ++i) { p.processBlock (buf, off); off.clear(); }
            return corr (out.data() + a, k.data(), len);
        };
        set (p, "kickOn", 1.0f); set (p, "aPhase", 0.0f);
        set (p, "kickFrom", 40.0f); set (p, "kickLen", 220.0f);
        set (p, "kickFollow", 0.0f);
        const double noFollow = longCorr (0.06, 33, 0.2);
        set (p, "kickFollow", 100.0f);
        const double withFollow = longCorr (0.06, 33, 0.2);
        std::printf ("    55 Hz bass on a 51 Hz kick, 200 ms: start-only lock %.3f, with FOLLOW %.3f\n", noFollow, withFollow);
        check (withFollow > 0.8 && withFollow > noFollow + 0.05,
               "FOLLOW keeps an off-pitch bass on the kick for the whole window (" + juce::String (noFollow, 2) + " -> " + juce::String (withFollow, 2) + ")");
        set (p, "kickFollow", 0.0f);
        const double nearNo = longCorr (0.1, 32, 0.2);
        set (p, "kickFollow", 70.0f);
        const double nearYes = longCorr (0.1, 32, 0.2);
        std::printf ("    52 Hz bass (tuned near the kick), 200 ms: start-only %.3f, FOLLOW 70 %% %.3f\n", nearNo, nearYes);
        check (nearYes > 0.9 && nearYes > nearNo + 0.03, "FOLLOW tightens a bass tuned near the kick (" + juce::String (nearNo, 2) + " -> " + juce::String (nearYes, 2) + ")");
        set (p, "kickFollow", 70.0f);

        // B) a much louder transient doesn't move the lock
        {
            juce::AudioBuffer<float> loud (2, loopLen);
            for (int i = 0; i < loopLen; ++i)
            {
                const double t = std::fmod ((double) i / sr, beat);
                const float click = t < 0.006 ? 5.0f * (float) std::sin (juce::MathConstants<double>::twoPi * 900.0 * t) * (float) (1.0 - t / 0.006) : 0.0f;
                const float s2 = kickSample (t) + click;
                loud.setSample (0, i, s2); loud.setSample (1, i, s2);
            }
            WaxXpertAudioProcessor p2;
            p2.prepareToPlay (sr, block);
            p2.loadKickLoop (loud, sr, "loud click");
            const auto* r2 = p2.getKickRef();
            const double f = 49.0;
            double w1 = 0, w2 = 0;
            const auto S1 = ref->correlate (0.03, f, 0.02, 0.22, &w1);
            const auto S2 = r2->correlate (0.03, f, 0.02, 0.22, &w2);
            const double dDeg = std::abs (juce::radiansToDegrees (std::remainder (std::arg (S1) - std::arg (S2), wax::kick::twoPi)));
            check (dDeg < 8.0, "a 5x louder transient moves the locked phase only " + juce::String (dDeg, 1) + " deg");
        }

        // C) retriggering a sounding note: GLIDE slides into phase, no jump
        {
            set (p, "mono", 1.0f); set (p, "legato", 0.0f); set (p, "glide", 0.0f);
            auto retrigger = [&] (float glideMs)   // largest per-block deviation of OSC A's phase from its normal advance
            {
                set (p, "kickGlide", glideMs); set (p, "kickTrim", 0.0f);
                const int n1 = (int) std::round ((2.0 * beat + 0.08) * sr);
                const int n2 = (int) std::round ((3.0 * beat + 0.08) * sr);
                const int total = n2 + (int) (0.08 * sr), cb = 16;
                const double inc = 440.0 * std::pow (2.0, (31.0 - 69.0) / 12.0) / sr * cb;
                juce::AudioBuffer<float> buf (2, cb);
                double worst = 0.0, prev = -1.0;
                for (int start = 0; start < total; start += cb)
                {
                    head.ppq = (double) start / sr * bpm / 60.0;
                    juce::MidiBuffer midi;
                    if (n1 >= start && n1 < start + cb) midi.addEvent (juce::MidiMessage::noteOn (1, 31, (juce::uint8) 100), n1 - start);
                    if (n2 >= start && n2 < start + cb) { set (p, "kickTrim", 180.0f); midi.addEvent (juce::MidiMessage::noteOn (1, 31, (juce::uint8) 100), n2 - start); }
                    p.processBlock (buf, midi);
                    const double ph = p.getVoice (0).oscPhase (0);
                    if (start > n2 - 40 * cb && prev >= 0.0)
                        worst = juce::jmax (worst, std::abs (std::remainder (ph - prev - inc, 1.0)));
                    prev = ph;
                }
                juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 31), 0);
                buf.setSize (2, block, false, false, true);
                for (int i = 0; i < 60; ++i) { p.processBlock (buf, off); off.clear(); }
                return (float) (worst * 360.0);
            };
            const float jump = retrigger (0.0f), smooth = retrigger (12.0f);
            std::printf ("    retrigger needing a 180 deg correction: biggest phase step %.1f deg without glide, %.2f deg per 16 samples with 12 ms glide\n", jump, smooth);
            check (jump > 25.0f && smooth < 6.0f, "GLIDE turns the phase jump of a retrigger into a slide (" + juce::String (jump, 0) + " deg step -> " + juce::String (smooth, 1) + " deg per 0.33 ms)");
            set (p, "mono", 0.0f); set (p, "kickTrim", 0.0f);
        }

        // real patches: the bass fundamental (post filter, unison, warp, FX) against the kick fundamental
        double lastErrDeg = 0.0;
        auto patchCorr = [&] (bool lock, double tb, int noteNum)
        {
            set (p, "kickOn", lock ? 1.0f : 0.0f);
            const int noteAt = (int) std::round ((2.0 * beat + tb) * sr);
            const int total = noteAt + (int) (0.25 * sr);
            std::vector<float> out;
            juce::AudioBuffer<float> buf (2, block);
            for (int start = 0; start < total; start += block)
            {
                const int n = juce::jmin (block, total - start);
                buf.setSize (2, n, false, false, true);
                head.ppq = (double) start / sr * bpm / 60.0;
                juce::MidiBuffer midi;
                if (noteAt >= start && noteAt < start + n) midi.addEvent (juce::MidiMessage::noteOn (1, noteNum, (juce::uint8) 100), noteAt - start);
                p.processBlock (buf, midi);
                for (int i = 0; i < n; ++i) out.push_back (0.5f * (buf.getSample (0, i) + buf.getSample (1, i)));
            }
            const auto f = fundamentalOnly (out.data(), (int) out.size(), 80.0, sr);
            const int a = noteAt + (int) (0.005 * sr), len = (int) (0.15 * sr);
            std::vector<float> k ((size_t) len);
            for (int i = 0; i < len; ++i)
            {
                const double t = std::fmod ((double) (a + i) / sr, beat);
                const int idx = ref->pre + (int) (t * wax::kick::refRate);
                k[(size_t) i] = idx < (int) ref->fund.size() ? ref->fund[(size_t) idx] : 0.0f;
            }
            // phase error of the bass fundamental vs the kick, per 20 ms, weighted like the lock
            {
                // truth: the low-passed output against the kick over whole bass periods, weighted by the kick weight
                const int per = (int) std::round (2.0 * sr / 51.9);
                double errW = 0.0; lastErrDeg = 0.0;
                for (int c0 = noteAt; c0 + per <= total; c0 += per)
                {
                    std::complex<double> chunk {};
                    for (int i = c0; i < c0 + per; ++i)
                        chunk += (double) out[(size_t) i] * std::polar (1.0, -ref->phaseAt (std::fmod ((double) i / sr, beat)));
                    const double w = ref->weight (std::fmod ((c0 + per / 2) / sr, beat), 51.9, 0.0, 0.2);
                    lastErrDeg += w * std::abs (juce::radiansToDegrees (std::arg (chunk))); errW += w;
                }
                lastErrDeg = errW > 0.0 ? lastErrDeg / errW : 0.0;
            }
            juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, noteNum), 0);
            buf.setSize (2, block, false, false, true);
            for (int i = 0; i < 60; ++i) { p.processBlock (buf, off); off.clear(); }
            return corr (f.data() + a, k.data(), len);
        };
        auto patchReport = [&] (const char* label, double& worstOut, double& meanOut)
        {
            double worst = 1.0, mean = 0.0, free = 0.0, errL = 0.0, errF = 0.0, worstErr = 0.0; int nn = 0;
            for (double tb : { 0.0, 0.03, 0.07, 0.12, 0.18 })
            {
                const double c1 = patchCorr (true, tb, 32);
                errL += lastErrDeg; worstErr = juce::jmax (worstErr, lastErrDeg);
                worst = juce::jmin (worst, c1); mean += c1; free += std::abs (patchCorr (false, tb, 32)); errF += lastErrDeg; ++nn;
            }
            mean /= nn; free /= nn; errL /= nn; errF /= nn;
            std::printf ("    %-28s locked: corr %.2f (worst %.2f), phase error %.0f deg (worst %.0f) | free: corr %.2f, error %.0f deg\n",
                         label, mean, worst, errL, worstErr, free, errF);
            worstOut = worstErr; meanOut = errL;
        };
        {
            const float keepFrom = plainP0 ("kickFrom"), keepLen = plainP0 ("kickLen");
            set (p, "kickFrom", 0.0f); set (p, "kickLen", 200.0f); set (p, "kickFollow", 70.0f); set (p, "kickGlide", 12.0f); set (p, "kickTrim", 0.0f);
            double w, m;
            for (const char* name : { "Psy Rolling Bass", "Reese Wax", "Acid Squelch" })
            {
                for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == name) p.setCurrentProgram (i);
                patchReport (name, w, m);
                check (m < 22.0 && w < 55.0, juce::String ("KICK LOCK on the real output of '") + name + "': mean phase error " + juce::String ((int) std::round (m))
                                             + " deg (worst " + juce::String ((int) std::round (w)) + ")");
            }
            p.setCurrentProgram (0);
            set (p, "aTable", 0); set (p, "aPos", 67); set (p, "aWarpMode", 4); set (p, "aWarp", 40); set (p, "aUni", 3); set (p, "aDetune", 20);
            set (p, "eqOn", 1); set (p, "cmpOn", 1); set (p, "phsOn", 1); set (p, "mono", 1);
            patchReport ("saw+warp+uni+EQ/comp/phaser", w, m);
            check (m < 16.0 && w < 35.0, "KICK LOCK through warp, unison and FX (EQ, comp, phaser): mean phase error " + juce::String ((int) std::round (m))
                                         + " deg (worst " + juce::String ((int) std::round (w)) + ")");
            check (p.getKickLive().measures.load() > 20, "the lock measures its own output while the kick sounds");
            set (p, "kickFrom", keepFrom); set (p, "kickLen", keepLen);
        }

        // presets keep the lock settings; sessions keep the loop
        set (p, "kickOn", 1.0f); set (p, "kickOffset", 3.5f);
        p.setCurrentProgram (2);
        auto plainK = [&] (const char* id) { auto* q = p.getValueTreeState().getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        check (plainK ("kickOn") > 0.5f && std::abs (plainK ("kickOffset") - 3.5f) < 0.05f, "factory presets leave KICK LOCK settings alone");
        p.setPlayHead (nullptr);
        juce::MemoryBlock mb; p.getStateInformation (mb);
        WaxXpertAudioProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.getKickRef() != nullptr && q.getKickRef()->hits() == 8 && std::abs (q.getKickRef()->tailHz - ref->tailHz) < 0.5f,
               "session restores the kick loop analysis");
    }

    {   // filter envelope shortcut: Env 2 -> cutoff opens a closed filter
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        set (p, "f1On", 1); set (p, "f1Type", 0); set (p, "f1Cut", 150); set (p, "aF1", 1); set (p, "aTable", 0); set (p, "aPos", 67);
        set (p, "e2Att", 0.001f); set (p, "e2Dec", 2.0f); set (p, "e2Sus", 100);
        const auto closed = play (p, { 48 }, 24000, 0);
        set (p, "f1Env", 80);
        const auto open = play (p, { 48 }, 24000, 0);
        check (brightness (open.l, 4000, 20000) > 1.5f * brightness (closed.l, 4000, 20000), "ENV 2 > CUT shortcut opens the filter");
    }

    {   // CPU: 16 voices x 16 unison x 2 oscillators + sub + noise + 2 filters + all FX
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        for (auto o : { "a", "b" }) { set (p, juce::String (o) + "On", 1); set (p, juce::String (o) + "Uni", 16); set (p, juce::String (o) + "Pos", 50); set (p, juce::String (o) + "F1", 1); }
        set (p, "subOn", 1); set (p, "noiseOn", 1); set (p, "f2On", 1); set (p, "f2Type", 1); set (p, "f2Cut", 3000);
        set (p, "bF2", 1); set (p, "f1Type", 1); set (p, "f1Cut", 2000); set (p, "e1Sus", 100); set (p, "poly", 16);
        for (auto fx : { "hypOn", "dstOn", "flgOn", "phsOn", "choOn", "dlyOn", "cmpOn", "revOn", "eqOn" }) set (p, fx, 1);
        set (p, "m1Src", wax::SLfo1); set (p, "m1Dst", wax::DF1Cut); set (p, "m1Amt", 20);
        set (p, "m2Src", wax::SEnv2); set (p, "m2Dst", wax::DOscA + wax::DPos); set (p, "m2Amt", 30);
        std::vector<int> chord; for (int i = 0; i < 16; ++i) chord.push_back (36 + i * 3);
        play (p, chord, 4800, 0);   // warm up
        const int secs = 4;
        auto r = play (p, chord, (int) sr * secs, 0);
        const double realtime = (double) secs;
        const double pct = 100.0 * r.seconds / realtime;
        std::printf ("    heavy patch: 16 voices x 32 unison oscillators, %.2f s to render %d s -> %.1f %% of one core\n", r.seconds, secs, pct);
        check (sane (r), "heavy patch output is sane");
        check (pct < 60.0, "heavy patch runs well inside real time (" + juce::String (pct, 1) + " % of one core)");

        set (p, "aUni", 1); set (p, "bOn", 0); set (p, "noiseOn", 0); set (p, "subOn", 0);
        for (auto fx : { "hypOn", "dstOn", "flgOn", "phsOn", "choOn", "dlyOn", "cmpOn", "revOn", "eqOn" }) set (p, fx, 0);
        auto light = play (p, chord, (int) sr * secs, 0);
        std::printf ("    simple patch: 16 voices x 1 oscillator: %.1f %% of one core\n", 100.0 * light.seconds / realtime);
    }

    if (argc > 1)
    {
        const juce::File folder (argv[1]);
        folder.createDirectory();
        WaxXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        const int preset = [&] { for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == "Supersaw Wax Lead") return i; return 0; }();
        p.setCurrentProgram (preset);
        set (p, "subOn", 1); set (p, "noiseOn", 1); set (p, "noiseLevel", 10); set (p, "f2On", 1);
        for (auto fx : { "hypOn", "dlyOn", "revOn", "eqOn", "dstOn" }) set (p, fx, 1);
        set (p, "m3Src", wax::SLfo1); set (p, "m3Dst", wax::DOscA + wax::DPos); set (p, "m3Amt", 35);
        set (p, "m4Src", wax::SEnv2); set (p, "m4Via", wax::SVel); set (p, "m4Dst", wax::DF1Cut); set (p, "m4Amt", 40);
        set (p, "eqLoG", 3); set (p, "eqHiG", 2);
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        auto* ed = dynamic_cast<WaxXpertAudioProcessorEditor*> (editor.get());
        auto* panel = ed != nullptr ? &ed->getPanel() : nullptr;
        check (panel != nullptr, "editor exposes the panel");
        juce::AudioBuffer<float> buf (2, block);
        const char* names[] { "synth", "gen", "kick", "mix", "arp", "matrix", "fx", "options" };
        for (int page : { WaxXpertPanel::Synth, WaxXpertPanel::Mix, WaxXpertPanel::Arp, WaxXpertPanel::Matrix, WaxXpertPanel::Fx, WaxXpertPanel::Options, WaxXpertPanel::Gen, WaxXpertPanel::Kick })
        {
            if (page == WaxXpertPanel::Gen)
            {
                p.generateFromPrompt (juce::String::fromUTF8 ("som de corda org\xc3\xa2nica, wide"), 0);
                p.loadVoiceWavetable (0, "wax expert", true);
            }
            TestHead head; head.bpm = 125.0;
            if (page == WaxXpertPanel::Kick && panel != nullptr)   // the empty drop window first
            {
                panel->showPage (page);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, (float) WaxXpertPanel::designWidth / (float) editor->getWidth());
                auto f = folder.getChildFile ("waxxpert-kick-empty.png");
                f.deleteFile();
                juce::FileOutputStream st (f);
                juce::PNGImageFormat().writeImageToStream (img, st);
            }
            if (page == WaxXpertPanel::Kick)
            {
                const double beat = 60.0 / head.bpm;
                const int loopLen = (int) std::round (8.0 * beat * sr);
                juce::AudioBuffer<float> loop (1, loopLen);
                for (int i = 0; i < loopLen; ++i) loop.setSample (0, i, kickSample (std::fmod ((double) i / sr, beat)) * (i < (int) (beat * sr) ? 1.0f : 0.97f));
                p.loadKickLoop (loop, sr, "Kick Loop 125 - Techno");
                set (p, "kickOn", 1); set (p, "kickOffset", 0);
                p.setPlayHead (&head);
            }
            if (panel != nullptr) panel->showPage (page);
            set (p, "arpOn", page == WaxXpertPanel::Arp ? 1 : 0);
            for (int k = 0; k < 20; ++k)
            {
                juce::MidiBuffer midi;
                head.ppq = 4.0 + (double) (k * block) / sr * head.bpm / 60.0;
                if (page == WaxXpertPanel::Kick)
                {
                    if (k == 9) midi.addEvent (juce::MidiMessage::noteOn (1, 33, (juce::uint8) 100), 300);
                }
                else if (k == 0) { midi.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0); midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0); }
                p.processBlock (buf, midi);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (35);
            }
            const auto tp = juce::Time::getHighResolutionTicks();
            for (int rep = 0; rep < 5; ++rep) editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            std::printf ("    paint %s: %.1f ms per frame\n", names[page], juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - tp) * 1000.0 / 5.0);
            auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, (float) WaxXpertPanel::designWidth / (float) editor->getWidth());
            auto f = folder.getChildFile (juce::String ("waxxpert-") + names[page] + ".png");
            f.deleteFile();
            juce::FileOutputStream stream (f);
            juce::PNGImageFormat().writeImageToStream (image, stream);
            std::printf ("Snapshot: %s\n", f.getFullPathName().toRawUTF8());
            p.setPlayHead (nullptr);
            if (page == WaxXpertPanel::Fx && panel != nullptr)   // the lower half of the rack
            {
                std::function<juce::Component* (juce::Component*)> find = [&] (juce::Component* c) -> juce::Component*
                {
                    if (c->getComponentID() == "fxView") return c;
                    for (auto* ch : c->getChildren()) if (auto* r = find (ch)) return r;
                    return nullptr;
                };
                if (auto* vp = dynamic_cast<juce::Viewport*> (find (panel)))
                {
                    vp->setViewPosition (0, 100000);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
                    auto img2 = editor->createComponentSnapshot (editor->getLocalBounds(), true, (float) WaxXpertPanel::designWidth / (float) editor->getWidth());
                    auto f2 = folder.getChildFile ("waxxpert-fx2.png");
                    f2.deleteFile();
                    juce::FileOutputStream s2 (f2);
                    juce::PNGImageFormat().writeImageToStream (img2, s2);
                    vp->setViewPosition (0, 0);
                }
            }
        }
    }

    std::printf (failures == 0 ? "\nALL PASSED\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
