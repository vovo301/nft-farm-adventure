#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// =============================================================================
// PhaseXpert 1.0 - shared DSP building blocks.
// Everything the audio thread and the editor must agree on (grid maths, curve
// evaluation) lives here, so the curve you see is exactly the curve you hear.
// =============================================================================
namespace px
{
    constexpr int maxShapePoints = 32;
    constexpr float minPointSpacing = 0.004f;

    // ---------------------------------------------------------------- grid ---
    inline const juce::StringArray& divisionNames()
    {
        static const juce::StringArray names { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32" };
        return names;
    }

    inline const juce::StringArray& gridNames()
    {
        static const juce::StringArray names { "1/4", "1/8", "1/16", "1/32", "1/64" };
        return names;
    }

    /** Length of one envelope cycle, in quarter-note beats. */
    inline float divisionBeats (int index) noexcept
    {
        static constexpr float values[] { 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f };
        return values[juce::jlimit (0, 5, index)];
    }

    /** Length of one grid cell, in quarter-note beats. */
    inline float gridBeats (int index) noexcept
    {
        static constexpr float values[] { 1.0f, 0.5f, 0.25f, 0.125f, 0.0625f };
        return values[juce::jlimit (0, 4, index)];
    }

    /** Number of grid cells inside one cycle. The editor draws exactly these
        lines and snaps exactly to them, so nodes always land on visible lines. */
    inline int gridSteps (int divisionIndex, int gridIndex) noexcept
    {
        return juce::jmax (1, juce::roundToInt (divisionBeats (divisionIndex) / gridBeats (gridIndex)));
    }

    // --------------------------------------------------------------- shape ---
    struct ShapeData
    {
        int count = 2;
        std::array<float, maxShapePoints> x {};
        std::array<float, maxShapePoints> y {};
        // Per segment (from point i to i+1): manual bend -1..1 (0 = automatic curve)
        // and its law: 0 = exponential, 1 = parabolic (power).
        std::array<float, maxShapePoints> curve {};
        std::array<int, maxShapePoints> curveType {};
    };

    /** Bent 0..1 ramp. Positive bend: slow start / fast end; negative: the opposite. */
    inline float bendRamp (float t, float bend, int type) noexcept
    {
        if (std::abs (bend) < 1.0e-3f)
            return t;
        if (type == 1)
        {
            const float p = 1.0f + 3.0f * std::abs (bend);         // bend 1/3 = true parabola
            return bend > 0.0f ? std::pow (t, p) : 1.0f - std::pow (1.0f - t, p);
        }
        const float k = 8.0f * bend;
        return (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);
    }

    /** y = 1 means clean (no ducking), y = 0 means fully ducked.
        Smooth mode uses a monotone cubic (Fritsch-Butland), so the curve never
        overshoots between nodes - what you draw is what is applied. */
    inline float evaluateShape (const ShapeData& s, float phase, bool linear) noexcept
    {
        const int n = juce::jlimit (2, maxShapePoints, s.count);
        if (phase <= s.x[0])            return s.y[0];
        if (phase >= s.x[(size_t) n - 1]) return s.y[(size_t) n - 1];

        int k = 0;
        while (k < n - 2 && phase > s.x[(size_t) k + 1])
            ++k;

        const float x0 = s.x[(size_t) k], x1 = s.x[(size_t) k + 1];
        const float y0 = s.y[(size_t) k], y1 = s.y[(size_t) k + 1];
        const float h = juce::jmax (1.0e-6f, x1 - x0);
        const float t = juce::jlimit (0.0f, 1.0f, (phase - x0) / h);

        if (std::abs (s.curve[(size_t) k]) >= 1.0e-3f)
            return y0 + (y1 - y0) * bendRamp (t, s.curve[(size_t) k], s.curveType[(size_t) k]);
        if (linear)
            return y0 + (y1 - y0) * t;

        auto secant = [&s] (int i) noexcept
        {
            return (s.y[(size_t) i + 1] - s.y[(size_t) i])
                   / juce::jmax (1.0e-6f, s.x[(size_t) i + 1] - s.x[(size_t) i]);
        };

        auto tangent = [&] (int i) noexcept -> float
        {
            if (i <= 0)     return secant (0);
            if (i >= n - 1) return secant (n - 2);
            const float d0 = secant (i - 1), d1 = secant (i);
            if (d0 * d1 <= 0.0f)
                return 0.0f;
            const float h0 = s.x[(size_t) i] - s.x[(size_t) i - 1];
            const float h1 = s.x[(size_t) i + 1] - s.x[(size_t) i];
            const float w1 = 2.0f * h1 + h0, w2 = h1 + 2.0f * h0;
            return (w1 + w2) / (w1 / d0 + w2 / d1);
        };

        // Clamp end tangents so single-segment ends cannot overshoot either.
        const float d = secant (k);
        auto m0 = tangent (k), m1 = tangent (k + 1);
        if (std::abs (d) > 0.0f)
        {
            m0 = juce::jlimit (-3.0f * std::abs (d), 3.0f * std::abs (d), m0);
            m1 = juce::jlimit (-3.0f * std::abs (d), 3.0f * std::abs (d), m1);
        }
        m0 *= h;
        m1 *= h;

        const float t2 = t * t, t3 = t2 * t;
        const float v = (2.0f * t3 - 3.0f * t2 + 1.0f) * y0
                      + (t3 - 2.0f * t2 + t) * m0
                      + (-2.0f * t3 + 3.0f * t2) * y1
                      + (t3 - t2) * m1;
        return juce::jlimit (0.0f, 1.0f, v);
    }

    inline const juce::StringArray& presetNames()
    {
        static const juce::StringArray names { "Classic", "Tight", "Short", "Brick", "Swell", "Flat" };
        return names;
    }

    /** Gain presets: start ducked on the beat, recover towards clean gain. */
    inline ShapeData makePreset (int index)
    {
        static const std::vector<std::vector<std::pair<float, float>>> presets
        {
            { { 0.0f, 0.0f }, { 0.06f, 0.04f }, { 0.30f, 0.62f }, { 0.55f, 0.92f }, { 1.0f, 1.0f } },   // Classic
            { { 0.0f, 0.0f }, { 0.10f, 0.30f }, { 0.22f, 0.92f }, { 0.35f, 1.0f },  { 1.0f, 1.0f } },   // Tight
            { { 0.0f, 0.10f }, { 0.06f, 0.55f }, { 0.125f, 1.0f }, { 1.0f, 1.0f } },                    // Short
            { { 0.0f, 0.0f }, { 0.24f, 0.0f }, { 0.26f, 1.0f },  { 1.0f, 1.0f } },                      // Brick
            { { 0.0f, 0.0f }, { 0.50f, 0.35f }, { 0.85f, 0.90f }, { 1.0f, 1.0f } },                     // Swell
            { { 0.0f, 1.0f }, { 1.0f, 1.0f } }                                                          // Flat
        };

        const auto& p = presets[(size_t) juce::jlimit (0, (int) presets.size() - 1, index)];
        ShapeData s;
        s.count = (int) p.size();
        for (size_t i = 0; i < p.size(); ++i)
        {
            s.x[i] = p[i].first;
            s.y[i] = p[i].second;
        }
        return s;
    }

    /** Sorts, clamps and de-duplicates nodes so the audio thread never sees
        an invalid shape (old sessions, hand-edited state, etc.). */
    inline ShapeData sanitiseShape (ShapeData s)
    {
        s.count = juce::jlimit (2, maxShapePoints, s.count);
        struct P { float x, y, c; int t; };
        std::array<P, maxShapePoints> pts {};
        for (int i = 0; i < s.count; ++i)
            pts[(size_t) i] = { juce::jlimit (0.0f, 1.0f, s.x[(size_t) i]),
                                juce::jlimit (0.0f, 1.0f, s.y[(size_t) i]),
                                juce::jlimit (-1.0f, 1.0f, s.curve[(size_t) i]),
                                s.curveType[(size_t) i] == 1 ? 1 : 0 };
        std::stable_sort (pts.begin(), pts.begin() + s.count, [] (const P& a, const P& b) { return a.x < b.x; });

        ShapeData out;
        out.count = 0;
        for (int i = 0; i < s.count; ++i)
        {
            if (out.count > 0 && pts[(size_t) i].x - out.x[(size_t) out.count - 1] < minPointSpacing)
                continue;
            out.x[(size_t) out.count] = pts[(size_t) i].x;
            out.y[(size_t) out.count] = pts[(size_t) i].y;
            out.curve[(size_t) out.count] = pts[(size_t) i].c;
            out.curveType[(size_t) out.count] = pts[(size_t) i].t;
            ++out.count;
        }
        if (out.count < 2)
            return makePreset (0);
        return out;
    }

    // ------------------------------------------------------------- filters ---
    struct Biquad
    {
        void setLowPass (double sampleRate, double frequency, double q) noexcept
        {
            const auto w0 = juce::MathConstants<double>::twoPi * frequency / sampleRate;
            const auto cosW = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
            const auto a0 = 1.0 + alpha;
            b0 = (float) (((1.0 - cosW) * 0.5) / a0);
            b1 = (float) ((1.0 - cosW) / a0);
            b2 = b0;
            a1 = (float) ((-2.0 * cosW) / a0);
            a2 = (float) ((1.0 - alpha) / a0);
        }

        void setHighPass (double sampleRate, double frequency, double q) noexcept
        {
            const auto w0 = juce::MathConstants<double>::twoPi * frequency / sampleRate;
            const auto cosW = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
            const auto a0 = 1.0 + alpha;
            b0 = (float) (((1.0 + cosW) * 0.5) / a0);
            b1 = (float) (-(1.0 + cosW) / a0);
            b2 = b0;
            a1 = (float) ((-2.0 * cosW) / a0);
            a2 = (float) ((1.0 - alpha) / a0);
        }

        float process (float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }

        void reset() noexcept { z1 = z2 = 0.0f; }

        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, z1 = 0.0f, z2 = 0.0f;
    };

    /** 4-point Hermite read from a power-of-two ring buffer.
        delay must be >= 2 samples (always true: PhaseXpert runs with lookahead). */
    inline float readHermite (const float* ring, int mask, int writePos, float delay) noexcept
    {
        const float rp = (float) writePos - delay;
        const float fl = std::floor (rp);
        const int i = (int) fl;
        const float f = rp - fl;
        const float xm1 = ring[(i - 1) & mask];
        const float x0  = ring[i & mask];
        const float x1  = ring[(i + 1) & mask];
        const float x2  = ring[(i + 2) & mask];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

    // ----------------------------------------------------------- cycle lock ---
    /**
        Real-time cycle lock. While the kick tail and the (ducked) bass are heard at
        similar levels, the bass delay is moved sample by sample so the bass cycles
        stay on top of the kick cycles (gradient of kick x bass towards in-phase).
        Two different notes only stay in step if the bass bends a little while they
        overlap: the bend is capped by Amount and only happens in the overlap; when
        the kick tail is gone the delay glides back to the normal alignment.

        Runs at input time, in the kick's own time axis (kick now vs. the bass sample
        that will be heard with it); the offsets are stored and read at output time.
    */
    class CycleLock
    {
    public:
        void prepare (double sampleRate, int ringSize)
        {
            sr = sampleRate;
            bassRing.assign ((size_t) ringSize, 0.0f);
            offsetRing.assign ((size_t) ringSize, 0.0f);
            mask = ringSize - 1;
            for (auto* f : { &kLp1, &bLp1 }) f->setLowPass (sampleRate, 160.0, 0.5412);
            for (auto* f : { &kLp2, &bLp2 }) f->setLowPass (sampleRate, 160.0, 1.3066);
            for (auto* f : { &kHp, &bHp })   f->setHighPass (sampleRate, 8.0, 0.5);
            const auto coef = [sampleRate] (double s) { return (float) (1.0 - std::exp (-1.0 / (sampleRate * s))); };
            envAttack = coef (0.002); envRelease = coef (0.020);
            gradSmooth = coef (0.004);
            velSmooth = coef (0.003);
            reset();
        }

        void reset() noexcept
        {
            for (auto* f : { &kLp1, &kLp2, &bLp1, &bLp2, &kHp, &bHp }) f->reset();
            std::fill (bassRing.begin(), bassRing.end(), 0.0f);
            std::fill (offsetRing.begin(), offsetRing.end(), 0.0f);
            position = 0; offset = velocity = grad = integral = 0.0f;
            kEnv = bEnv = dEnv = 0.0f;
        }

        /** kick/bass: raw input now. weight: how audible the bass is under the duck at
            this kick time. baseDelay: alignment delay in use. maxTotal: delay limit. */
        void process (float kick, float bass, float weight, float baseDelay, float amount, float maxTotal) noexcept
        {
            bass *= outputSign;
            const float k = kLp2.process (kLp1.process (kHp.process (kick)));
            const float bNow = bLp2.process (bLp1.process (bHp.process (bass)));
            bassRing[(size_t) (position & mask)] = bNow;

            const float d = juce::jlimit (3.0f, (float) mask - 4.0f, baseDelay + offset);
            const float b  = readHermite (bassRing.data(), (int) mask, (int) (position & mask), d);
            const float db = readHermite (bassRing.data(), (int) mask, (int) (position & mask), d - 0.5f)
                           - readHermite (bassRing.data(), (int) mask, (int) (position & mask), d + 0.5f);   // slope

            const auto follow = [this] (float& env, float x) { env += (x > env ? envAttack : envRelease) * (x - env); };
            follow (kEnv, std::abs (k));
            follow (bEnv, std::abs (b) * weight);
            follow (dEnv, std::abs (db));

            // Overlap: 1 when kick and heard bass are equally loud, 0 when one dominates.
            const float hi = juce::jmax (kEnv, bEnv), lo = juce::jmin (kEnv, bEnv);
            const float overlap = hi > 1.0e-4f ? juce::jlimit (0.0f, 1.0f, (lo / hi - 0.15f) / 0.85f) : 0.0f;

            // d(k*b(t-d))/dd = -k * b'(t-d): move the delay towards in-phase cycles.
            const float g = amount > 0.0f && overlap > 0.0f ? -k * db / (kEnv * dEnv + 1.0e-9f) : 0.0f;
            grad += (juce::jlimit (-1.0f, 1.0f, g) - grad) * gradSmooth;

            // Second-order loop: the integral learns the drift between the two notes'
            // cycles (the bend needed), the proportional part closes the phase error.
            const float maxRate = 0.35f * amount;                     // samples per sample = pitch bend cap
            // Dead zone: cycles already on top of each other (same note) are left alone.
            const float err = std::abs (grad) < deadZone ? 0.0f : grad - std::copysign (deadZone, grad);
            if (overlap > 0.0f)
            {
                integral = juce::jlimit (-maxRate, maxRate, integral + ki * err * overlap);
                velocity = juce::jlimit (-maxRate, maxRate, integral + kp * err * overlap);
            }
            else                                                      // overlap over: glide back to normal timing
            {
                integral *= 0.995f;
                const float back = juce::jlimit (-0.25f * maxRate - 0.002f, 0.25f * maxRate + 0.002f, -offset * 0.01f);
                velocity += (back - velocity) * velSmooth;
            }
            offset = juce::jlimit (-baseDelay, juce::jmax (0.0f, maxTotal - baseDelay), offset + velocity);
            if (amount <= 0.0f && std::abs (offset) < 0.01f) offset = 0.0f;

            offsetRing[(size_t) (position & mask)] = offset;
            ++position;
        }

        /** Offset for the output sample that is `latency` samples behind the newest input. */
        float offsetAtOutput (int latency) const noexcept
        {
            return offsetRing[(size_t) ((position - 1 - latency) & mask)];
        }

        float getOffset() const noexcept { return offset; }
        float outputSign = 1.0f;     // polarity the bass is heard with (auto polarity)

    private:
        double sr = 48000.0;
        std::vector<float> bassRing, offsetRing;
        juce::int64 mask = 0, position = 0;
        Biquad kLp1, kLp2, bLp1, bLp2, kHp, bHp;
        float envAttack = 0.0f, envRelease = 0.0f, gradSmooth = 0.0f, velSmooth = 0.0f;
        float offset = 0.0f, velocity = 0.0f, grad = 0.0f, integral = 0.0f, kEnv = 0.0f, bEnv = 0.0f, dEnv = 0.0f;
    public:
        float kp = 0.02f, ki = 0.0015f, deadZone = 0.15f;
    };

    // ---------------------------------------------------- adaptive engine ---
    /**
        Real-time kick/bass alignment.

        - Kick onsets are detected on the sidechain with a fast/slow envelope
          ratio (relative transient detection) plus a user threshold.
        - Kick and bass are low-passed at 160 Hz and decimated to ~4 kHz, so a
          full normalised cross-correlation over 0..20 ms costs ~8k multiply-adds
          per kick hit instead of hundreds of thousands per sample.
        - The analysis window starts at the onset and finishes inside the
          plugin's lookahead, so the new delay is ready *before* that kick
          reaches the output. The caller crossfades to it under the transient.
        - One analysis per kick only. The result is pure time alignment: the
          bass is delayed, never inverted and never phase-rotated.
        - Hysteresis: if the delay already in use is within 99.5% of the best
          match (about 0.2 ms at 50 Hz), nothing moves - no hunting, no warble.
    */
    class AdaptiveAligner
    {
    public:
        struct Result
        {
            bool valid = false;
            bool shouldMove = false;
            float delaySamples = 0.0f;       // strong match closest to the delay in use
            float bestDelaySamples = 0.0f;   // strongest match overall (used on a new note)
            bool flip = false, bestFlip = false;   // polarity to use with delaySamples / bestDelaySamples
            float confidence = 0.0f;         // normalised correlation 0..1
            bool bassChanged = true;         // the bass under this kick differs from the last kick's (new note)
            float currentRatio = 1.0f;       // match of the delay in use / best match (1 = already ideal)
        };

        void prepare (double sampleRate, int maxLagSamples, int windowSamples)
        {
            sr = sampleRate;
            factor = juce::jmax (1, juce::roundToInt (sampleRate / 4000.0));
            maxLagD = (int) std::ceil ((double) maxLagSamples / (double) factor);
            windowD = juce::jmax (24, windowSamples / factor);
            preRollD = juce::jmax (1, juce::roundToInt (0.001 * sampleRate / factor));
            maxWindowD = juce::roundToInt (0.200 * sampleRate / factor);
            periodD = juce::jmax (8, juce::roundToInt (0.030 * sampleRate / factor));
            correlation.assign ((size_t) maxLagD + 1, 0.0f);
            rawCorrelation.assign ((size_t) maxLagD + 1, 0.0f);
            signedCorrelation.assign ((size_t) maxLagD + 1, 0.0f);
            bodyD = juce::roundToInt (0.300 * sampleRate / factor);   // whole overlap (and up to ~200 BPM)
            kickTemplate.assign ((size_t) bodyD, 0.0f);
            kickExt.assign ((size_t) bodyD, 0.0f);
            weightExt.assign ((size_t) bodyD, 1.0f);
            bassExt.assign ((size_t) (bodyD + maxLagD), 0.0f);

            for (auto* f : { &kickLp1, &bassLp1 }) f->setLowPass (sampleRate, 160.0, 0.5412);
            for (auto* f : { &kickLp2, &bassLp2 }) f->setLowPass (sampleRate, 160.0, 1.3066);
            // Rumble guard only, far below the notes: a 25 Hz high-pass turned the phase of a
            // 43 Hz kick tail and a 65 Hz bass by different amounts and skewed the match.
            for (auto* f : { &kickHp, &bassHp })   f->setHighPass (sampleRate, 8.0, 0.5);

            const auto coef = [sampleRate] (double seconds)
            {
                return (float) (1.0 - std::exp (-1.0 / (sampleRate * seconds)));
            };
            fastAttack = coef (0.0004);
            fastRelease = coef (0.020);
            slowAttack = coef (0.060);
            slowRelease = coef (0.300);
            refractorySamples = (int) (0.090 * sampleRate);
            reset();
        }

        void reset() noexcept
        {
            for (auto* f : { &kickLp1, &kickLp2, &bassLp1, &bassLp2, &kickHp, &bassHp })
                f->reset();
            kickRing.fill (0.0f);
            bassRing.fill (0.0f);
            weightRing.fill (1.0f);
            weightAccumulator = audibleSum = 0.0f;
            writeCount = 0;
            decimationPhase = 0;
            fastEnv = slowEnv = 0.0f;
            samplesSinceOnset = refractorySamples;
            pendingOnset = -1;
            sinceAnalysisD = 0;
            havePrevious = false;
            haveTemplate = false;
            templateStart = -1;
        }

        /** Returns true when an analysis finished on this sample. */
        bool process (float kick, float bass, float thresholdLinear, float polarity,
                      float currentDelaySamples, Result& result, float audibleWeight = 1.0f) noexcept
        {
            const float a = std::abs (kick);
            fastEnv += (a > fastEnv ? fastAttack : fastRelease) * (a - fastEnv);
            slowEnv += (a > slowEnv ? slowAttack : slowRelease) * (a - slowEnv);
            if (samplesSinceOnset < refractorySamples)
                ++samplesSinceOnset;

            if (pendingOnset < 0 && samplesSinceOnset >= refractorySamples
                && fastEnv > thresholdLinear && fastEnv > 1.8f * slowEnv)
            {
                pendingOnset = writeCount - preRollD;
                audibleSum = 0.0f;
                samplesSinceOnset = 0;
                ++hitCount;
            }

            const float k = kickLp2.process (kickLp1.process (kickHp.process (kick)));
            const float b = bassLp2.process (bassLp1.process (bassHp.process (bass)));
            weightAccumulator += audibleWeight;

            if (++decimationPhase < factor)
                return false;

            decimationPhase = 0;
            const float w = weightAccumulator / (float) factor;
            weightAccumulator = 0.0f;
            kickRing[(size_t) (writeCount & ringMask)] = k;
            bassRing[(size_t) (writeCount & ringMask)] = b;
            weightRing[(size_t) (writeCount & ringMask)] = w;
            if (pendingOnset >= 0)
                audibleSum += w;
            ++writeCount;

            // Keep the whole body of the last analysed kick: later kicks only show
            // their first ~24 ms before a decision is due, the template supplies the rest.
            if (templateStart >= 0 && writeCount - templateStart == bodyD)
            {
                for (int i = 0; i < bodyD; ++i)
                    kickTemplate[(size_t) i] = kickRing[(size_t) ((templateStart + i) & ringMask)];
                haveTemplate = true;
                // Pitch of the kick tail (after the sweep): the "tonic" the bass is compared with.
                const int from = bodyD - juce::roundToInt (0.120 * sr / factor);   // the end of the body: past the pitch sweep
                kickTailPeriod = periodOf (kickTemplate.data() + from, bodyD - from);
                templateStart = -1;
            }

            ++sinceAnalysisD;
            // Analyse once the bass has been audible (after ducking) for the length of a
            // normal window, or after 200 ms at most. Without ducking that is the usual
            // 24 ms right after the kick; with heavy ducking it covers where the bass comes back.
            // With ducking: decide at the usual 24 ms from the predicted kick body and the
            // known ducking curve, instead of waiting for the bass to come back (that was
            // one kick late). Falls back to waiting when the bass cannot be predicted.
            if (pendingOnset >= 0 && futureWeight != nullptr && audibleSum < (float) windowD
                && writeCount - pendingOnset == windowD + preRollD
                && buildExtended (pendingOnset, windowD + preRollD) > windowD + preRollD)
            {
                const int length = (int) (writeCount - pendingOnset);
                pendingOnset = -1;
                sinceAnalysisD = 0;
                audibleSum = 0.0f;
                result = analyse (writeCount - length, length, polarity, currentDelaySamples, 0.10f);
                return true;
            }

            if (pendingOnset >= 0 && (audibleSum >= (float) windowD || writeCount - pendingOnset >= maxWindowD))
            {
                const int length = (int) (writeCount - pendingOnset);
                const bool audible = audibleSum >= 0.2f * (float) windowD;
                pendingOnset = -1;
                sinceAnalysisD = 0;
                audibleSum = 0.0f;
                if (! audible)
                    return false;            // bass muted under the whole kick: nothing to align
                result = analyse (writeCount - length, length, polarity, currentDelaySamples, 0.10f);
                return true;
            }

            return false;
        }

        int getHitCount() const noexcept { return hitCount; }

        /** Allow an inverted note as a match; currentSign = polarity in use (+1 / -1). */
        void setPolarityChoice (bool allow, float signInUse) noexcept { allowFlip = allow; currentSign = signInUse; }

        /** How audible the bass will be `offset` input samples from now (the ducking
            curve is known ahead from the host grid). Lets a kick be judged before the
            bass comes back from the duck, so the new alignment lands on THIS kick. */
        using FutureWeight = float (*) (void* context, int offsetSamples);
        void setFutureWeight (FutureWeight fn, void* context) noexcept { futureWeight = fn; futureContext = context; }

    private:
        /** Period (decimated samples) of a short signal, 0 if not periodic. */
        float periodOf (const float* x, int n) const noexcept
        {
            const int minP = juce::jmax (4, (int) (sr / factor / 220.0)), maxP = juce::jmin (255, (int) (sr / factor / 27.0));
            std::array<float, 257> nac {};
            float bestV = 0.0f;
            for (int p = minP; p <= maxP && p < n / 2; ++p)
            {
                double c = 0.0, e0 = 0.0, e1 = 0.0;
                for (int i = p; i < n; ++i) { c += (double) x[i] * x[i - p]; e0 += (double) x[i] * x[i]; e1 += (double) x[i - p] * x[i - p]; }
                nac[(size_t) p] = e0 > 1.0e-12 && e1 > 1.0e-12 ? (float) (c / std::sqrt (e0 * e1)) : 0.0f;
                bestV = juce::jmax (bestV, nac[(size_t) p]);
            }
            if (bestV < 0.7f) return 0.0f;
            for (int p = minP + 1; p < maxP && p < n / 2 - 1; ++p)
                if (nac[(size_t) p] >= 0.93f * bestV && nac[(size_t) p] >= nac[(size_t) p - 1] && nac[(size_t) p] >= nac[(size_t) p + 1])
                {
                    const float ym = nac[(size_t) p - 1], y0 = nac[(size_t) p], yp = nac[(size_t) p + 1];
                    const float den = ym - 2.0f * y0 + yp;
                    return (float) p + (std::abs (den) > 1.0e-9f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (ym - yp) / den) : 0.0f);
                }
            return 0.0f;
        }

        /** Is the bass on the kick's note (same note or an octave)? Then its cycles
            already meet the kick's: it is never inverted. */
        bool bassOnKickNote() const noexcept
        {
            if (kickTailPeriod <= 0.0f || lastBassPeriod <= 0.0f)
                return false;
            const float ratio = kickTailPeriod / lastBassPeriod;     // = bass freq / kick freq
            for (float r : { 0.5f, 1.0f, 2.0f })
                if (std::abs (ratio / r - 1.0f) < 0.04f)              // closer than the next semitone (6%)
                    return true;
            return false;
        }

        /** Period (decimated samples) of the bass just before 'end', 0 if not periodic. */
        float bassPeriod (juce::int64 end) const noexcept
        {
            const int minP = juce::jmax (4, (int) (sr / factor / 220.0)), maxP = (int) (sr / factor / 27.0);
            const int span = juce::jmin (2 * maxP, (int) (0.060 * sr / factor));
            float bestV = 0.0f;
            std::array<float, 256> nac {};
            for (int p = minP; p <= juce::jmin (maxP, 255); ++p)
            {
                double c = 0.0, e0 = 0.0, e1 = 0.0;
                for (int i = 0; i < span; ++i)
                {
                    const auto x0 = bassRing[(size_t) ((end - 1 - i) & ringMask)];
                    const auto x1 = bassRing[(size_t) ((end - 1 - i - p) & ringMask)];
                    c += (double) x0 * x1; e0 += (double) x0 * x0; e1 += (double) x1 * x1;
                }
                nac[(size_t) p] = e0 > 1.0e-12 && e1 > 1.0e-12 ? (float) (c / std::sqrt (e0 * e1)) : 0.0f;
                bestV = juce::jmax (bestV, nac[(size_t) p]);
            }
            if (bestV < 0.92f)
                return 0.0f;
            // First local peak close to the best: avoids locking onto 2x the period.
            // Refined between samples: an integer period drifts over a long prediction.
            for (int p = minP + 1; p < juce::jmin (maxP, 255); ++p)
                if (nac[(size_t) p] >= 0.93f * bestV && nac[(size_t) p] >= nac[(size_t) p - 1] && nac[(size_t) p] >= nac[(size_t) p + 1])
                {
                    const float ym = nac[(size_t) p - 1], y0 = nac[(size_t) p], yp = nac[(size_t) p + 1];
                    const float den = ym - 2.0f * y0 + yp;
                    return (float) p + (std::abs (den) > 1.0e-9f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (ym - yp) / den) : 0.0f);
                }
            return 0.0f;
        }

        /** Period of a note that began with the kick, from the two latest upward zero
            crossings since the kick (at least one cycle fits in the analysis window). */
        float newNotePeriod (juce::int64 start, int length) const noexcept
        {
            const float minP = (float) (sr / factor / 220.0), maxP = (float) (sr / factor / 27.0);
            float peak = 0.0f;
            for (int i = 0; i < length; ++i)
                peak = juce::jmax (peak, std::abs (bassRing[(size_t) ((start + i) & ringMask)]));
            if (peak < 1.0e-5f)
                return 0.0f;
            // Zero crossings in either direction: a low note may fit only ~1 cycle.
            std::array<float, 64> zc {};
            int count = 0;
            for (int i = preRollD + (int) (0.003 * sr / factor); i < length && count < 64; ++i)   // skip the note-change transient
            {
                const auto x0 = bassRing[(size_t) ((start + i - 1) & ringMask)];
                const auto x1 = bassRing[(size_t) ((start + i) & ringMask)];
                if ((x0 < 0.0f) != (x1 < 0.0f))
                    zc[(size_t) count++] = (float) (i - 1) + x0 / (x0 - x1);
            }
            float p = 0.0f;
            if (count >= 3)      p = zc[(size_t) count - 1] - zc[(size_t) count - 3];
            else if (count == 2) p = 2.0f * (zc[1] - zc[0]);
            return p >= minP && p <= maxP ? p : 0.0f;
        }

        /** Builds the signals the correlation runs on. The decision is due ~24 ms
            after the kick starts, but what is heard is the whole kick body: the kick is
            continued with the previous kick's body (when it is the same sample) and the
            bass with its own last period, so the match covers ~120 ms of the kick. */
        /** Best normalised match over the known (short) window alone. */
        float shortWindowBest (juce::int64 start, int length) const noexcept
        {
            double ek = 0.0;
            for (int i = 0; i < length; ++i)
            {
                const auto v = kickRing[(size_t) ((start + i) & ringMask)];
                ek += (double) v * v;
            }
            float best = 0.0f;
            for (int lag = 0; lag <= maxLagD && ek > 1.0e-12; ++lag)
            {
                double c = 0.0, e = 0.0;
                for (int i = 0; i < length; ++i)
                {
                    const auto kv = kickRing[(size_t) ((start + i) & ringMask)];
                    const auto bv = bassRing[(size_t) ((start + i - lag) & ringMask)];
                    c += (double) kv * bv; e += (double) bv * bv;
                }
                if (e > 1.0e-12)
                    best = juce::jmax (best, (float) (std::abs (c) / std::sqrt (ek * e)));
            }
            return best;
        }

        int buildExtended (juce::int64 start, int length) noexcept
        {
            int body = length;
            float kickScale = 0.0f;
            // A bass that is the kick's own waveform (layered / same sample) is matched
            // exactly on what is known; prediction is for tonal bass notes.
            // (Under heavy ducking the window already waited for the audible bass: no prediction.)
            templateShift = 0;
            // A note just next to the kick's (E against an F kick) also looks like a copy
            // over the first 64 ms; a different pitch means it is a note, not a layer.
            const float bp = bassPeriod (start + length);
            const bool differentPitch = kickTailPeriod > 0.0f && bp > 0.0f && std::abs (kickTailPeriod / bp - 1.0f) > 0.04f;
            if (haveTemplate && length <= windowD + 2 * preRollD
                && (differentPitch || shortWindowBest (start, length) < 0.9f))
            {
                // The onset is found a few samples earlier or later from kick to kick:
                // line the stored body up with this kick before continuing it.
                const int maxShift = preRollD * 3;
                double bestSim = -1.0, bestC = 0.0, bestEt = 1.0;
                for (int sh = -maxShift; sh <= maxShift; ++sh)
                {
                    double c = 0.0, ec = 0.0, et = 0.0;
                    for (int i = maxShift; i < length; ++i)
                    {
                        const auto v = kickRing[(size_t) ((start + i) & ringMask)];
                        const auto t = kickTemplate[(size_t) (i + sh)];
                        c += (double) v * t; ec += (double) v * v; et += (double) t * t;
                    }
                    const double sim = ec > 1.0e-12 && et > 1.0e-12 ? c / std::sqrt (ec * et) : -1.0;
                    if (sim > bestSim) { bestSim = sim; bestC = c; bestEt = et; templateShift = sh; }
                }
                if (bestSim > 0.85)
                {
                    kickScale = (float) (bestC / bestEt);
                    body = bodyD - maxShift;
                }
            }
            const float exactPeriod = body > length ? bassPeriod (start + length) : 0.0f;
            int period = (int) std::round (exactPeriod);
            if (period > 0)
            {
                // The newest bass (since the kick) must repeat with that period too,
                // otherwise the note just changed and the prediction would be the old note.
                double c = 0.0, e0 = 0.0, e1 = 0.0;
                for (int i = 0; i < length; ++i)
                {
                    const auto x0 = bassRing[(size_t) ((start + i) & ringMask)];
                    const auto x1 = bassRing[(size_t) ((start + i - period) & ringMask)];
                    c += (double) x0 * x1; e0 += (double) x0 * x0; e1 += (double) x1 * x1;
                }
                if (e0 < 1.0e-12 || e1 < 1.0e-12 || c / std::sqrt (e0 * e1) < 0.95)
                    period = 0;
            }
            float fracPeriod = period > 0 ? exactPeriod : 0.0f;
            lastBassPeriod = exactPeriod > 0.0f ? exactPeriod : bassPeriod (start + length);
            if (period == 0 && body > length)
                fracPeriod = newNotePeriod (start, length);   // note started with the kick
            if (fracPeriod <= 0.0f)
                body = length;

            const float lastWeight = weightRing[(size_t) ((start + length - 1) & ringMask)];
            for (int i = 0; i < body; ++i)
            {
                kickExt[(size_t) i] = i < length ? kickRing[(size_t) ((start + i) & ringMask)]
                                                 : kickScale * kickTemplate[(size_t) juce::jlimit (0, bodyD - 1, i + templateShift)];
                weightExt[(size_t) i] = i < length ? weightRing[(size_t) ((start + i) & ringMask)]
                                      : futureWeight != nullptr ? futureWeight (futureContext, (int) (start + i - (writeCount - 1)) * factor)
                                                                : lastWeight;
            }
            // bassExt[j] = bass at time start - maxLagD + j
            const int known = length + maxLagD;
            const int whole = (int) fracPeriod;
            const float frac = fracPeriod - (float) whole;
            for (int j = 0; j < body + maxLagD; ++j)
            {
                if (j < known)
                    bassExt[(size_t) j] = bassRing[(size_t) ((start - maxLagD + j) & ringMask)];
                else   // continue with the last period (fractional: no drift on long windows)
                    bassExt[(size_t) j] = bassExt[(size_t) (j - whole)] + frac * (bassExt[(size_t) (j - whole - 1)] - bassExt[(size_t) (j - whole)]);
            }
            return body;
        }

        Result analyse (juce::int64 start, int shortLength, float polarity, float currentDelaySamples, float minConfidence) noexcept
        {
            Result r;
            templateStart = start;            // keep this kick's body even if no decision comes out of it
            const int fullLength = buildExtended (start, shortLength);
            // Another note than the kick's (not the kick's own note, not a layered copy of the kick)
            // beats against it over the whole overlap: chosen by the level of the sum below.
            const bool layered = haveTemplate && fullLength > shortLength && shortWindowBest (start, shortLength) >= 0.9f;
            const bool otherNote = fullLength > shortLength && kickTailPeriod > 0.0f && lastBassPeriod > 0.0f && ! bassOnKickNote() && ! layered;
            // A layered copy of the kick is not periodic: matched over the 200 ms that are known best.
            const int length = layered ? juce::jmin (fullLength, juce::roundToInt (0.200 * sr / factor)) : fullLength;
            double kickEnergy = 0.0;
            for (int i = 0; i < length; ++i)
            {
                const auto v = kickExt[(size_t) i];
                kickEnergy += (double) weightExt[(size_t) i] * v * v;
            }

            const double silence = 1.0e-9 * length;
            if (kickEnergy < silence)
                return r;

            float best = -2.0f;
            double bassEnergyAtZero = 0.0;
            for (int lag = 0; lag <= maxLagD; ++lag)
            {
                double c = 0.0, e = 0.0;
                for (int i = 0; i < length; ++i)
                {
                    // weight = how audible the bass is there after ducking
                    const auto wv = (double) weightExt[(size_t) i];
                    const auto kv = kickExt[(size_t) i];
                    const auto bv = bassExt[(size_t) (i + maxLagD - lag)];
                    c += wv * kv * bv;
                    e += wv * bv * bv;
                }
                if (lag == 0)
                    bassEnergyAtZero = e;
                const auto value = e > silence ? (float) (polarity * c / std::sqrt (kickEnergy * e)) : 0.0f;
                correlation[(size_t) lag] = value;
                best = juce::jmax (best, value);
            }

            // No bass under this kick, or nothing resembling it: keep what we have.
            // Auto polarity: an inverted note is a match too (half a cycle without moving
            // the bass in time). Peaks are taken on |correlation|; the sign is the polarity.
            // Only for notes that do not meet the kick (not on its note), and only when
            // the inverted match is clearly better (+10%): the tonic keeps its polarity.
            flipThisKick = false;
            if (otherNote)
            {
                // Another note than the kick's: the two beat, so somewhere in the overlap they
                // cancel whatever the delay. The best correlation puts that cancellation right
                // where both are loud. Instead choose the delay (and polarity) whose deepest
                // dip of kick + ducked bass is the shallowest: the beat's null is moved to
                // where the kick has already gone (or not yet met the bass).
                const int win = juce::jmax (8, juce::roundToInt (0.025 * sr / factor)), first = juce::roundToInt (0.030 * sr / factor);
                double eb = 0.0;
                for (int i = 0; i < length; ++i) { const double v = bassExt[(size_t) (i + maxLagD)]; eb += v * v; }
                const double steady = std::sqrt (eb / length);
                std::vector<double> pre ((size_t) length + 1);
                auto minDip = [&] (int lag, float sign)
                {
                    pre[0] = 0.0;
                    for (int i = 0; i < length; ++i)
                    {
                        const double v = (double) kickExt[(size_t) i] + sign * weightExt[(size_t) i] * bassExt[(size_t) (i + maxLagD - lag)];
                        pre[(size_t) i + 1] = pre[(size_t) i] + v * v;
                    }
                    double lo = 1.0e30;
                    for (int a = first; a + win <= length; a += 2)
                        lo = juce::jmin (lo, pre[(size_t) (a + win)] - pre[(size_t) a]);
                    return steady > 1.0e-9 ? (float) (std::sqrt (lo / win) / steady) : 0.0f;
                };
                float bestPos = 0.0f, bestNeg = 0.0f;
                for (int lag = 0; lag <= maxLagD; ++lag)
                {
                    const float pos = minDip (lag, polarity);
                    const float neg = allowFlip ? minDip (lag, -polarity) : 0.0f;
                    bestPos = juce::jmax (bestPos, pos); bestNeg = juce::jmax (bestNeg, neg);
                    correlation[(size_t) lag] = pos;
                    signedCorrelation[(size_t) lag] = neg > pos ? -neg : pos;
                }
                // Inverted about as good: take whichever needs the smaller time shift.
                flipThisKick = allowFlip && bestNeg >= 0.95f * bestPos;
                best = 0.0f;
                for (int lag = 0; lag <= maxLagD; ++lag)
                {
                    if (flipThisKick) correlation[(size_t) lag] = std::abs (signedCorrelation[(size_t) lag]);
                    else signedCorrelation[(size_t) lag] = correlation[(size_t) lag];
                    best = juce::jmax (best, correlation[(size_t) lag]);
                }
            }
            else if (allowFlip && ! bassOnKickNote())
            {
                float bestPos = 0.0f, bestNeg = 0.0f;
                for (auto v : correlation) { bestPos = juce::jmax (bestPos, v); bestNeg = juce::jmax (bestNeg, -v); }
                // Inverted about as good as normal: take whichever needs less time shift
                // (keeps the bass attack where it was). Clearly better: always.
                flipThisKick = bestNeg >= 0.95f * bestPos;
            }
            if (! otherNote)
                signedCorrelation = correlation;
            if (flipThisKick && ! otherNote)
            {
                best = 0.0f;
                for (auto& v : correlation) { v = std::abs (v); best = juce::jmax (best, v); }
            }

            // (A weak kick/bass correlation is normal for two different notes: when the
            // whole kick body is predicted, the choice is made by the level of the sum.)
            if (bassEnergyAtZero < silence || (best < minConfidence && length <= shortLength))
                return r;
            const float rawBest = best;

            rawCorrelation = correlation;

            // Of the strong peaks (>= 90% of the best), take the one closest to the
            // delay already in use: the bass is never thrown a whole cycle away.
            const float currentLag = juce::jlimit (0.0f, (float) maxLagD, currentDelaySamples / (float) factor);
            int peak = -1;
            for (int lag = 0; lag <= maxLagD; ++lag)
            {
                const auto v = correlation[(size_t) lag];
                const bool leftOk  = lag == 0 || v >= correlation[(size_t) lag - 1];
                const bool rightOk = lag == maxLagD || v >= correlation[(size_t) lag + 1];
                if (v >= 0.95f * best && leftOk && rightOk
                    && (peak < 0 || std::abs ((float) lag - currentLag) < std::abs ((float) peak - currentLag)))
                    peak = lag;
            }
            if (peak < 0)
                return r;

            const auto refine = [this] (int lag)
            {
                float value = (float) lag;
                if (lag > 0 && lag < maxLagD)
                {
                    const auto ym = correlation[(size_t) lag - 1];
                    const auto y0 = correlation[(size_t) lag];
                    const auto yp = correlation[(size_t) lag + 1];
                    const auto denom = ym - 2.0f * y0 + yp;
                    if (std::abs (denom) > 1.0e-9f)
                        value += juce::jlimit (-0.5f, 0.5f, 0.5f * (ym - yp) / denom);
                }
                return value;
            };
            const float refined = refine (peak);

            // Strongest match overall (earliest one within 5% of the best).
            int bestLag = peak;
            for (int lag = 0; lag <= maxLagD; ++lag)
            {
                const auto v = correlation[(size_t) lag];
                const bool leftOk  = lag == 0 || v >= correlation[(size_t) lag - 1];
                const bool rightOk = lag == maxLagD || v >= correlation[(size_t) lag + 1];
                if (v >= 0.95f * best && leftOk && rightOk) { bestLag = lag; break; }
            }
            r.bestDelaySamples = refine (bestLag) * (float) factor;
            r.bassChanged = compareWithPreviousKick (start);

            const float peakValue = correlation[(size_t) peak];
            const float currentD = juce::jlimit (0.0f, (float) maxLagD, currentDelaySamples / (float) factor);
            const int c0 = juce::jmin ((int) currentD, maxLagD);
            const int c1 = juce::jmin (c0 + 1, maxLagD);
            const float frac = currentD - (float) c0;
            const float currentValue = (allowFlip ? currentSign : 1.0f)
                                       * (signedCorrelation[(size_t) c0] + frac * (signedCorrelation[(size_t) c1] - signedCorrelation[(size_t) c0]));
            if (flipThisKick)
            {
                r.flip = signedCorrelation[(size_t) peak] < 0.0f;
                r.bestFlip = signedCorrelation[(size_t) juce::jlimit (0, maxLagD, (int) std::round (r.bestDelaySamples / (float) factor))] < 0.0f;
            }

            r.valid = true;
            r.delaySamples = refined * (float) factor;
            r.confidence = juce::jlimit (0.0f, 1.0f, juce::jmax (rawCorrelation[(size_t) peak], 0.0f) > 0.0f ? rawCorrelation[(size_t) peak] : rawBest * peakValue);
            r.shouldMove = currentValue < 0.995f * peakValue;
            const float bestValue = correlation[(size_t) juce::jlimit (0, maxLagD, (int) std::round (r.bestDelaySamples / (float) factor))];
            r.currentRatio = bestValue > 1.0e-6f ? juce::jlimit (-1.0f, 1.0f, currentValue / bestValue) : 1.0f;
            return r;
        }

        /** Is the bass under this kick the same as under the previous kick?
            Compares this kick's bass window with the previous one at every shift
            up to 40 ms (so the same note at another phase still counts as the
            same). Returns true for a new / different note, or on the first kick. */
        bool compareWithPreviousKick (juce::int64 start) noexcept
        {
            constexpr int search = 160;                       // 40 ms at ~4 kHz
            const int w = juce::jmin (windowD, (int) previousBass.size() - search);
            bool changed = true;
            if (havePrevious)
            {
                double eCur = 0.0;
                for (int i = 0; i < w; ++i)
                {
                    const auto v = bassRing[(size_t) ((start + i) & ringMask)];
                    eCur += (double) v * v;
                }
                double bestSim = -1.0;
                for (int off = 0; off <= search; ++off)
                {
                    double c = 0.0, ePrev = 0.0;
                    for (int i = 0; i < w; ++i)
                    {
                        const auto a = bassRing[(size_t) ((start + i) & ringMask)];
                        const auto b = previousBass[(size_t) (off + i)];
                        c += (double) a * b;
                        ePrev += (double) b * b;
                    }
                    if (ePrev > 0.0 && eCur > 0.0)
                        bestSim = juce::jmax (bestSim, c / std::sqrt (eCur * ePrev));
                }
                changed = bestSim < 0.95;
            }
            // Keep this kick's bass (plus 40 ms before it) for the next comparison.
            for (int j = 0; j < w + search; ++j)
                previousBass[(size_t) j] = bassRing[(size_t) ((start - search + j) & ringMask)];
            havePrevious = true;
            return changed;
        }

        static constexpr int ringSize = 4096;
        static constexpr juce::int64 ringMask = ringSize - 1;

        double sr = 44100.0;
        int factor = 11, maxLagD = 80, windowD = 96, preRollD = 4, periodD = 120, sinceAnalysisD = 0;
        Biquad kickLp1, kickLp2, bassLp1, bassLp2, kickHp, bassHp;
        std::array<float, ringSize> kickRing {}, bassRing {}, weightRing {};
        float weightAccumulator = 0.0f, audibleSum = 0.0f;
        int maxWindowD = 800;
        std::vector<float> correlation, rawCorrelation;
        juce::int64 writeCount = 0, pendingOnset = -1;
        int decimationPhase = 0;
        float fastEnv = 0.0f, slowEnv = 0.0f;
        float fastAttack = 0.0f, fastRelease = 0.0f, slowAttack = 0.0f, slowRelease = 0.0f;
        int refractorySamples = 4000, samplesSinceOnset = 0;
        int hitCount = 0;
        std::array<float, 512> previousBass {};
        bool havePrevious = false;
        int bodyD = 480;
        std::vector<float> kickTemplate, kickExt, weightExt, bassExt;
        bool haveTemplate = false;
        juce::int64 templateStart = -1;
        int templateShift = 0;
        bool allowFlip = false, flipThisKick = false;
        float kickTailPeriod = 0.0f, lastBassPeriod = 0.0f;
        float currentSign = 1.0f;
        std::vector<float> signedCorrelation;
        FutureWeight futureWeight = nullptr;
        void* futureContext = nullptr;
    };

