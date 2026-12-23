#pragma once
// KICK LOCK: reads a kick loop (normally 8 hits, one per beat), builds a clean
// reference kick by averaging the hits, and extracts the phase of its
// fundamental. At each bass note-on the synth looks up where the kick is on the
// host timeline and starts its oscillators in phase with the kick's tail, so
// kick and bass add up instead of cancelling.
#include <JuceHeader.h>
#include <complex>
#include <vector>
#include <algorithm>
#include <cmath>

namespace wax::kick
{
    constexpr double refRate = 4000.0;                  // analysis grid (fundamental only)
    constexpr int overviewBins = 720;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    inline int nextPow2 (int n) { int p = 1; while (p < n) p <<= 1; return p; }

    /** In-place complex FFT (size power of two). JUCE scales the inverse by 1/N. */
    inline void fft (std::vector<std::complex<float>>& a, bool inverse)
    {
        const int n = (int) a.size();
        int order = 0; while ((1 << order) < n) ++order;
        juce::dsp::FFT f (order);
        std::vector<std::complex<float>> out ((size_t) n);
        f.perform (a.data(), out.data(), inverse);
        a.swap (out);
    }

    struct Reference
    {
        juce::String name;
        double loopSeconds = 0.0, beatSeconds = 0.5, loopBpm = 120.0;
        int loopBeats = 8;
        std::vector<double> onsetBeats;                 // detected hits, in beats from the loop start
        std::vector<float> overMin, overMax;            // loop overview for the display
        std::vector<float> kick;                        // averaged kick at refRate, onset at index pre
        int pre = 0;

        // fundamental analysis (same grid as kick)
        std::vector<float> fund, amp, phase, hz;        // phase unwrapped, cosine convention
        float tailHz = 0.0f, peakAmp = 0.0f, kickPeak = 0.0f;

        int hits() const noexcept               { return (int) onsetBeats.size(); }
        double lengthSeconds() const noexcept   { return (double) ((int) kick.size() - pre) / refRate; }

        //----------------------------------------------------------------------
        /** Seconds since the last kick hit at host position `beats` (quarter notes). -1 if none. */
        double secondsSinceHit (double beats, double bpm) const noexcept
        {
            if (onsetBeats.empty() || bpm <= 0.0) return -1.0;
            const double L = (double) loopBeats;
            double pos = std::fmod (beats, L);
            if (pos < 0.0) pos += L;
            double last = -1.0e9;
            for (auto b : onsetBeats) if (b <= pos + 1.0e-9) last = b;
            if (last < -1.0e8) last = onsetBeats.back() - L;   // before the first hit: wrap
            return (pos - last) * 60.0 / bpm;
        }

        /** Interpolated unwrapped fundamental phase (radians), amplitude and frequency at
            kick time t (seconds after the hit). */
        double phaseAt (double t) const noexcept
        {
            const double x = (double) pre + t * refRate;
            const int i = juce::jlimit (0, juce::jmax (0, (int) phase.size() - 2), (int) std::floor (x));
            const double f = juce::jlimit (0.0, 1.0, x - (double) i);
            return phase.empty() ? 0.0 : phase[(size_t) i] + f * (phase[(size_t) i + 1] - phase[(size_t) i]);
        }
        float hzAt (double t) const noexcept
        {
            const int i = pre + (int) (t * refRate);
            return i >= 0 && i < (int) hz.size() ? hz[(size_t) i] : 0.0f;
        }

