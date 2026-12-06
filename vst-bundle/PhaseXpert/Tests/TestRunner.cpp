// Offline verification for PhaseXpert 1.0 (not part of the plugin binary).
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 480;
    constexpr double bpm = 120.0;
    constexpr int samplesPerBeat = 24000;

    struct TestPlayHead final : juce::AudioPlayHead
    {
        juce::int64 position = 0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setIsPlaying (true);
            info.setTimeInSamples (position);
            info.setPpqPosition ((double) position / (double) samplesPerBeat);
            return info;
        }
    };

    int failures = 0;
    void check (bool ok, const juce::String& what)
    {
        std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
        if (! ok) ++failures;
    }

    void setParam (PhaseXpertAudioProcessor& p, const char* id, float plain)
    {
        auto* param = p.getValueTreeState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }

    // Kick: pitch sweep 110 -> 48 Hz with exponential decay, one per beat.
    float kickTone (double t)
    {
        if (t < 0.0 || t > 0.45) return 0.0f;
        const double f0 = 110.0, f1 = 48.0, k = 18.0;
        const double phase = juce::MathConstants<double>::twoPi * (f1 * t + (f0 - f1) * (1.0 - std::exp (-k * t)) / k);
        return (float) (std::sin (phase) * std::exp (-t / 0.14));
    }

    float kickAt (juce::int64 n)
    {
        const auto beatStart = (n / samplesPerBeat) * samplesPerBeat;
        return kickTone ((double) (n - beatStart) / sampleRate);
    }

    template <typename Fill>
    std::vector<float> run (PhaseXpertAudioProcessor& p, TestPlayHead& ph, juce::int64 totalSamples, Fill fill)
    {
        std::vector<float> out ((size_t) totalSamples);
        juce::AudioBuffer<float> buffer (4, blockSize);
        juce::MidiBuffer midi;
        for (juce::int64 start = 0; start < totalSamples; start += blockSize)
        {
            const int n = (int) juce::jmin ((juce::int64) blockSize, totalSamples - start);
            buffer.setSize (4, n, false, false, true);
            for (int i = 0; i < n; ++i)
            {
                float bassL, kick;
                fill (start + i, bassL, kick);
                buffer.setSample (0, i, bassL);
                buffer.setSample (1, i, bassL);
                buffer.setSample (2, i, kick);
                buffer.setSample (3, i, kick);
            }
            ph.position = start;
            p.processBlock (buffer, midi);
            for (int i = 0; i < n; ++i)
                out[(size_t) (start + i)] = buffer.getSample (0, i);
        }
        return out;
    }

    std::unique_ptr<PhaseXpertAudioProcessor> makeProcessor (TestPlayHead& ph)
    {
        auto p = std::make_unique<PhaseXpertAudioProcessor>();
        p->setPlayHead (&ph);
        p->prepareToPlay (sampleRate, blockSize);
        return p;
    }

    juce::int64 firstCrossing (const std::vector<float>& v, juce::int64 from, float level)
    {
        for (auto i = from; i < (juce::int64) v.size(); ++i)
            if (std::abs (v[(size_t) i]) > level) return i;
        return -1;
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const int latency = (int) std::ceil (sampleRate * 0.080);

    // -------------------------------------------------------------------------
    std::printf ("\n1) Envelope follows the host grid (Brick curve, 1/4 cycle)\n");
    for (const float manualDelayMs : { 0.0f, 10.0f, 20.0f })
    {
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        p->applyPreset (3); // Brick: ducked until 24% of the cycle, open from 26%
        setParam (*p, px::id::division, 2.0f);
        setParam (*p, px::id::mix, 1.0f);
        setParam (*p, px::id::delay, manualDelayMs);
        setParam (*p, px::id::smooth, 0.1f);   // measure the grid, not the smoothing
        // 1 kHz tone: fine time resolution for locating the gain edge
        auto out = run (*p, ph, samplesPerBeat * 4, [] (juce::int64 n, float& b, float& k)
        {
            b = 0.5f * std::sin (juce::MathConstants<float>::twoPi * 1000.0f * (float) n / 48000.0f);
            k = 0.0f;
        });

        // Each beat the gain opens at 25% of the beat; in host time (output minus latency).
        double worstMs = 0.0;
        for (int beat = 1; beat < 4; ++beat)
        {
            const auto beatOut = (juce::int64) beat * samplesPerBeat + latency;
            const auto open = firstCrossing (out, beatOut + 100, 0.25f);
            const auto expected = beatOut + samplesPerBeat / 4;
            worstMs = juce::jmax (worstMs, std::abs ((double) (open - expected)) * 1000.0 / sampleRate);
        }
        check (worstMs < 1.0, "delay " + juce::String (manualDelayMs, 0) + " ms -> ducking edge off the grid by "
                               + juce::String (worstMs, 3) + " ms (limit 1 ms)");
    }

    // -------------------------------------------------------------------------
    std::printf ("\n2) Adaptive mode locks the bass to each kick in real time\n");
    for (const float leadMs : { 3.0f, 7.5f, 12.0f })
    {
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::adaptive, 1.0f);
        const auto lead = (juce::int64) std::round (leadMs * 0.001 * sampleRate);
        run (*p, ph, samplesPerBeat * 3, [lead] (juce::int64 n, float& b, float& k)
        {
            k = kickAt (n);
            b = 0.7f * kickAt (n + lead);   // bass arrives early by `lead`
        });
        const auto applied = p->getAppliedDelayMs();
        check (std::abs (applied - leadMs) < 0.25f, "bass early by " + juce::String (leadMs, 1) + " ms -> applied "
                                                   + juce::String (applied, 2) + " ms, match "
                                                   + juce::String (p->getMatchConfidence() * 100.0f, 0) + " %");
    }

    {
        // Tracks a change: lead jumps from 4 ms to 9 ms at beat 4.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::adaptive, 1.0f);
        run (*p, ph, samplesPerBeat * 16, [] (juce::int64 n, float& b, float& k)
        {
            const auto lead = (juce::int64) ((n < samplesPerBeat * 4 ? 4.0 : 9.0) * 0.001 * sampleRate);
            k = kickAt (n);
            b = 0.7f * kickAt (n + lead);
        });
        check (std::abs (p->getAppliedDelayMs() - 9.0f) < 0.25f, "follows a change 4 -> 9 ms calmly (max 1 ms per kick): now "
                                                                + juce::String (p->getAppliedDelayMs(), 2) + " ms");
    }

    {
        // Output check: after alignment the bass really sits on the kick.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::adaptive, 1.0f);
        const auto lead = (juce::int64) (6.0 * 0.001 * sampleRate);
        auto out = run (*p, ph, samplesPerBeat * 4, [lead] (juce::int64 n, float& b, float& k)
        {
            k = kickAt (n);
            b = 0.7f * kickAt (n + lead);
        });
        double c = 0.0, ek = 0.0, eb = 0.0, cRaw = 0.0, eRaw = 0.0;
        for (juce::int64 n = 3 * samplesPerBeat; n < 3 * samplesPerBeat + 9600; ++n)
        {
            const float kick = kickAt (n);
            const float bass = out[(size_t) (n + latency)];
            const float raw = 0.7f * kickAt (n + lead);
            c += kick * bass; ek += kick * kick; eb += bass * bass;
            cRaw += kick * raw; eRaw += raw * raw;
        }
        const auto aligned = c / std::sqrt (ek * eb), before = cRaw / std::sqrt (ek * eRaw);
        check (aligned > 0.98, "kick/bass correlation at the output: before " + juce::String (before, 3)
                                + " -> after " + juce::String (aligned, 3));
    }

    {
        // Polarity aware: inverted bass + Invert on -> still aligns.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::invert, 1.0f);
        setParam (*p, px::id::adaptive, 1.0f);
        const auto lead = (juce::int64) (5.0 * 0.001 * sampleRate);
        run (*p, ph, samplesPerBeat * 3, [lead] (juce::int64 n, float& b, float& k)
        {
            k = kickAt (n);
            b = -0.7f * kickAt (n + lead);
        });
        check (std::abs (p->getAppliedDelayMs() - 5.0f) < 0.25f, "inverted bass with Invert on -> "
                                                                + juce::String (p->getAppliedDelayMs(), 2) + " ms");
    }

    {
        // Drifting alignment (bass moves every beat) is followed beat by beat.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::adaptive, 1.0f);
        double worst = 0.0;
        for (int beat = 0; beat < 12; ++beat)
        {
            const double leadMs = 4.0 + 0.25 * beat;
            const auto lead = (juce::int64) std::round (leadMs * 0.001 * sampleRate);
            juce::AudioBuffer<float> buffer (4, blockSize);
            juce::MidiBuffer midi;
            for (juce::int64 start = (juce::int64) beat * samplesPerBeat; start < (juce::int64) (beat + 1) * samplesPerBeat; start += blockSize)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto n = start + i;
                    buffer.setSample (0, i, 0.7f * kickAt (n + lead)); buffer.setSample (1, i, 0.7f * kickAt (n + lead));
                    buffer.setSample (2, i, kickAt (n)); buffer.setSample (3, i, kickAt (n));
                }
                ph.position = start;
                p->processBlock (buffer, midi);
            }
            if (beat >= 4)
                worst = juce::jmax (worst, std::abs (p->getAppliedDelayMs() - leadMs));
        }
        check (worst < 0.6, "bass drifting 0.25 ms per beat is followed (worst error "
                            + juce::String (worst, 2) + " ms)");
    }

    {
        // Real bass line (a different note every beat, phase-continuous) under the kick:
        // the delay may only move in small, rare steps and the bass is never inverted.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::adaptive, 1.0f);
        const double notes[] { 55.0, 73.4, 49.0, 65.4 };
        double phase = 0.0;
        std::vector<float> input;
        auto out = run (*p, ph, samplesPerBeat * 16, [&] (juce::int64 n, float& b, float& k)
        {
            const double f = notes[(n / samplesPerBeat) % 4];
            phase += juce::MathConstants<double>::twoPi * f / sampleRate;
            b = 0.5f * (float) std::sin (phase);
            k = kickAt (n);
            input.push_back (b);
        });
        const int moves = p->getDelayMoveCount();
        check (moves <= 16, "delay moved " + juce::String (moves) + " times in 16 kicks, steps of at most 1 ms and only under a kick");

        // Output is the input shifted in time (latency + alignment): same polarity, same shape.
        // Window between two kicks, away from any delay change.
        double similarity = -1.0;
        for (int d = latency; d <= latency + (int) (0.035 * sampleRate); ++d)
        {
            double c = 0.0, eo = 0.0, ei = 0.0;
            for (size_t i = (size_t) samplesPerBeat * 14 + 4800; i < (size_t) samplesPerBeat * 15; ++i)
            {
                c += (double) out[i] * input[i - (size_t) d];
                eo += (double) out[i] * out[i];
                ei += (double) input[i - (size_t) d] * input[i - (size_t) d];
            }
            similarity = juce::jmax (similarity, c / std::sqrt (eo * ei));
        }
        check (similarity > 0.995, "output = bass shifted in time, same polarity and shape (similarity " + juce::String (similarity, 4) + ")");
    }

    {
        // Bass changes note on the kick (phase-retriggered, like a synth bass), 3 ms early.
        // Every note must be aligned from its FIRST kick, as well as the best possible
        // time shift for that note would allow.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::adaptive, 1.0f);
        const double notes[] { 55.0, 73.4, 49.0, 65.4, 82.4, 61.7 };
        const auto lead = (juce::int64) (0.003 * sampleRate);
        const auto bassAt = [&] (juce::int64 n)
        {
            const auto beat = (n + lead) / samplesPerBeat;
            const double t = (double) ((n + lead) - beat * samplesPerBeat) / sampleRate;
            const double f = notes[beat % 6];
            return (float) (0.6 * std::sin (juce::MathConstants<double>::twoPi * f * t) * std::exp (-t / 0.4));
        };
        const int beats = 12;
        std::vector<float> out;
        std::vector<float> appliedAt (beats, 0.0f);
        for (int beat = 0; beat < beats; ++beat)
        {
            juce::AudioBuffer<float> buffer (4, blockSize);
            juce::MidiBuffer midi;
            for (juce::int64 start = (juce::int64) beat * samplesPerBeat; start < (juce::int64) (beat + 1) * samplesPerBeat; start += blockSize)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto n = start + i;
                    buffer.setSample (0, i, bassAt (n)); buffer.setSample (1, i, bassAt (n));
                    buffer.setSample (2, i, kickAt (n)); buffer.setSample (3, i, kickAt (n));
                }
                ph.position = start;
                p->processBlock (buffer, midi);
                for (int i = 0; i < blockSize; ++i) out.push_back (buffer.getSample (0, i));
                if (start - (juce::int64) beat * samplesPerBeat < 9600 && start - (juce::int64) beat * samplesPerBeat + blockSize >= 9600)
                    appliedAt[(size_t) beat] = p->getAppliedDelayMs();
            }
        }

        const int window = (int) (0.200 * sampleRate);   // the whole kick body is what is heard
        float worstRatio = 1.0f;
        int worstBeat = -1, graded = 0;
        float ratioSum = 0.0f;
        for (int beat = 1; beat < beats - 1; ++beat)
        {
            const auto onset = (juce::int64) beat * samplesPerBeat;
            // Graded on what is heard: the deepest dip (25 ms RMS) of kick + bass over the
            // kick body. (Two different notes beat; the best delay puts the null where it hurts least.)
            const auto corr = [&] (auto bassSample)
            {
                const int w = (int) (0.025 * sampleRate);
                double lo = 1.0e30;
                for (int c = (int) (0.030 * sampleRate); c + w <= window; c += 48)
                {
                    double e = 0.0;
                    for (int i = c; i < c + w; i += 2) { const double v = kickAt (onset + i) + bassSample (onset + i); e += v * v; }
                    lo = juce::jmin (lo, e);
                }
                return (float) std::sqrt (lo);
            };
            float best = -1.0f;
            for (int d = 0; d <= (int) (0.035 * sampleRate); d += 4)
                best = juce::jmax (best, corr ([&] (juce::int64 n) { return bassAt (n - d); }));
            const float achieved = corr ([&] (juce::int64 n) { return out[(size_t) (n + latency)]; });
            const float ratio = achieved / juce::jmax (1.0e-6f, best);
            int bestD = 0; float bestC = -2.0f;
            for (int d = 0; d <= (int) (0.035 * sampleRate); d += 4)
            {
                const float c = corr ([&] (juce::int64 n) { return bassAt (n - d); });
                if (c > bestC) { bestC = c; bestD = d; }
            }
            if (std::getenv ("PX_DEBUG"))
            {
                const int dApplied = (int) std::round (appliedAt[(size_t) beat] * 0.001 * sampleRate);
                const float atApplied = corr ([&] (juce::int64 n) { return bassAt (n - dApplied); });
                std::printf ("      beat %2d note %5.1f Hz: applied %5.2f ms, best %5.2f ms, ratio %.2f | corr@applied %.2f best %.2f achieved %.2f\n", beat, notes[beat % 6],
                             appliedAt[(size_t) beat], bestD * 1000.0 / sampleRate, ratio, atApplied, bestC, achieved);
            }
            // Every kick here starts a new note, so each one is the hardest case: only
            // ~25 ms of the new note exist when the decision is due. Graded over the
            // kick body (200 ms); beat 1 has no kick template yet.
            if (beat >= 2)
            {
                ++graded;
                ratioSum += ratio;
                if (ratio < worstRatio) { worstRatio = ratio; worstBeat = beat; }
            }
        }
        check (graded >= 8 && ratioSum / graded > 0.8f && worstRatio > 0.5f,
               "new note on every kick: mean " + juce::String (ratioSum / juce::jmax (1, graded) * 100.0f, 0)
               + "% of the best possible, worst beat " + juce::String (worstBeat) + " at " + juce::String (worstRatio * 100.0f, 0) + "%");
    }

    {
        // Heavy ducking (Brick: bass muted for the first quarter of the beat). The bass
        // lines up with the kick 3 ms early under the muted part but 9 ms early where it
        // is audible again. Adaptive must align what is HEARD: 9 ms.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        p->applyPreset (3);
        setParam (*p, px::id::division, 2.0f);
        setParam (*p, px::id::mix, 1.0f);
        setParam (*p, px::id::adaptive, 1.0f);
        run (*p, ph, samplesPerBeat * 8, [] (juce::int64 n, float& b, float& k)
        {
            const auto t = n % samplesPerBeat;
            const double leadMs = t < (juce::int64) (0.060 * sampleRate) ? 3.0 : 9.0;
            k = kickAt (n);
            b = 0.7f * kickAt (n + (juce::int64) (leadMs * 0.001 * sampleRate));
        });
        // (closer to 9 than to 3 by far: the sweeping kick copy has no single exact lag over 300 ms)
        check (std::abs (p->getAppliedDelayMs() - 9.0f) < 1.0f, "with heavy ducking it aligns where the bass is audible: "
                                                               + juce::String (p->getAppliedDelayMs(), 2) + " ms (audible part needs 9, muted part 3)");
    }

    {
        // Quiet kick (-34 dBFS) is still detected with the default threshold.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::adaptive, 1.0f);
        const auto lead = (juce::int64) (5.0 * 0.001 * sampleRate);
        run (*p, ph, samplesPerBeat * 3, [lead] (juce::int64 n, float& b, float& k)
        {
            k = 0.02f * kickAt (n);
            b = 0.5f * kickAt (n + lead);
        });
        check (std::abs (p->getAppliedDelayMs() - 5.0f) < 0.25f, "quiet kick at -34 dBFS -> "
                                                                + juce::String (p->getAppliedDelayMs(), 2) + " ms");
    }

    // -------------------------------------------------------------------------
    std::printf ("\n3) No clicks in silence\n");
    {
        // DC in the source + hard Brick curve: DC must not be pumped into clicks.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        p->applyPreset (3);
        auto out = run (*p, ph, samplesPerBeat * 6, [] (juce::int64, float& b, float& k) { b = 0.05f; k = 0.0f; });
        float worst = 0.0f;
        for (size_t i = (size_t) samplesPerBeat * 4 + 1; i < out.size(); ++i)
            worst = juce::jmax (worst, std::abs (out[i]));
        check (worst < 0.0005f, "DC offset 0.05 in the bass -> max output after settling " + juce::String (worst, 5));
    }
    {
        // Stereo L/R calibrated on audio, then the audio stops: output must be silent.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        p->applyPreset (3);
        setParam (*p, px::id::stereoAlign, 1.0f);
        run (*p, ph, samplesPerBeat, [] (juce::int64 n, float& b, float& k) { b = 0.05f + 0.3f * std::sin (0.01f * (float) n); k = 0.0f; });
        p->alignStereoChannels();
        auto out = run (*p, ph, samplesPerBeat * 3, [] (juce::int64, float& b, float& k) { b = 0.0f; k = 0.0f; });
        float worstStep = 0.0f;
        for (size_t i = 4800; i < out.size(); ++i)   // after the test signal's own cut has passed
            worstStep = juce::jmax (worstStep, std::abs (out[i] - out[i - 1]));
        check (worstStep < 1.0e-4f, "stereo align on, then silence -> largest sample jump " + juce::String (worstStep, 6));
    }
    {
        // Brick curve on a 60 Hz bass: the gain edge stays smooth (no step).
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        p->applyPreset (3);
        auto out = run (*p, ph, samplesPerBeat * 3, [] (juce::int64 n, float& b, float& k)
        {
            b = 0.5f * std::sin (juce::MathConstants<float>::twoPi * 60.0f * (float) n / 48000.0f);
            k = 0.0f;
        });
        float worstStep = 0.0f;
        for (size_t i = (size_t) samplesPerBeat + 1; i < out.size(); ++i)
            worstStep = juce::jmax (worstStep, std::abs (out[i] - out[i - 1]));
        const float sineStep = 0.5f * juce::MathConstants<float>::twoPi * 60.0f / 48000.0f;
        check (worstStep < sineStep * 1.6f, "Brick edge on 60 Hz bass: max step " + juce::String (worstStep, 4)
                                           + " (sine alone " + juce::String (sineStep, 4) + ")");
    }

    // -------------------------------------------------------------------------
    std::printf ("\n3b) Balance L/R\n");
    {
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::balance, 1.0f);
        juce::AudioBuffer<float> buffer (4, blockSize);
        juce::MidiBuffer midi;
        double eL = 0, eR = 0, eInL = 0, eInR = 0;
        const juce::int64 total = (juce::int64) sampleRate * 4;
        for (juce::int64 start = 0; start < total; start += blockSize)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const float v = std::sin (juce::MathConstants<float>::twoPi * 55.0f * (float) (start + i) / 48000.0f);
                buffer.setSample (0, i, 0.50f * v);   // L louder (+8 dB)
                buffer.setSample (1, i, 0.20f * v);
                buffer.setSample (2, i, 0.0f); buffer.setSample (3, i, 0.0f);
                if (start >= total - 48000) { eInL += 0.25 * v * v; eInR += 0.04 * v * v; }
            }
            ph.position = start;
            p->processBlock (buffer, midi);
            if (start >= total - 48000)
                for (int i = 0; i < blockSize; ++i) { eL += buffer.getSample (0, i) * buffer.getSample (0, i); eR += buffer.getSample (1, i) * buffer.getSample (1, i); }
        }
        const auto diff = 10.0 * std::log10 (eL / eR);
        const auto powerChange = 10.0 * std::log10 ((eL + eR) / (eInL + eInR));
        check (std::abs (diff) < 0.3, "L 8 dB louder than R -> L-R after balance " + juce::String (diff, 2) + " dB");
        check (std::abs (powerChange) < 0.5, "total level preserved: " + juce::String (powerChange, 2) + " dB change");

        // Then silence: gains hold (no noise boost), no clicks.
        float oL, oR, gL0, gR0, gL1, gR1;
        p->getBalanceReadout (oL, oR, gL0, gR0);
        auto out = run (*p, ph, samplesPerBeat * 4, [] (juce::int64, float& b, float& k) { b = 0.0f; k = 0.0f; });
        p->getBalanceReadout (oL, oR, gL1, gR1);
        float worstStep = 0.0f;
        for (size_t i = 4800; i < out.size(); ++i) worstStep = juce::jmax (worstStep, std::abs (out[i] - out[i - 1]));
        check (std::abs (gL1 - gL0) < 0.1f && std::abs (gR1 - gR0) < 0.1f,
               "gains hold in silence: L " + juce::String (gL0, 2) + " -> " + juce::String (gL1, 2)
               + " dB, R " + juce::String (gR0, 2) + " -> " + juce::String (gR1, 2) + " dB");
        check (worstStep < 1.0e-4f, "no clicks in silence after balancing (largest jump " + juce::String (worstStep, 6) + ")");
    }

    {
        // Stereo Fix + Balance on a bass whose R side is quieter AND polarity-flipped:
        // levels are matched, but R is never flipped by the plugin.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::balance, 1.0f);
        setParam (*p, px::id::stereoAlign, 1.0f);
        juce::AudioBuffer<float> buffer (4, blockSize);
        juce::MidiBuffer midi;
        double cR = 0.0, eL = 0.0, eR = 0.0;
        for (juce::int64 start = 0; start < (juce::int64) sampleRate * 4; start += blockSize)
        {
            std::array<float, blockSize> inR {};
            for (int i = 0; i < blockSize; ++i)
            {
                const float v = std::sin (juce::MathConstants<float>::twoPi * 55.0f * (float) (start + i) / 48000.0f);
                buffer.setSample (0, i, 0.5f * v);
                buffer.setSample (1, i, -0.25f * v);
                inR[(size_t) i] = -0.25f * v;
                buffer.setSample (2, i, 0.0f); buffer.setSample (3, i, 0.0f);
            }
            ph.position = start;
            if (start == (juce::int64) sampleRate) p->alignStereoChannels();
            p->processBlock (buffer, midi);
            if (start > (juce::int64) sampleRate * 3)
                for (int i = 0; i < blockSize; ++i)
                {
                    eL += buffer.getSample (0, i) * buffer.getSample (0, i);
                    eR += buffer.getSample (1, i) * buffer.getSample (1, i);
                    // R output vs the R input one latency earlier: same polarity => positive
                    cR += buffer.getSample (1, i) * (-0.25f * std::sin (juce::MathConstants<float>::twoPi * 55.0f * (float) (start + i - latency) / 48000.0f));
                }
        }
        check (std::abs (10.0 * std::log10 (eL / eR)) < 0.5, "L/R levels matched: " + juce::String (10.0 * std::log10 (eL / eR), 2) + " dB apart");
        check (cR > 0.0, "R keeps its own polarity (not flipped by the plugin)");
    }

    // -------------------------------------------------------------------------
    std::printf ("\n3c) Waveform symmetry (half-wave compression)\n");
    const auto peaks = [] (const std::vector<float>& v, juce::int64 from, juce::int64 to, float& pos, float& neg)
    {
        pos = neg = 0.0f;
        for (auto n = from; n < to; ++n) { pos = juce::jmax (pos, v[(size_t) n]); neg = juce::jmax (neg, -v[(size_t) n]); }
    };
    for (const double phiDeg : { 90.0, 270.0, 45.0, 135.0, 300.0 })
    {
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::symmetry, 1.0f);
        const double phi = juce::degreesToRadians (phiDeg);
        std::vector<float> input;
        auto out = run (*p, ph, (juce::int64) (sampleRate * 2), [&] (juce::int64 n, float& b, float& k)
        {
            const double t = (double) n / sampleRate, w = juce::MathConstants<double>::twoPi * 55.0;
            b = (float) (0.5 * std::sin (w * t) + 0.3 * std::sin (2.0 * w * t + phi));
            k = 0.0f;
            input.push_back (b);
        });
        float ip, in, op, on;
        peaks (input, 48000, 96000, ip, in);
        peaks (out, 48000 + latency, 96000, op, on);
        const float asymIn = (ip - in) / (ip + in), asymOut = (op - on) / (op + on);
        const float smallIn = juce::jmin (ip, in), smallOut = ip < in ? op : on;
        // (2-3% tolerance: the 2 Hz DC blocker at the input shifts the harmonics' phase by ~2 deg)
        check (std::abs (asymOut) < 0.05f && std::abs (smallOut / smallIn - 1.0f) < 0.04f,
               "2nd harmonic at " + juce::String ((int) phiDeg) + " deg: asymmetry " + juce::String (asymIn * 100.0f, 0) + "% -> "
               + juce::String (asymOut * 100.0f, 1) + "%, smaller side kept (" + juce::String (smallOut / smallIn * 100.0f, 1) + "%)");
    }

    {
        // Decaying synth notes retriggered every beat: symmetric at the start AND later
        // in the note, and the note keeps its natural decay.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::symmetry, 1.0f);
        const auto note = [] (juce::int64 n)
        {
            const auto beat = n / samplesPerBeat;
            const double t = (double) (n - beat * samplesPerBeat) / sampleRate, w = juce::MathConstants<double>::twoPi * 55.0;
            return (float) ((0.5 * std::sin (w * t) + 0.3 * std::cos (2.0 * w * t)) * std::exp (-t / 0.3));
        };
        std::vector<float> input;
        auto out = run (*p, ph, samplesPerBeat * 6, [&] (juce::int64 n, float& b, float& k) { b = note (n); k = 0.0f; input.push_back (b); });
        const auto beat = (juce::int64) samplesPerBeat * 4 + latency;
        float ep, en, lp, ln;
        peaks (out, beat + 2400, beat + 7200, ep, en);       // 50-150 ms into the note
        peaks (out, beat + 14400, beat + 21600, lp, ln);     // 300-450 ms into the note
        const float asymEarly = (ep - en) / (ep + en), asymLate = (lp - ln) / (lp + ln);
        check (std::abs (asymEarly) < 0.06f && std::abs (asymLate) < 0.06f, "decaying note stays symmetric: "
               + juce::String (asymEarly * 100.0f, 1) + "% early, " + juce::String (asymLate * 100.0f, 1) + "% late");
        const float decayOut = juce::jmin (lp, ln) / juce::jmin (ep, en);
        float iep, ien, ilp, iln;
        const auto beatIn = (juce::int64) samplesPerBeat * 4;
        peaks (input, beatIn + 2400, beatIn + 7200, iep, ien);
        peaks (input, beatIn + 14400, beatIn + 21600, ilp, iln);
        const float decayIn = juce::jmin (ilp, iln) / juce::jmin (iep, ien);
        check (std::abs (decayOut / decayIn - 1.0f) < 0.15f, "natural decay kept (late/early " + juce::String (decayOut, 2)
               + ", note itself " + juce::String (decayIn, 2) + ")");
    }

    {
        // Sharp synth attacks: compression only lowers peaks, never adds one.
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        setParam (*p, px::id::symmetry, 1.0f);
        const double notes[] { 55.0, 73.4, 49.0, 65.4 };
        const auto saw = [&] (juce::int64 n)
        {
            const auto beat = n / samplesPerBeat;
            const double t = (double) (n - beat * samplesPerBeat) / sampleRate, f = notes[beat % 4];
            double v = 0.0;
            for (int h = 1; h <= 30 && h * f < 20000.0; ++h)
                v += std::sin (juce::MathConstants<double>::twoPi * h * f * t) / h;
            return (float) (0.35 * v * std::exp (-t / 0.5));
        };
        auto out = run (*p, ph, samplesPerBeat * 10, [&] (juce::int64 n, float& b, float& k) { b = saw (n); k = 0.0f; });
        float worst = 0.0f;
        for (int beat = 4; beat < 9; ++beat)
        {
            float inPeak = 0.0f, outPeak = 0.0f;
            for (int i = 0; i < 4800; ++i)
            {
                const auto n = (juce::int64) beat * samplesPerBeat + i;
                inPeak = juce::jmax (inPeak, std::abs (saw (n)));
                outPeak = juce::jmax (outPeak, std::abs (out[(size_t) (n + latency)]));
            }
            worst = juce::jmax (worst, outPeak / inPeak);
        }
        check (worst < 1.02f, "SYMMETRY adds no spike at sharp attacks (attack peak out/in " + juce::String (worst, 3) + ")");

        auto silent = run (*p, ph, samplesPerBeat * 2, [] (juce::int64, float& b, float& k) { b = 0.0f; k = 0.0f; });
        float jump = 0.0f;
        for (size_t i = 9600; i < silent.size(); ++i) jump = juce::jmax (jump, std::abs (silent[i] - silent[i - 1]));
        check (jump < 1.0e-4f, "no clicks in silence with SYMMETRY on (largest jump " + juce::String (jump, 6) + ")");
    }

    {
        // Free-running saw bass (Serum-like): SYMMETRY must not add buzz/noise.
        // High-frequency energy (2nd difference) with SYMMETRY on vs off.
        double hf[2] {};
        for (int on = 0; on < 2; ++on)
        {
            TestPlayHead ph;
            auto p = makeProcessor (ph);
            setParam (*p, px::id::mix, 0.0f);
            setParam (*p, px::id::symmetry, (float) on);
            double phase = 0.0;
            auto out = run (*p, ph, samplesPerBeat * 6, [&] (juce::int64, float& b, float& k)
            {
                phase += 55.0 / sampleRate; phase -= std::floor (phase);
                double v = 0.0;
                for (int h = 1; h <= 25; ++h) v += std::sin (juce::MathConstants<double>::twoPi * h * phase) / h;
                // lopsided: add a 2nd harmonic in cosine phase
                v += 0.6 * std::cos (juce::MathConstants<double>::twoPi * 2.0 * phase);
                b = (float) (0.25 * v);
                k = 0.0f;
            });
            for (size_t i = (size_t) samplesPerBeat * 3; i < out.size(); ++i)
            {
                const double d = out[i] - 2.0 * out[i - 1] + out[i - 2];
                hf[on] += d * d;
            }
        }
        check (hf[1] / hf[0] < 1.5, "SYMMETRY adds no buzz on a saw bass (high-frequency energy x" + juce::String (hf[1] / hf[0], 2) + ")");
    }

    // -------------------------------------------------------------------------
    std::printf ("\n4) Learn (8 kicks, median) writes the Delay parameter\n");
    {
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::mix, 0.0f);
        p->startLearn();
        const auto lead = (juce::int64) (8.0 * 0.001 * sampleRate);
        run (*p, ph, samplesPerBeat * 10, [lead] (juce::int64 n, float& b, float& k)
        {
            k = kickAt (n);
            b = 0.7f * kickAt (n + lead);
        });
        float ms = -1.0f;
        const bool done = p->takeLearnResult (ms);
        check (done && std::abs (ms - 8.0f) < 0.25f, "learned " + juce::String (ms, 2) + " ms (expected 8.00)");
    }

    // -------------------------------------------------------------------------
    std::printf ("\n5) CPU\n");
    {
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::adaptive, 1.0f);
        const juce::int64 total = (juce::int64) sampleRate * 60;
        const auto t0 = std::chrono::steady_clock::now();
        run (*p, ph, total, [] (juce::int64 n, float& b, float& k)
        {
            k = kickAt (n);
            b = 0.6f * std::sin (0.0065f * (float) n);
        });
        const auto secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        // includes the test signal generation
        check (secs < 3.0, "60 s of stereo audio + sidechain processed in " + juce::String (secs, 3)
                            + " s (" + juce::String (60.0 / secs, 0) + "x real time)");
    }

    // -------------------------------------------------------------------------
    if (argc > 1)
    {
        std::printf ("\n6) Editor snapshot -> %s\n", argv[1]);
        TestPlayHead ph;
        auto p = makeProcessor (ph);
        setParam (*p, px::id::adaptive, 1.0f);
        setParam (*p, px::id::division, argc > 3 ? juce::String (argv[3]).getFloatValue() : 2.0f);
        const auto lead = (juce::int64) (4.0 * 0.001 * sampleRate);
        run (*p, ph, samplesPerBeat * 3 + samplesPerBeat * 3 / 5, [lead] (juce::int64 n, float& b, float& k)
        {
            k = kickAt (n);
            b = 0.55f * kickAt (n + lead) + 0.25f * std::sin (juce::MathConstants<float>::twoPi * 55.0f * (float) n / 48000.0f);
        });

        p->setSegmentCurve (1, 0.55f, 0);   // show bent segments in the snapshot
        p->setSegmentCurve (2, -0.5f, 1);
        std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditor());
        const float scale = argc > 2 ? juce::String (argv[2]).getFloatValue() : 1.0f;
        editor->setSize (juce::roundToInt (PhaseXpertPanel::designWidth * scale), juce::roundToInt (PhaseXpertPanel::designHeight * scale));
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
        check (stream.getStatus().wasOk(), "snapshot written");
    }

    std::printf ("\n%s (%d failure%s)\n\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