    // ------------------------------------------------------------ symmetry ---
    /** 90-degree phase splitter: two chains of 2nd-order allpasses whose outputs
        stay in quadrature (error < 0.02 deg from ~12 Hz to ~22 kHz at 44.1/48 kHz). */
    class QuadratureSplitter
    {
    public:
        void reset() noexcept { for (auto* st : { &a, &b }) for (auto& v : *st) v = {}; delayed = 0.0f; }

        void process (float x, float& inPhase, float& quadrature) noexcept
        {
            inPhase = runChain (a, coeffA, x);
            quadrature = runChain (b, coeffB, delayed);
            delayed = x;
        }

        /** Same phase response as the in-phase output, for a signal that is not rotated. */
        float matchPhase (float x) noexcept { return runChain (a, coeffA, x); }

    private:
        struct State { float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f; };
        static constexpr int sections = 8;
        static constexpr std::array<float, sections> coeffA { 0.052950592866f, 0.368068393792f, 0.681857031977f, 0.862006767594f,
                                                               0.944022145228f, 0.977995753176f, 0.991682790010f, 0.997463228899f };
        static constexpr std::array<float, sections> coeffB { 0.191177089163f, 0.539826681606f, 0.787898375235f, 0.911647703746f,
                                                               0.964792644176f, 0.986361009069f, 0.995128107714f, 0.999214793499f };

