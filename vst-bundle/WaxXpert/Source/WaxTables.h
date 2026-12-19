#pragma once
// Band-limited wavetables. Each frame is stored once per octave ("mip") with the
// harmonics above that octave's limit removed, so playback never needs
// oversampling: the oscillator just picks the mip for its pitch.
#include <JuceHeader.h>
#include <memory>
#include <vector>

namespace wax
{
    constexpr int tableSize = 2048, tableMask = tableSize - 1, numMips = 11;
    constexpr int numBuiltinTables = 11;   // the "User WAV" choice comes after these

    struct Wavetable
    {
        juce::String name;
        int frames = 1;
        std::vector<float> data;   // [frame][mip][tableSize + 1]

        const float* get (int frame, int mip) const noexcept
        {
            return data.data() + ((size_t) frame * numMips + (size_t) mip) * (tableSize + 1);
        }

        /** Mip for a phase increment (cycles per sample): keeps harmonics below ~0.48 * fs. */
        static int mipFor (float inc) noexcept
        {
            int m = 0;
            float limit = 1024.0f;
            const float maxH = 0.48f / juce::jmax (1.0e-7f, inc);
            while (limit > maxH && m < numMips - 1) { limit *= 0.5f; ++m; }
            return m;
        }

        /** cycles: single cycles of tableSize samples each. */
        static std::unique_ptr<Wavetable> fromCycles (juce::String name, const std::vector<std::vector<float>>& cycles, bool normalise = true)
        {
            auto t = std::make_unique<Wavetable>();
            t->name = std::move (name);
            t->frames = juce::jmax (1, (int) cycles.size());
            t->data.assign ((size_t) t->frames * numMips * (tableSize + 1), 0.0f);

            juce::dsp::FFT fft (11);
            std::vector<float> spec ((size_t) tableSize * 2), work ((size_t) tableSize * 2);
            float peak = 0.0f;

            for (int f = 0; f < (int) cycles.size(); ++f)
            {
                std::fill (spec.begin(), spec.end(), 0.0f);
                const auto& c = cycles[(size_t) f];
                for (int i = 0; i < tableSize; ++i)
                    spec[(size_t) i] = i < (int) c.size() ? c[(size_t) i] : 0.0f;
                fft.performRealOnlyForwardTransform (spec.data());   // interleaved complex, N bins

                for (int m = 0; m < numMips; ++m)
                {
                    const int limit = 1024 >> m;
                    work = spec;
                    work[0] = work[1] = 0.0f;   // DC
                    for (int k = 1; k < tableSize; ++k)
                    {
                        const int h = k <= tableSize / 2 ? k : tableSize - k;
                        if (h > limit || h >= tableSize / 2)
                            work[(size_t) (2 * k)] = work[(size_t) (2 * k + 1)] = 0.0f;
                    }
                    fft.performRealOnlyInverseTransform (work.data());
                    auto* dst = const_cast<float*> (t->get (f, m));
                    for (int i = 0; i < tableSize; ++i)
                        dst[i] = work[(size_t) i];
                    dst[tableSize] = dst[0];
                    for (int i = 0; i < tableSize; ++i)
                            peak = juce::jmax (peak, std::abs (dst[i]));
                }
            }

            if (normalise && peak > 1.0e-6f)
                for (auto& v : t->data) v /= peak;
            return t;
        }

        /** Loads a WAV/AIFF wavetable: frames of 2048 samples (the common format);
            a shorter file is taken as one cycle and resampled. */
        static std::unique_ptr<Wavetable> fromFile (const juce::File& file)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            if (reader == nullptr || reader->lengthInSamples < 8)
                return nullptr;
            const int len = (int) juce::jmin ((juce::int64) tableSize * 256, reader->lengthInSamples);
            juce::AudioBuffer<float> buf (1, len);
            reader->read (&buf, 0, len, 0, true, false);
            const float* x = buf.getReadPointer (0);

