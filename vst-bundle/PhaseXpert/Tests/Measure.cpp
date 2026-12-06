// Measures adaptive alignment per bass note and half-wave symmetry.
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <cstdio>

namespace
{
    constexpr double sr = 48000.0;
    constexpr int block = 480, beat = 24000;   // 120 BPM

    struct PH final : juce::AudioPlayHead
    {
        juce::int64 pos = 0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo i; i.setBpm (120.0); i.setIsPlaying (true); i.setTimeInSamples (pos);
            i.setPpqPosition ((double) pos / beat); return i;
        }
    };

    void setP (PhaseXpertAudioProcessor& p, const char* id, float v)
    { auto* q = p.getValueTreeState().getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }

    float kickTone (double t)
    {
        if (t < 0.0 || t > 0.45) return 0.0f;
        const double f0 = 110.0, f1 = 48.0, k = 18.0;
        const double ph = juce::MathConstants<double>::twoPi * (f1 * t + (f0 - f1) * (1.0 - std::exp (-k * t)) / k);
        return (float) (std::sin (ph) * std::exp (-t / 0.14));
    }

    // Runs the plugin; returns main-channel output.
    std::vector<float> run (PhaseXpertAudioProcessor& p, const std::vector<float>& bass, const std::vector<float>& kick)
    {
        PH ph; p.setPlayHead (&ph);
        std::vector<float> out (bass.size());
        juce::AudioBuffer<float> buf (4, block); juce::MidiBuffer m;
        for (size_t s = 0; s < bass.size(); s += block)
        {
            const int n = (int) juce::jmin ((size_t) block, bass.size() - s);
            buf.setSize (4, n, false, false, true);
            for (int i = 0; i < n; ++i)
            { buf.setSample (0, i, bass[s + i]); buf.setSample (1, i, bass[s + i]); buf.setSample (2, i, kick[s + i]); buf.setSample (3, i, kick[s + i]); }
            ph.pos = (juce::int64) s; p.processBlock (buf, m);
            for (int i = 0; i < n; ++i) out[s + i] = buf.getSample (0, i);
        }
        return out;
    }

    // Low-passed copy (what matters for kick/bass summing).
    std::vector<float> lowpass (const std::vector<float>& x)
    {
        juce::dsp::IIR::Filter<float> f1, f2;
        auto c = juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, 150.0);
        f1.coefficients = c; f2.coefficients = c;
        std::vector<float> y (x.size());
        for (size_t i = 0; i < x.size(); ++i) y[i] = f2.processSample (f1.processSample (x[i]));
        return y;
    }
}