        /** How much the kick at time t should steer a bass at bassHz (0..1):
              - inside the chosen window [from, to], with 3 ms soft edges
              - in proportion to the fundamental's level (relative to its peak)
              - only where the kick's own pitch is near the bass: the transient and the early
                pitch sweep (far above the bass) get ~0 weight however loud they are. */
        double weight (double t, double bassHz, double from, double to) const noexcept
        {
            if (t < from || t > to || peakAmp <= 0.0f) return 0.0;
            const double edge = 0.003;
            double g = 1.0;
            if (t - from < edge) g *= 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * (t - from) / edge);
            if (to - t < edge)   g *= 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * (to - t) / edge);
            const double a = (double) ampAt (t) / (double) peakAmp;
            const double sigma = juce::jmax (5.0, 0.2 * bassHz);
            const double d = ((double) hzAt (t) - bassHz) / sigma;
            return g * a * std::exp (-d * d);
        }

        /** Weighted sum of e^{i(phi_k(t) - 2 pi hz (t - t0))} over the window, from the note
            start t0 on. Its angle is the start phase (radians, cosine convention) a sinusoid at
            hz needs to follow the kick where it matters. If the note starts after the window,
            the tail right after the note is used instead (outside = true). */
        std::complex<double> correlate (double t0, double freq, double from, double to,
                                        double* weightOut = nullptr, bool* outside = nullptr) const noexcept
        {
            const double len = lengthSeconds();
            to = juce::jmin (to, len - 0.002);
            bool out = false;
            double a = juce::jmax (t0, from), b = to;
            if (b - a < 0.008) { out = true; a = t0; b = juce::jmin (len - 0.002, t0 + 0.12); from = a; to = b; }
            std::complex<double> s {};
            double w = 0.0;
            for (double t = a; t <= b; t += 2.0 / refRate)
            {
                const double k = weight (t, freq, from, to);
                if (k <= 1.0e-6) continue;
                s += std::polar (k, phaseAt (t) - twoPi * freq * (t - t0));
                w += k;
            }
            if (weightOut != nullptr) *weightOut = w;
            if (outside != nullptr) *outside = out;
            return s;
        }

        float ampAt (double t) const noexcept
        {
            const int i = pre + (int) (t * refRate);
            return i >= 0 && i < (int) amp.size() ? amp[(size_t) i] : 0.0f;
        }

        //----------------------------------------------------------------------
        /** Extracts the fundamental: band-limited analytic signal, zero phase. */
        void analyse()
        {
            const int len = (int) kick.size();
            fund.assign ((size_t) len, 0.0f); amp = fund; phase = fund; hz = fund;
            tailHz = 0.0f; peakAmp = 0.0f; kickPeak = 0.0f;
            if (len < 64) return;
            for (auto x : kick) kickPeak = juce::jmax (kickPeak, std::abs (x));

            const int N = nextPow2 (len * 2);
            std::vector<std::complex<float>> a ((size_t) N);
            for (int i = 0; i < len; ++i) a[(size_t) i] = kick[(size_t) i];
            fft (a, false);
            for (int k = 0; k < N; ++k)
            {
                if (k == 0 || k > N / 2) { a[(size_t) k] = 0.0f; continue; }
                const double f = (double) k * refRate / (double) N;
                double w = 1.0;
                if (f < 18.0) w = 0.0;
                else if (f < 28.0) w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * (f - 18.0) / 10.0);
                if (f > 300.0) w = 0.0;
                else if (f > 170.0) w *= 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * (f - 170.0) / 130.0);
                a[(size_t) k] *= (float) (2.0 * w);
            }
            fft (a, true);
            const float scale = 1.0f;
            double prev = 0.0, unwrap = 0.0;
            for (int i = 0; i < len; ++i)
            {
                const auto z = a[(size_t) i] * scale;
                fund[(size_t) i] = z.real();
                amp[(size_t) i] = std::abs (z);
                double p = std::arg (z);
                if (i > 0)
                {
                    double d = p - prev;
                    while (d > juce::MathConstants<double>::pi)  { d -= twoPi; unwrap -= twoPi; }
                    while (d < -juce::MathConstants<double>::pi) { d += twoPi; unwrap += twoPi; }
                }
                prev = p;
                phase[(size_t) i] = (float) (p + unwrap);
                peakAmp = juce::jmax (peakAmp, amp[(size_t) i]);
            }
            // instantaneous frequency, lightly smoothed
            for (int i = 1; i < len; ++i)
                hz[(size_t) i] = (float) ((phase[(size_t) i] - phase[(size_t) i - 1]) * refRate / twoPi);
            hz[0] = hz.size() > 1 ? hz[1] : 0.0f;
            std::vector<float> sm (hz);
            const int r = 12;
            for (int i = 0; i < len; ++i)
            {
                double s = 0; int c = 0;
                for (int j = juce::jmax (0, i - r); j <= juce::jmin (len - 1, i + r); ++j) { s += hz[(size_t) j]; ++c; }
                sm[(size_t) i] = (float) (s / c);
            }
            hz.swap (sm);
            // tail pitch: amplitude-weighted average once the sweep has settled (after 100 ms,
            // or after 40 ms for short kicks) while the tail is still loud
            double sw = 0, sf = 0;
            for (double from : { 0.1, 0.04 })
            {
                for (int i = pre + (int) (from * refRate); i < len; ++i)
                {
                    const double w = amp[(size_t) i];
                    if (w < peakAmp * 0.12f) continue;
                    sw += w * w; sf += w * w * hz[(size_t) i];
                }
                if (sw > 0) break;
            }
            tailHz = sw > 0 ? (float) (sf / sw) : 0.0f;
        }

        //----------------------------------------------------------------------
        static std::unique_ptr<Reference> fromBuffer (const juce::AudioBuffer<float>& buf, double sr, const juce::String& name)
        {
            const int len = buf.getNumSamples();
            if (len < (int) (sr * 0.2) || sr <= 0.0) return nullptr;
            std::vector<float> x ((size_t) len, 0.0f);
            const int chans = juce::jmax (1, buf.getNumChannels());
            for (int c = 0; c < buf.getNumChannels(); ++c)
            {
                const float* d = buf.getReadPointer (c);
                for (int i = 0; i < len; ++i) x[(size_t) i] += d[i] / (float) chans;
            }
            float peak = 0.0f;
            for (auto s : x) peak = juce::jmax (peak, std::abs (s));
            if (peak < 1.0e-5f) return nullptr;

            auto r = std::make_unique<Reference>();
            r->name = name;
            r->loopSeconds = (double) len / sr;

            // overview
            r->overMin.assign (overviewBins, 0.0f); r->overMax.assign (overviewBins, 0.0f);
            for (int b = 0; b < overviewBins; ++b)
            {
                const int a = (int) ((int64_t) b * len / overviewBins), e = juce::jmax (a + 1, (int) ((int64_t) (b + 1) * len / overviewBins));
                float mn = 0, mx = 0;
                for (int i = a; i < e && i < len; ++i) { mn = juce::jmin (mn, x[(size_t) i]); mx = juce::jmax (mx, x[(size_t) i]); }
                r->overMin[(size_t) b] = mn / peak; r->overMax[(size_t) b] = mx / peak;
            }

            // onsets: fast-attack envelope crossing a threshold, then a sample-exact refinement
            std::vector<int> onsets;
            {
                const float rel = (float) std::exp (-1.0 / (0.012 * sr));
                const int gap = (int) (0.12 * sr);
                float env = 0.0f;
                bool armed = true;
                int lastOn = -gap;
                for (int i = 0; i < len; ++i)
                {
                    env = juce::jmax (std::abs (x[(size_t) i]), env * rel);
                    if (! armed && env < peak * 0.15f) armed = true;
                    if (armed && env > peak * 0.4f && i - lastOn >= gap)
                    {
                        armed = false; lastOn = i;
                        const int a = juce::jmax (0, i - (int) (0.02 * sr)), e = juce::jmin (len, i + (int) (0.03 * sr));
                        float hp = 0.0f;
                        for (int j = a; j < e; ++j) hp = juce::jmax (hp, std::abs (x[(size_t) j]));
                        int on = i;
                        for (int j = a; j < e; ++j) if (std::abs (x[(size_t) j]) > hp * 0.2f) { on = j; break; }
                        onsets.push_back (on);
                    }
                }
            }
            if (onsets.empty()) return nullptr;

            // tempo: a trimmed loop of 8 beats gives it directly; otherwise the median spacing
            const double bpmLen = 60.0 * 8.0 / r->loopSeconds;
            double medianGap = 0.0;
            if (onsets.size() >= 2)
            {
                std::vector<int> g;
                for (size_t i = 1; i < onsets.size(); ++i) g.push_back (onsets[i] - onsets[i - 1]);
                std::sort (g.begin(), g.end());
                medianGap = (double) g[g.size() / 2] / sr;
            }
            if (bpmLen >= 50.0 && bpmLen <= 220.0) { r->beatSeconds = r->loopSeconds / 8.0; r->loopBeats = 8; }
            else
            {
                r->beatSeconds = medianGap > 0.05 ? medianGap : r->loopSeconds / 8.0;
                r->loopBeats = juce::jlimit (1, 64, juce::roundToInt (r->loopSeconds / r->beatSeconds));
            }
            r->loopBpm = 60.0 / r->beatSeconds;
            for (auto o : onsets) r->onsetBeats.push_back ((double) o / sr / r->beatSeconds);

            // average the hits (wrapping round the loop, as the loop plays in a DAW)
            int seg = (int) (1.5 * sr);
            for (size_t i = 0; i < onsets.size(); ++i)
            {
                const int next = i + 1 < onsets.size() ? onsets[i + 1] : onsets[0] + len;
                seg = juce::jmin (seg, next - onsets[i]);
            }
            const int preN = (int) (0.004 * sr);
            seg = juce::jmax (seg, (int) (0.05 * sr)) + preN;
            std::vector<float> avg ((size_t) seg, 0.0f);
            for (auto o : onsets)
                for (int i = 0; i < seg; ++i)
                {
                    int k = (o - preN + i) % len; if (k < 0) k += len;
                    avg[(size_t) i] += x[(size_t) k] / (float) onsets.size();
                }

            // band-limit to < 1 kHz and resample to the analysis grid
            {
                const int N = nextPow2 (seg * 2);
                std::vector<std::complex<float>> a ((size_t) N);
                for (int i = 0; i < seg; ++i) a[(size_t) i] = avg[(size_t) i];
                fft (a, false);
                for (int k = 0; k < N; ++k)
                {
                    const int kk = k <= N / 2 ? k : N - k;
                    const double f = (double) kk * sr / (double) N;
                    double w = f < 800.0 ? 1.0 : (f < 1200.0 ? 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * (f - 800.0) / 400.0) : 0.0);
                    a[(size_t) k] *= (float) w;
                }
                fft (a, true);
                const int outN = (int) ((double) seg / sr * refRate);
                r->kick.assign ((size_t) outN, 0.0f);
                for (int i = 0; i < outN; ++i)
                {
                    const double p = (double) i * sr / refRate;
                    const int i0 = (int) p; const float fr = (float) (p - i0);
                    const float s0 = a[(size_t) juce::jmin (i0, N - 1)].real(), s1 = a[(size_t) juce::jmin (i0 + 1, N - 1)].real();
                    r->kick[(size_t) i] = s0 + fr * (s1 - s0);
                }
                r->pre = (int) ((double) preN / sr * refRate);
            }
            r->analyse();
            return r;
        }

        static std::unique_ptr<Reference> fromFile (const juce::File& file)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
            if (rd == nullptr || rd->lengthInSamples <= 0) return nullptr;
            const int n = (int) std::min<long long> ((long long) rd->lengthInSamples, (long long) (rd->sampleRate * 60.0));
            juce::AudioBuffer<float> b ((int) juce::jmin (2u, rd->numChannels), n);
            rd->read (&b, 0, n, 0, true, true);
            return fromBuffer (b, rd->sampleRate, file.getFileNameWithoutExtension());
        }

        //----------------------------------------------------------------------
        juce::String toString() const
        {
            juce::MemoryOutputStream m;
            m.writeInt (1);
            m.writeString (name);
            m.writeDouble (loopSeconds); m.writeDouble (beatSeconds); m.writeDouble (loopBpm);
            m.writeInt (loopBeats); m.writeInt (pre);
            m.writeInt ((int) onsetBeats.size()); for (auto b : onsetBeats) m.writeDouble (b);
            auto vec = [&m] (const std::vector<float>& v) { m.writeInt ((int) v.size()); for (auto f : v) m.writeFloat (f); };
            vec (overMin); vec (overMax); vec (kick);
            return m.getMemoryBlock().toBase64Encoding();
        }

        static std::unique_ptr<Reference> fromString (const juce::String& s)
        {
            juce::MemoryBlock mb;
            if (s.isEmpty() || ! mb.fromBase64Encoding (s)) return nullptr;
            juce::MemoryInputStream in (mb, false);
            if (in.readInt() != 1) return nullptr;
            auto r = std::make_unique<Reference>();
            r->name = in.readString();
            r->loopSeconds = in.readDouble(); r->beatSeconds = in.readDouble(); r->loopBpm = in.readDouble();
            r->loopBeats = juce::jlimit (1, 64, in.readInt()); r->pre = in.readInt();
            const int nb = in.readInt();
            if (nb < 0 || nb > 4096) return nullptr;
            for (int i = 0; i < nb; ++i) r->onsetBeats.push_back (in.readDouble());
            auto vec = [&in] (std::vector<float>& v) { const int n = in.readInt(); if (n < 0 || n > 1 << 20) return false; v.resize ((size_t) n); for (auto& f : v) f = in.readFloat(); return true; };
            if (! vec (r->overMin) || ! vec (r->overMax) || ! vec (r->kick)) return nullptr;
            if (r->kick.size() < 64) return nullptr;
            r->analyse();
            return r;
        }
    };

    //==========================================================================
    /** Phase (radians, cosine convention) of the first harmonic of a single cycle: x(p) ~ cos (2 pi p + angle). */
    inline std::complex<double> firstHarmonic (const float* cycle, int n)
    {
        std::complex<double> s {};
        for (int i = 0; i < n; ++i)
            s += std::polar ((double) cycle[i], -twoPi * (double) i / (double) n);
        return s;
    }

    inline juce::String noteName (float hzIn)
    {
        if (hzIn <= 0.0f) return "-";
        const double m = 69.0 + 12.0 * std::log2 (hzIn / 440.0);
        const int r = juce::roundToInt (m);
        const int cents = juce::roundToInt ((m - r) * 100.0);
        return juce::MidiMessage::getMidiNoteName (r, true, true, 3) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + juce::String (cents) + "c");
    }
}
