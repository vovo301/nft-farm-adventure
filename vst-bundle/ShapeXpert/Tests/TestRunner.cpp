// Offline checks for ShapeXpert (not part of the plugin binary).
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

    void setParam (ShapeXpertAudioProcessor& p, const juce::String& id, float plain)
    {
        auto* param = p.getValueTreeState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    }

    // Drum-like hits: noisy burst + 80 Hz body, 4 per second.
    std::vector<float> drums (int n)
    {
        std::vector<float> x ((size_t) n);
        juce::Random rnd (1);
        for (int i = 0; i < n; ++i)
        {
            const double t = (double) (i % 12000) / sr;
            x[(size_t) i] = (float) (0.5 * std::exp (-t / 0.08) * std::sin (juce::MathConstants<double>::twoPi * 80.0 * t)
                                   + 0.3 * std::exp (-t / 0.02) * (rnd.nextFloat() * 2.0f - 1.0f));
        }
        return x;
    }

    std::vector<float> run (ShapeXpertAudioProcessor& p, const std::vector<float>& in)
    {
        std::vector<float> out (in.size());
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        for (size_t start = 0; start < in.size(); start += block)
        {
            const int n = (int) juce::jmin ((size_t) block, in.size() - start);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i) { buf.setSample (0, i, in[start + (size_t) i]); buf.setSample (1, i, in[start + (size_t) i]); }
            p.processBlock (buf, midi);
            for (int i = 0; i < n; ++i) out[start + (size_t) i] = buf.getSample (0, i);
        }
        return out;
    }

    float rms (const std::vector<float>& x, size_t from = 0)
    {
        double s = 0; for (size_t i = from; i < x.size(); ++i) s += (double) x[i] * x[i];
        return (float) std::sqrt (s / (double) juce::jmax ((size_t) 1, x.size() - from));
    }

    float peak (const std::vector<float>& x, size_t from = 0)
    {
        float m = 0; for (size_t i = from; i < x.size(); ++i) m = juce::jmax (m, std::abs (x[i]));
        return m;
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto input = drums ((int) sr * 3);

    std::printf ("Neutral settings\n");
    {
        ShapeXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        const auto out = run (p, input);
        bool finite = true; for (auto v : out) finite = finite && std::isfinite (v);
        check (finite, "output is finite");
        check (std::abs (juce::Decibels::gainToDecibels (rms (out, 4800) / rms (input, 4800))) < 0.5f, "bands sum back to unity level (crossover is flat)");
        check (p.getLatencySamples() == juce::roundToInt (0.002 * sr), "reports 2 ms lookahead latency");
    }

    std::printf ("Attack +12 dB / Release -12 dB\n");
    {
        ShapeXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        for (int b = 0; b < 4; ++b) { setParam (p, xpert::bandId ("attack", b), 12.0f); setParam (p, xpert::bandId ("release", b), -12.0f); setParam (p, xpert::bandId ("length", b), 20.0f); }
        const auto out = run (p, input);
        check (peak (out, 4800) > peak (input, 4800) * 1.8f, "hits get louder (" + juce::String (peak (out, 4800) / peak (input, 4800), 2) + "x peak)");
        // tail energy: 100-250 ms after each hit
        double tin = 0, tout = 0;
        for (size_t i = 12000; i < input.size(); ++i) { const auto ph = i % 12000; if (ph > 4800 && ph < 12000) { tin += input[i] * input[i]; tout += out[i] * out[i]; } }
        check (tout < tin * 0.25, "tails get quieter");
        check (p.getBandTriggers (0) >= 8, "detects the hits (" + juce::String (p.getBandTriggers (0)) + " in band 1)");
    }

    std::printf ("Presets\n");
    {
        ShapeXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        check (p.getNumPrograms() >= 20, juce::String (p.getNumPrograms()) + " factory presets");
        bool ok = true;
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            p.setCurrentProgram (i);
            const auto out = run (p, std::vector<float> (input.begin(), input.begin() + 24000));
            for (auto v : out) ok = ok && std::isfinite (v) && std::abs (v) < 8.0f;
        }
        check (ok, "every preset produces sane output");
        p.setCurrentProgram (3);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        ShapeXpertAudioProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.getPresetManager().getCurrentName() == p.getProgramName (3), "state restores preset name");
        check (std::abs (q.getValueTreeState().getRawParameterValue ("attack1")->load()
                         - p.getValueTreeState().getRawParameterValue ("attack1")->load()) < 1.0e-4f, "state restores parameters");
    }

    if (argc > 1)
    {
        ShapeXpertAudioProcessor p;
        p.prepareToPlay (sr, block);
        p.setCurrentProgram (3);
        run (p, input);
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        run (p, input);
        for (int k = 0; k < 20; ++k) { juce::MessageManager::getInstance()->runDispatchLoopUntil (40); run (p, std::vector<float> (input.begin(), input.begin() + 2048)); }
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::File (argv[1]).deleteFile();
        juce::FileOutputStream stream ((juce::File (argv[1])));
        juce::PNGImageFormat().writeImageToStream (image, stream);
        std::printf ("Editor snapshot: %s\n", argv[1]);
    }

    std::printf (failures == 0 ? "\nALL PASSED\n" : "\n%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