int main (int argc, char**)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double notes[] { 41.2, 55.0, 49.0, 65.4, 36.7, 73.4, 46.2, 61.7 };
    const int kicksPerNote = 4, numNotes = 8;
    const int total = beat * (kicksPerNote * numNotes + 2);

    // ---------------- alignment
    {
        std::vector<float> kick ((size_t) total, 0.0f), bass ((size_t) total, 0.0f);
        for (int n = 0; n < total; ++n) kick[(size_t) n] = 0.8f * kickTone ((double) (n % beat) / sr);
        juce::Random rnd (7);
        for (int note = 0; note < numNotes; ++note)
        {
            const int start = juce::jmax (0, beat * (1 + note * kicksPerNote) - (std::getenv ("PX_ONKICK") != nullptr && *std::getenv ("PX_ONKICK") ? 0 : beat / 3));   // note starts a third of a beat before its first kick
            const int end = juce::jmin (total, start + beat * kicksPerNote);
            const double f = notes[note], phase0 = rnd.nextDouble() * 6.283;
            for (int n = start; n < end; ++n)
            {
                const double t = (double) (n - start) / sr, w = juce::MathConstants<double>::twoPi * f * t + phase0;
                const double env = juce::jmin (1.0, t / 0.005) * juce::jmin (1.0, (double) (end - n) / 240.0);
                bass[(size_t) n] = (float) (0.5 * env * (std::sin (w) + 0.3 * std::sin (2.0 * w)));
            }
        }
        PhaseXpertAudioProcessor p;
        p.enableAllBuses();
        p.prepareToPlay (sr, block);
        setP (p, px::id::adaptive, 1.0f);
        const bool duck = std::getenv ("PX_MIX") != nullptr && *std::getenv ("PX_MIX");
        setP (p, px::id::mix, duck ? 1.0f : 0.0f);
        const bool flipOk = std::getenv ("PX_FLIP") != nullptr && *std::getenv ("PX_FLIP");
        if (flipOk) setP (p, px::id::autoPolarity, 1.0f);
        const auto out = run (p, bass, kick);
        const int L = p.getLatencySamples();
        // ducking gain in output time, measured with a 1 kHz probe (adaptive off, delay 0)
        std::vector<float> duckGain ((size_t) total, 1.0f);
        if (duck)
        {
            PhaseXpertAudioProcessor q; q.enableAllBuses(); q.prepareToPlay (sr, block);
            setP (q, px::id::mix, 1.0f);
            std::vector<float> probe ((size_t) total);
            for (int n = 0; n < total; ++n) probe[(size_t) n] = 0.5f * (float) std::sin (6.283185307 * 1000.0 * n / sr);
            const auto po = run (q, probe, kick);
            for (int n = 48; n + L + 48 < total; ++n)
            {
                float m = 0; for (int j = -24; j <= 24; ++j) m = juce::jmax (m, std::abs (po[(size_t) (n + L + j)]));
                duckGain[(size_t) n] = m / 0.5f;
            }
        }
        const auto kl = lowpass (kick), bl = lowpass (bass), ol = lowpass (out);

        std::printf ("ALIGNMENT  (achieved / best possible, 1.00 = ideal; window over the kick body)\n");
        std::printf ("note    kick1  kick2  kick3  kick4   | sum-energy loss vs ideal (dB)\n");
        double sumRatio = 0; int cnt = 0;
        for (int note = 0; note < numNotes; ++note)
        {
            std::printf ("%5.1fHz", notes[note]);
            juce::String loss, dbg;
            for (int k = 0; k < kicksPerNote; ++k)
            {
                const int on = beat * (1 + note * kicksPerNote + k);
                const int W = (int) (0.200 * sr), maxD = (int) (0.035 * sr);
                auto corrIn = [&] (int d) { double c = 0; for (int i = 0; i < W; ++i) c += (double) kl[(size_t) (on + i)] * duckGain[(size_t) (on + i)] * bl[(size_t) (on + i - d)]; return c; };
                double best = -1e9; int bestD = 0; for (int d = 0; d <= maxD; d += 4) { const double c = flipOk ? std::abs (corrIn (d)) : corrIn (d); if (c > best) { best = c; bestD = d; } }
                int effD = 0; double effC = -1e9;
                for (int d = 0; d <= maxD; ++d) { double c = 0; for (int i = 0; i < W; i += 2) c += (double) ol[(size_t) (on + i + L)] * bl[(size_t) (on + i - d)]; if (c > effC) { effC = c; effD = d; } }
                dbg << juce::String (bestD / 48.0, 1) << "/" << juce::String (effD / 48.0, 1) << " ";
                double got = 0; for (int i = 0; i < W; ++i) got += (double) kl[(size_t) (on + i)] * ol[(size_t) (on + i + L)];
                double ek = 0, eb = 0; for (int i = 0; i < W; ++i) { ek += kl[(size_t) (on + i)] * kl[(size_t) (on + i)]; eb += ol[(size_t) (on + i + L)] * ol[(size_t) (on + i + L)]; }
                const double idealSum = ek + eb + 2 * best, gotSum = ek + eb + 2 * got;
                std::printf ("  %5.2f", best > 0 ? got / best : 0.0);
                loss << juce::String (10.0 * std::log10 (juce::jmax (1e-9, gotSum) / idealSum), 1) << " ";
                if (k > 0) { sumRatio += best > 0 ? got / best : 0.0; ++cnt; }
            }
            std::printf ("   | %s | best/used ms %s\n", loss.toRawUTF8(), dbg.toRawUTF8());
        }
        std::printf ("mean (kicks 2-4): %.3f\n\n", sumRatio / cnt);
    }

    // ---------------- handover: kick tail -> bass (sum envelope dip), Classic ducking
    {
        std::printf ("HANDOVER  (deepest dip of kick+bass while the bass comes in, dB vs steady bass; plugin / best fixed delay)\n");
        const double fF = 43.65;
        auto kickF = [&] (double t)
        {
            if (t < 0.0 || t > 0.6) return 0.0f;
            const double f0 = 140.0, f1 = fF, k = 25.0;
            const double ph = juce::MathConstants<double>::twoPi * (f1 * t + (f0 - f1) * (1.0 - std::exp (-k * t)) / k);
            return (float) (0.9 * std::sin (ph) * std::exp (-t / 0.22));
        };
        for (double fb : { 43.65, 41.2, 49.0, 55.0, 58.27, 65.41 })
        {
            const int kicks = 6, total = beat * (kicks + 1);
            std::vector<float> kick ((size_t) total), bass ((size_t) total);
            double ph = 0.0;
            for (int n = 0; n < total; ++n)
            {
                kick[(size_t) n] = n >= beat ? kickF ((double) ((n - beat) % beat) / sr) : 0.0f;
                ph += fb / sr; ph -= std::floor (ph);
                bass[(size_t) n] = (float) (0.5 * (2.0 * ph - 1.0));         // saw
            }
            PhaseXpertAudioProcessor p; p.enableAllBuses(); p.prepareToPlay (sr, block);
            setP (p, px::id::adaptive, 1.0f); setP (p, px::id::mix, 1.0f);
            const bool flipOk = std::getenv ("PX_FLIP") != nullptr && *std::getenv ("PX_FLIP");
            if (flipOk) setP (p, px::id::autoPolarity, 1.0f);
            if (const char* lock = std::getenv ("PX_LOCK")) { setP (p, px::id::cycleLock, 1.0f); setP (p, px::id::cycleLockAmount, (float) std::atof (lock)); }
            const auto out = run (p, bass, kick);
            const int L = p.getLatencySamples();
            PhaseXpertAudioProcessor q; q.enableAllBuses(); q.prepareToPlay (sr, block);
            setP (q, px::id::mix, 1.0f);
            std::vector<float> probe ((size_t) total);
            for (int n = 0; n < total; ++n) probe[(size_t) n] = 0.5f * (float) std::sin (6.283185307 * 1000.0 * n / sr);
            const auto po = run (q, probe, kick);
            std::vector<float> duckG ((size_t) total, 1.0f);
            for (int n = 48; n + L + 48 < total; ++n)
            { float m = 0; for (int j = -24; j <= 24; ++j) m = juce::jmax (m, std::abs (po[(size_t) (n + L + j)])); duckG[(size_t) n] = m / 0.5f; }
            const auto bl = lowpass (bass), kl = lowpass (kick), ol = lowpass (out);
            const int win = (int) (sr / 40.0);   // 25 ms RMS window
            auto dip = [&] (int on, auto sumAt)
            {
                auto rms = [&] (int c) { double e = 0; for (int i = -win / 2; i < win / 2; ++i) { const double v = sumAt (c + i); e += v * v; } return std::sqrt (e / win); };
                double eb = 0; for (int i = 0; i < win; ++i) { const double v = bl[(size_t) (on + (int) (0.42 * sr) + i)]; eb += v * v; }
                double steady = std::sqrt (eb / win), lo = 1e9;   // the bass alone: same reference for every delay
                for (int c = on + (int) (0.03 * sr); c < on + (int) (0.33 * sr); c += 48) lo = juce::jmin (lo, rms (c));
                return 20.0 * std::log10 (lo / steady);
            };
            std::printf ("bass %5.1f Hz:", fb);
            for (int k = 2; k <= kicks; ++k)
            {
                const int on = beat * k;
                const double got = dip (on, [&] (int n) { return (double) kl[(size_t) n] + ol[(size_t) (n + L)]; });
                double best = -1e9; int bd = 0;
                for (int d = 0; d <= (int) (0.035 * sr); d += 24)
                for (double sg : { 1.0, -1.0 })
                {
                    if (sg < 0 && ! flipOk) continue;
                    const double v = dip (on, [&] (int n) { return (double) kl[(size_t) n] + sg * duckG[(size_t) n] * bl[(size_t) (n - d)]; });
                    if (v > best) { best = v; bd = d; }
                }
                std::printf ("  %5.1f/%5.1f", got, best);
                if (std::getenv ("PX_DEBUG"))
                {
                    if (fb > 58 && fb < 59 && k == 3) { FILE* f = std::fopen ("/tmp/claude-0/dump_me.txt", "w"); for (int i = on - 2400; i < on + (int) (0.4 * sr); ++i) std::fprintf (f, "%g %g %g\n", kl[(size_t) i], duckG[(size_t) i], bl[(size_t) i]); std::fclose (f); }
                    if (fb > 58 && fb < 59) { std::printf ("\n[pmean dB:"); for (int d = 0; d <= (int) (0.035 * sr); d += 120) { const int bl0 = 1200, hop = 300; double acc = 0; int nb = 0; for (int b0 = on - 48; b0 + bl0 <= on + (int) (0.35 * sr); b0 += hop) { double e = 0; for (int i = b0; i < b0 + bl0; ++i) { const double v = kl[(size_t) i] + duckG[(size_t) i] * bl[(size_t) (i - d)]; e += v * v; } e /= bl0; acc += 1.0 / (e * e); ++nb; } std::printf (" %.1f", -0.25 * 10.0 * std::log10 (acc / nb)); } std::printf ("]"); }
                    if (fb > 41 && fb < 42) { std::printf ("\n[measure dB:"); for (int d = 0; d <= (int) (0.035 * sr); d += 120) std::printf (" %.1f", dip (on, [&] (int n) { return (double) kl[(size_t) n] + duckG[(size_t) n] * bl[(size_t) (n - d)]; })); std::printf ("]\n"); }
                    const int da = (int) std::round ((k % 2 == 0 ? 6.9 : 0.0) * 48.0);
                    std::printf ("(bestD %.1f sim@%.1f %.1f)", bd / 48.0, da / 48.0, dip (on, [&] (int n) { return (double) kl[(size_t) n] + duckG[(size_t) n] * bl[(size_t) (n - da)]; }));
                }
            }
            std::printf ("   | delay %.1f ms\n", p.getAppliedDelayMs());
        }
    }

    // ---------------- symmetry
    std::printf ("SYMMETRY  (positive peak / negative peak; 1.00 = symmetric)\n");
    for (double f : { 41.2, 55.0, 82.4, 110.0 })
        for (int decay = 0; decay < 2; ++decay)
        {
            const int n = (int) sr * 3;
            std::vector<float> bass ((size_t) n), kick ((size_t) n, 0.0f);
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / sr, w = juce::MathConstants<double>::twoPi * f * t;
                const double env = decay ? std::exp (-(t - std::floor (t / 0.75) * 0.75) / 0.35) : 1.0;
                bass[(size_t) i] = (float) (0.4 * env * (std::sin (w) + 0.5 * std::sin (2.0 * w + 0.6) + 0.15 * std::sin (3.0 * w)));
            }
            PhaseXpertAudioProcessor p;
            p.enableAllBuses();
            p.prepareToPlay (sr, block);
            setP (p, px::id::mix, 0.0f);
            setP (p, px::id::symmetry, 1.0f);
            const auto out = run (p, bass, kick);
            auto ratio = [&] (const std::vector<float>& x, int from)
            {
                // ratio of + to - peaks per cycle, averaged (normalised per local cycle so decay does not bias)
                const int period = (int) (sr / f); double acc = 0; int c = 0;
                for (int s = from; s + period < n; s += period)
                {
                    float pmax = 0, nmax = 0;
                    for (int i = s; i < s + period; ++i) { pmax = juce::jmax (pmax, x[(size_t) i]); nmax = juce::jmax (nmax, -x[(size_t) i]); }
                    if (nmax > 0.01f) { acc += pmax / nmax; ++c; }
                }
                return c ? acc / c : 0.0;
            };
            // first two cycles after each note start (transient), input vs output
            auto firstCycles = [&] (const std::vector<float>& x, int lat)
            {
                const int period = (int) (sr / f); double acc = 0; int c = 0;
                for (double t0 = 0.75; t0 < 2.9; t0 += 0.75)
                    for (int k = 0; k < 2; ++k)
                    {
                        const int s0 = (int) (t0 * sr) + k * period + lat;
                        float pmax = 0, nmax = 0;
                        for (int i = s0; i < s0 + period && i < n; ++i) { pmax = juce::jmax (pmax, x[(size_t) i]); nmax = juce::jmax (nmax, -x[(size_t) i]); }
                        if (nmax > 0.01f) { acc += pmax / nmax; ++c; }
                    }
                return c ? acc / c : 0.0;
            };
            const int lat = p.getLatencySamples();
            std::printf ("%6.1f Hz %-9s in %.2f -> out %.2f", f, decay ? "decaying" : "steady", ratio (bass, (int) sr), ratio (out, (int) sr));
            if (decay) std::printf ("   | note start: in %.2f -> out %.2f", firstCycles (bass, 0), firstCycles (out, lat));
            std::printf ("\n");
        }
    return 0;
}