        static float runChain (std::array<State, sections>& st, const std::array<float, sections>& c, float x) noexcept
        {
            for (size_t i = 0; i < (size_t) sections; ++i)
            {
                // y[n] = c (x[n] + y[n-2]) - x[n-2]
                const float y = c[i] * (x + st[i].y2) - st[i].x2;
                st[i].x2 = st[i].x1; st[i].x1 = x;
                st[i].y2 = st[i].y1; st[i].y1 = y;
                x = y;
            }
            return x;
        }

        std::array<State, sections> a {}, b {};
        float delayed = 0.0f;
    };

    /**
        Waveform symmetry by constant phase rotation: y = I cos(t) - Q sin(t).
        Rotating every frequency by the same angle changes the balance between
        positive and negative peaks without changing pitch, timbre (magnitude) or
        timing. The angle is chosen automatically from 13 candidates in -90..+90
        degrees (never near 180, which would amount to a polarity flip), re-evaluated
        every 300 ms with hysteresis, and glides over 60 ms when it changes.
    */
    class SymmetryRotator
    {
    public:
        static constexpr int candidates = 13;

        void prepare (double sampleRate)
        {
            for (auto& sp : splitters) sp.reset();
            for (auto& sp : highPhase) sp.reset();
            // Linkwitz-Riley 4th-order split at 200 Hz: only the lows are rotated.
            for (auto& ch : crossover)
            {
                ch.lp1.setLowPass (sampleRate, crossoverHz, 0.70710678); ch.lp2.setLowPass (sampleRate, crossoverHz, 0.70710678);
                ch.hp1.setHighPass (sampleRate, crossoverHz, 0.70710678); ch.hp2.setHighPass (sampleRate, crossoverHz, 0.70710678);
                for (auto* f : { &ch.lp1, &ch.lp2, &ch.hp1, &ch.hp2 }) f->reset();
            }
            windowSamples = (int) (0.300 * sampleRate);
            glideStep = (float) (1.0 / (0.060 * sampleRate));
            mixStep = (float) (1.0 / (0.030 * sampleRate));
            for (int k = 0; k < candidates; ++k)
            {
                const float t = juce::degreesToRadians (-90.0f + 15.0f * (float) k);
                cosT[(size_t) k] = std::cos (t);
                sinT[(size_t) k] = std::sin (t);
            }
            resetWindow();
            angle = targetAngle = 0.0f;
            chosen = candidates / 2;
            mix = 0.0f;
            asymmetryIn = asymmetryOut = 0.0f;
        }