            std::vector<std::vector<float>> cycles;
            if (len >= tableSize && len % tableSize == 0)
            {
                for (int f = 0; f < len / tableSize; ++f)
                    cycles.emplace_back (x + f * tableSize, x + (f + 1) * tableSize);
            }
            else
            {
                const int frameLen = len >= tableSize ? tableSize : len;
                const int nFrames = juce::jmax (1, len / frameLen);
                for (int f = 0; f < nFrames; ++f)
                {
                    std::vector<float> c ((size_t) tableSize);
                    for (int i = 0; i < tableSize; ++i)
                    {
                        const float pos = (float) i * (float) frameLen / (float) tableSize;
                        const int i0 = (int) pos;
                        const float fr = pos - (float) i0;
                        const float a = x[f * frameLen + i0], b = x[f * frameLen + (i0 + 1) % frameLen];
                        c[(size_t) i] = a + fr * (b - a);
                    }
                    cycles.push_back (std::move (c));
                }
            }
            return fromCycles (file.getFileNameWithoutExtension(), cycles);
        }
    };

    //==========================================================================
    /** Factory tables, generated once and shared by every instance. */
    class Library
    {
    public:
        static const Library& get()
        {
            static const Library lib;
            return lib;
        }

        const Wavetable* table (int i) const noexcept { return tables[(size_t) juce::jlimit (0, numBuiltinTables - 1, i)].get(); }
        const Wavetable* sub() const noexcept          { return subTable.get(); }

    private:
        static constexpr float twoPi = juce::MathConstants<float>::twoPi;
        static constexpr int nFrames = 32;

        template <typename Fn>
        static std::vector<std::vector<float>> make (Fn&& fn, int frames = nFrames)
        {
            std::vector<std::vector<float>> out ((size_t) frames, std::vector<float> ((size_t) tableSize));
            for (int f = 0; f < frames; ++f)
            {
                const float m = frames > 1 ? (float) f / (float) (frames - 1) : 0.0f;
                for (int i = 0; i < tableSize; ++i)
                    out[(size_t) f][(size_t) i] = fn ((float) i / (float) tableSize, m);
            }
            return out;
        }

        template <typename AmpFn>   // amplitude of harmonic h (1..) at morph m
        static std::vector<std::vector<float>> additive (AmpFn&& amp, int maxH = 256, int frames = nFrames)
        {
            std::vector<std::vector<float>> out ((size_t) frames, std::vector<float> ((size_t) tableSize, 0.0f));
            for (int f = 0; f < frames; ++f)
            {
                const float m = frames > 1 ? (float) f / (float) (frames - 1) : 0.0f;
                for (int h = 1; h <= maxH; ++h)
                {
                    const float a = amp (h, m);
                    if (std::abs (a) < 1.0e-5f) continue;
                    for (int i = 0; i < tableSize; ++i)
                        out[(size_t) f][(size_t) i] += a * std::sin (twoPi * (float) h * (float) i / (float) tableSize);
                }
            }
            return out;
        }

        static float saw (float p)  { return 2.0f * p - 1.0f; }
        static float tri (float p)  { return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; }
        static float sqr (float p)  { return p < 0.5f ? 1.0f : -1.0f; }
        static float sine (float p) { return std::sin (twoPi * p); }

        Library()
        {
            auto add = [this] (const char* n, std::vector<std::vector<float>> c) { tables.push_back (Wavetable::fromCycles (n, c)); };

            add ("Wax Basic", make ([] (float p, float m) {
                const float s = m * 3.0f;
                const int k = juce::jmin (2, (int) s);
                const float t = s - (float) k;
                const float w[4] { sine (p), tri (p), saw (p), sqr (p) };
                return w[k] + t * (w[k + 1] - w[k]);
            }));
            add ("Pulse Width", make ([] (float p, float m) { return p < 0.5f - 0.47f * m ? 1.0f : -1.0f; }));
            add ("Harmonic Stack", additive ([] (int h, float m) {
                const float top = std::pow (128.0f, m);
                return h <= (int) top + 1 ? 1.0f / (float) h * juce::jlimit (0.0f, 1.0f, top + 1.0f - (float) h) : 0.0f;
            }));
            add ("Vowel Morph", additive ([] (int h, float m) {
                static const float F[5][3] { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 2950 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
                const float s = m * 4.0f; const int k = juce::jmin (3, (int) s); const float t = s - (float) k;
                const float hz = 110.0f * (float) h;
                float a = 0.0f;
                for (int j = 0; j < 3; ++j)
                {
                    const float f = F[k][j] + t * (F[k + 1][j] - F[k][j]);
                    const float bw = 90.0f + 40.0f * (float) j;
                    a += std::exp (-std::pow ((hz - f) / bw, 2.0f)) * (j == 0 ? 1.0f : (j == 1 ? 0.6f : 0.3f));
                }
                return (0.08f + a) / std::sqrt ((float) h);
            }, 180));
            add ("FM Bells", make ([] (float p, float m) { return std::sin (twoPi * p + 8.0f * m * std::sin (twoPi * 2.0f * p)); }));
            add ("Hard Sync", make ([] (float p, float m) {
                const float r = 1.0f + 7.0f * m;
                const float q = p * r;
                return (2.0f * (q - std::floor (q)) - 1.0f) * (1.0f - 0.3f * p);
            }));
            add ("Fold Growl", make ([] (float p, float m) {
                float x = (1.0f + 9.0f * m) * (std::sin (twoPi * p) + 0.3f * std::sin (twoPi * 3.0f * p) * m);
                for (int i = 0; i < 8 && std::abs (x) > 1.0f; ++i)
                    x = x > 1.0f ? 2.0f - x : -2.0f - x;
                return x;
            }));
            add ("Psy Acid", additive ([] (int h, float m) {
                const float peak = 2.0f + 58.0f * m * m;
                return (1.0f / (float) h) * (1.0f + 5.0f * std::exp (-std::pow (((float) h - peak) / (1.5f + peak * 0.08f), 2.0f)));
            }));
            add ("Organ Bars", additive ([] (int h, float m) {
                static const int bars[] { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
                for (int b = 0; b < 9; ++b)
                    if (bars[b] == h)
                        return 0.5f + 0.5f * std::sin (twoPi * (m * (0.5f + 0.37f * (float) b) + 0.13f * (float) b));
                return 0.0f;
            }, 16));
            add ("Digital Steps", make ([] (float p, float m) {
                const float steps = std::round (std::pow (2.0f, 6.0f - 5.0f * m));
                return saw (std::floor (p * steps) / steps) + 1.0f / steps;
            }));
            add ("Grit", additive ([] (int h, float m) {
                const auto hash = [] (int a) { a = (a ^ 61) ^ (a >> 16); a *= 9; a ^= a >> 4; a *= 0x27d4eb2d; a ^= a >> 15; return (float) (a & 0xffff) / 65535.0f; };
                const float r = hash (h * 7919);
                return (r > 0.5f - 0.45f * m ? r : 0.0f) / std::pow ((float) h, 0.9f - 0.5f * m);
            }, 200));

            std::vector<std::vector<float>> s (5, std::vector<float> ((size_t) tableSize));
            for (int i = 0; i < tableSize; ++i)
            {
                const float p = (float) i / (float) tableSize;
                s[0][(size_t) i] = sine (p); s[1][(size_t) i] = tri (p); s[2][(size_t) i] = saw (p);
                s[3][(size_t) i] = sqr (p);  s[4][(size_t) i] = p < 0.25f ? 1.0f : -1.0f;
            }
            subTable = Wavetable::fromCycles ("Sub", s, false);
            // keep each sub wave near unit peak
            for (int f = 0; f < 5; ++f)
            {
                float pk = 0.0f;
                for (int i = 0; i < tableSize; ++i) pk = juce::jmax (pk, std::abs (subTable->get (f, 0)[i]));
                for (int m = 0; m < numMips; ++m)
                    for (int i = 0; i <= tableSize; ++i) const_cast<float*> (subTable->get (f, m))[i] /= juce::jmax (1.0e-6f, pk);
            }
        }

        std::vector<std::unique_ptr<Wavetable>> tables;
        std::unique_ptr<Wavetable> subTable;
    };
}