        /** Processes one stereo sample in place (channels: 1 or 2). */
        void process (float* samples, int numChannels, bool enabled) noexcept
        {
            // Only the lows (< 200 Hz: fundamental + 2nd harmonic, which set the
            // symmetry) are rotated. Attack clicks live higher up and pass untouched,
            // so a sharp synth attack never turns into a spike.
            float inPhase[2] {}, quad[2] {}, high[2] {};
            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto& xo = crossover[(size_t) ch];
                const float low = xo.lp2.process (xo.lp1.process (samples[ch]));
                // Highs pass completely untouched (no allpass at all): any phase filter
                // on them reshapes the attack. Cost: up to ~0.4 dB around 100-300 Hz.
                high[ch] = xo.hp2.process (xo.hp1.process (samples[ch]));
                splitters[(size_t) ch].process (low, inPhase[ch], quad[ch]);
            }

            // Measure on the mono sum (the rotation is linear, so I/Q of the sum = sum of I/Q).
            const float n = numChannels > 1 ? 0.5f : 1.0f;
            const float mi = (inPhase[0] + inPhase[1]) * n, mq = (quad[0] + quad[1]) * n;
            const float mh = (high[0] + (numChannels > 1 ? high[1] : 0.0f)) * n;
            const float dry = (samples[0] + (numChannels > 1 ? samples[1] : samples[0])) * 0.5f;
            dryPos = juce::jmax (dryPos, dry);
            dryNeg = juce::jmax (dryNeg, -dry);
            for (size_t k = 0; k < (size_t) candidates; ++k)
            {
                const float y = mh + mi * cosT[k] - mq * sinT[k];
                pos[k] = juce::jmax (pos[k], y);
                neg[k] = juce::jmax (neg[k], -y);
            }
            if (++counted >= windowSamples)
                chooseAngle();

            // Glide the angle, crossfade dry <-> rotated when toggled.
            if (std::abs (targetAngle - angle) > 1.0e-4f)
                angle += juce::jlimit (-glideStep * juce::MathConstants<float>::halfPi, glideStep * juce::MathConstants<float>::halfPi, targetAngle - angle);
            mix = juce::jlimit (0.0f, 1.0f, mix + (enabled ? mixStep : -mixStep));
            const float c = std::cos (angle), s = std::sin (angle);
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float rotated = high[ch] + inPhase[ch] * c - quad[ch] * s;
                samples[ch] += (rotated - samples[ch]) * mix;
            }
        }

        float getAsymmetryIn() const noexcept  { return asymmetryIn; }
        float getAsymmetryOut() const noexcept { return asymmetryOut; }
        float getAngleDegrees() const noexcept { return juce::radiansToDegrees (targetAngle); }

    private:
        static float asymmetry (float p, float q) noexcept { return (p - q) / juce::jmax (1.0e-9f, p + q); }

        void chooseAngle() noexcept
        {
            const float level = juce::jmax (dryPos, dryNeg);
            if (level > 0.003f)    // about -50 dBFS: hold the angle in silence
            {
                asymmetryIn = asymmetry (dryPos, dryNeg);
                int best = chosen;
                for (int k = 0; k < candidates; ++k)
                    if (std::abs (asymmetry (pos[(size_t) k], neg[(size_t) k])) < std::abs (asymmetry (pos[(size_t) best], neg[(size_t) best])))
                        best = k;
                const float current = std::abs (asymmetry (pos[(size_t) chosen], neg[(size_t) chosen]));
                const float candidate = std::abs (asymmetry (pos[(size_t) best], neg[(size_t) best]));
                if (best != chosen && current > 0.03f && candidate < current - 0.02f)
                {
                    chosen = best;
                    targetAngle = juce::degreesToRadians (-90.0f + 15.0f * (float) chosen);
                }
                asymmetryOut = asymmetry (pos[(size_t) chosen], neg[(size_t) chosen]);
            }
            resetWindow();
        }

        void resetWindow() noexcept
        {
            pos.fill (0.0f); neg.fill (0.0f);
            dryPos = dryNeg = 0.0f;
            counted = 0;
        }

        struct Crossover { Biquad lp1, lp2, hp1, hp2; };
        static constexpr double crossoverHz = 200.0;
        std::array<Crossover, 2> crossover;
        std::array<QuadratureSplitter, 2> splitters, highPhase;
        std::array<float, candidates> cosT {}, sinT {}, pos {}, neg {};
        float dryPos = 0.0f, dryNeg = 0.0f;
        int counted = 0, windowSamples = 14400, chosen = candidates / 2;
        float angle = 0.0f, targetAngle = 0.0f, glideStep = 0.0f, mix = 0.0f, mixStep = 0.0f;
        float asymmetryIn = 0.0f, asymmetryOut = 0.0f;
    };

    /**
        Waveform symmetry by half-wave compression.

        The bass is cut into half-cycles at the zero crossings of its low end
        (< 200 Hz, so harmonics and noise never split a cycle). Each half-cycle's
        true peak is measured. A half-cycle that is bigger than its two neighbours
        of the opposite polarity is scaled down to their average - only the bigger
        side is ever touched, and because the target comes from the neighbours it
        follows the note's natural decay. The gain is constant within a half-cycle
        and only changes at a zero crossing, so there is no step in the waveform.

        Works through the plugin's lookahead: a half-cycle is finalised once the
        next one has been seen (one full cycle, fine down to ~25 Hz with 40 ms).
        Gains are written into a ring that mirrors the audio delay line.
    */
    class HalfWaveSymmetry
    {
    public:
        void prepare (double sampleRate, int ringSize)
        {
            gains.assign ((size_t) ringSize, 1.0f);
            raw.assign ((size_t) ringSize, 0.0f);
            snapRange = (int) std::round (0.004 * sampleRate);
            mask = ringSize - 1;
            lp1.setLowPass (sampleRate, 200.0, 0.70710678); lp2.setLowPass (sampleRate, 200.0, 0.70710678);
            lp1.reset(); lp2.reset();
            lpDelay = (int) std::round (0.0011 * sampleRate);     // group delay of the detector low-pass at bass frequencies
            minSegment = (int) (0.0012 * sampleRate);
            smoothRadius = juce::jmax (1, (int) std::round (0.00075 * sampleRate));
            mixStep = (float) (1.0 / (0.030 * sampleRate));
            position = 0; sign = 0; segmentStart = 0; segmentPeak = 0.0f; mix = 0.0f;
            count = 0;
            posIn = negIn = posOut = negOut = 0.0f; reductionDb = 0.0f;
        }

        /** One call per input sample (mono sum), in step with the delay-line writes. */
        void push (float mono, bool enabled) noexcept
        {
            gains[(size_t) (position & mask)] = 1.0f;
            raw[(size_t) (position & mask)] = mono;
            mix = juce::jlimit (0.0f, 1.0f, mix + (enabled ? mixStep : -mixStep));

            const float low = lp2.process (lp1.process (mono));
            const int s = low > 1.0e-6f ? 1 : (low < -1.0e-6f ? -1 : sign);

            if (s != sign)
            {
                // The detector low-pass lags the audio by a frequency-dependent amount:
                // snap the boundary to the audio's own zero crossing (same direction)
                // nearest the expected spot, so gains switch exactly where the real
                // waveform crosses zero and each half-cycle is measured on itself.
                const auto boundary = snapToCrossing (position - lpDelay, s);
                if (sign != 0 && boundary - segmentStart >= minSegment)
                    closeSegment (boundary);
                sign = s;
                segmentStart = boundary;
            }
            ++position;
        }

        /** Gain for the sample that sits `delaySamples` behind the newest write.
            The per-half-cycle gains are averaged over +-0.75 ms around that sample
            (we have the future in the lookahead), so a change of gain is a short
            smooth ramp across the zero crossing, never a step - no clicks, no buzz. */
        float gainBehind (float delaySamples) const noexcept
        {
            if (mix <= 0.0f)
                return 1.0f;
            const auto index = position - 1 - (juce::int64) std::lround (delaySamples);
            float sum = 0.0f;
            for (int i = -smoothRadius; i <= smoothRadius; ++i)
                sum += gains[(size_t) ((index + i) & mask)];
            const float g = sum / (float) (2 * smoothRadius + 1);
            return 1.0f + (g - 1.0f) * mix;
        }

        float getAsymmetryIn() const noexcept  { return asym (posIn, negIn); }
        float getAsymmetryOut() const noexcept { return asym (posOut, negOut); }
        float getReductionDb() const noexcept  { return reductionDb; }

    private:
        struct Segment { juce::int64 start = 0, end = 0; float peak = 0.0f; int sign = 0; };

        static float asym (float p, float n) noexcept { return (p - n) / juce::jmax (1.0e-9f, p + n); }

        juce::int64 snapToCrossing (juce::int64 expected, int newSign) const noexcept
        {
            juce::int64 best = expected;
            juce::int64 bestDistance = std::numeric_limits<juce::int64>::max();
            const auto from = juce::jmax (segmentStart + 1, position - snapRange);
            for (auto i = from; i <= position; ++i)
            {
                const auto a = raw[(size_t) ((i - 1) & mask)], b = raw[(size_t) (i & mask)];
                const bool crosses = newSign > 0 ? (a < 0.0f && b >= 0.0f) : (a > 0.0f && b <= 0.0f);
                if (crosses && std::abs (i - expected) < bestDistance)
                {
                    bestDistance = std::abs (i - expected);
                    best = i;
                }
            }
            return best;
        }

        void closeSegment (juce::int64 end) noexcept
        {
            segmentPeak = 0.0f;
            for (auto i = segmentStart; i < end; ++i)
                segmentPeak = juce::jmax (segmentPeak, raw[(size_t) (i & mask)] * (float) sign);
            segments[0] = segments[1];
            segments[1] = segments[2];
            segments[2] = { segmentStart, end, segmentPeak, sign };
            if (++count < 2)
                return;

            const auto& before = segments[0];
            const auto& mid = segments[1];
            const auto& after = segments[2];
            if (after.sign != -mid.sign || mid.peak < 1.0e-4f)
                return;

            // At a transient (note start, retrigger, after a gap) the half-cycle before
            // belongs to the previous note or to silence: it must not set the level.
            // Then only the next half-cycle counts, so the very first cycle of a note
            // is already balanced.
            const float maxGap = 3.0f * (float) (mid.end - mid.start);
            const bool beforeValid = count >= 3 && before.sign == -mid.sign
                                     && (float) (mid.start - before.end) < maxGap
                                     && before.peak > 0.6f * after.peak && before.peak < 1.6f * after.peak;
            const float target = beforeValid ? 0.5f * (before.peak + after.peak) : after.peak;
            float g = 1.0f;
            if (mid.peak > target && target > 1.0e-5f)
                g = juce::jmax (0.25f, target / mid.peak);
            if (g < 1.0f)
                for (auto i = mid.start; i < mid.end; ++i)
                    gains[(size_t) (i & mask)] = g;

            // Readouts (smoothed over half-cycles).
            constexpr float k = 0.08f;
            auto& in  = mid.sign > 0 ? posIn : negIn;
            auto& out = mid.sign > 0 ? posOut : negOut;
            in  += (mid.peak - in) * k;
            out += (mid.peak * g - out) * k;
            reductionDb += (20.0f * std::log10 (g) - reductionDb) * k;
        }

        std::vector<float> gains, raw;
        int snapRange = 192;
        juce::int64 mask = 0, position = 0, segmentStart = 0;
        Biquad lp1, lp2;
        int lpDelay = 53, minSegment = 58, sign = 0, count = 0, smoothRadius = 36;
        float segmentPeak = 0.0f, mix = 0.0f, mixStep = 0.0f;
        std::array<Segment, 3> segments {};
        float posIn = 0.0f, negIn = 0.0f, posOut = 0.0f, negOut = 0.0f, reductionDb = 0.0f;
    };
}
