#pragma once
// Shared by the Xpert multiband plugins (ShapeXpert, DriveXpert).
// Keep this file identical in every plugin folder.
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <vector>

namespace xpert
{
    //==========================================================================
    // Parameter text
    inline juce::String dbText (float v, int)   { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; }
    inline juce::String msText (float v, int)   { return juce::String (v, v < 10.0f ? 1 : 0) + " ms"; }
    inline juce::String pctText (float v, int)  { return juce::String (juce::roundToInt (v)) + " %"; }
    inline juce::String hzText (float v, int)
    {
        if (v < 1000.0f) return juce::String (juce::roundToInt (v)) + " Hz";
        return juce::String (v / 1000.0f, v < 10000.0f ? 2 : 1) + " kHz";
    }
    inline float numberFromText (const juce::String& t) { return t.retainCharacters ("0123456789.,-+").replaceCharacter (',', '.').getFloatValue(); }
    inline float hzFromText (const juce::String& t)     { return numberFromText (t) * (t.containsIgnoreCase ("k") ? 1000.0f : 1.0f); }

    inline std::unique_ptr<juce::AudioParameterFloat> floatParam (const juce::String& id, const juce::String& name,
                                                                  juce::NormalisableRange<float> range, float defaultValue,
                                                                  std::function<juce::String (float, int)> toText,
                                                                  std::function<float (const juce::String&)> fromText = numberFromText)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, defaultValue,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (toText))
                                                 .withValueFromStringFunction (std::move (fromText)));
    }

    inline std::unique_ptr<juce::AudioParameterBool> boolParam (const juce::String& id, const juce::String& name, bool def = false)
    {
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def);
    }

    /** Crossover frequency parameter: 20 Hz - 20 kHz, log feel. */
    inline std::unique_ptr<juce::AudioParameterFloat> crossoverParam (int index, float defaultHz)
    {
        juce::NormalisableRange<float> r (20.0f, 20000.0f,
            [] (float lo, float hi, float t) { return lo * std::pow (hi / lo, t); },
            [] (float lo, float hi, float v) { return std::log (v / lo) / std::log (hi / lo); },
            [] (float lo, float hi, float v) { return juce::jlimit (lo, hi, v); });
        return floatParam ("xover" + juce::String (index + 1), "Crossover " + juce::String (index + 1), r, defaultHz, hzText, hzFromText);
    }

    inline juce::String bandId (const char* base, int band) { return juce::String (base) + juce::String (band + 1); }

    //==========================================================================
    /** 4-band Linkwitz-Riley (24 dB/oct) crossover. The bands sum back to an
        all-pass of the input (flat magnitude): the lower bands get matching
        all-pass stages so every band carries the same phase. */
    class Crossover4
    {
    public:
        static constexpr int numBands = 4;

        void prepare (double sr, int maxBlock, int channels)
        {
            sampleRate = sr;
            const juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (1, maxBlock), (juce::uint32) juce::jmax (1, channels) };
            for (auto* f : { &s1, &s2, &s3, &ap12, &ap13, &ap23 })
                f->prepare (spec);
            for (auto* f : { &ap12, &ap13, &ap23 })
                f->setType (juce::dsp::LinkwitzRileyFilterType::allpass);
            initialised = false;
        }

        void reset() { for (auto* f : { &s1, &s2, &s3, &ap12, &ap13, &ap23 }) f->reset(); }

        /** Orders and spaces the three split points (min 1/3 octave apart). */
        static void constrain (std::array<float, 3>& f, double sr)
        {
            const float top = (float) juce::jmin (20000.0, sr * 0.45);
            const float gap = 1.26f;
            f[2] = juce::jlimit (20.0f * gap * gap, top, f[2]);
            f[1] = juce::jlimit (20.0f * gap, f[2] / gap, f[1]);
            f[0] = juce::jlimit (20.0f, f[1] / gap, f[0]);
        }

        /** Call once per block. Glides towards the targets so dragging is click free. */
        void setFrequencies (std::array<float, 3> target)
        {
            constrain (target, sampleRate);
            bool changed = ! initialised;
            for (size_t i = 0; i < 3; ++i)
            {
                const float next = initialised ? current[i] * std::pow (target[i] / current[i], 0.3f) : target[i];
                if (std::abs (next - current[i]) > 1.0e-3f * current[i]) changed = true;
                current[i] = next;
            }
            initialised = true;
            if (! changed) return;
            s1.setCutoffFrequency (current[0]);
            ap12.setCutoffFrequency (current[1]);
            s2.setCutoffFrequency (current[1]);
            ap13.setCutoffFrequency (current[2]);
            ap23.setCutoffFrequency (current[2]);
            s3.setCutoffFrequency (current[2]);
        }

        inline void split (int ch, float x, float* bands) noexcept
        {
            float low = 0.0f, rest = 0.0f;
            s1.processSample (ch, x, low, rest);
            float mid1 = 0.0f, rest2 = 0.0f;
            s2.processSample (ch, rest, mid1, rest2);
            float mid2 = 0.0f, high = 0.0f;
            s3.processSample (ch, rest2, mid2, high);
            low  = ap13.processSample (ch, ap12.processSample (ch, low));
            mid1 = ap23.processSample (ch, mid1);
            bands[0] = low; bands[1] = mid1; bands[2] = mid2; bands[3] = high;
        }

        const std::array<float, 3>& getFrequencies() const noexcept { return current; }

    private:
        double sampleRate = 44100.0;
        bool initialised = false;
        std::array<float, 3> current { 150.0f, 1500.0f, 6000.0f };
        juce::dsp::LinkwitzRileyFilter<float> s1, s2, s3, ap12, ap13, ap23;
    };

    //==========================================================================
    /** Lock-free single producer / single consumer sample queue for the analyser. */
    class SpectrumFifo
    {
    public:
        void push (const float* data, int n) noexcept
        {
            int s1, n1, s2, n2;
            fifo.prepareToWrite (n, s1, n1, s2, n2);
            if (n1 > 0) std::copy (data, data + n1, buffer.begin() + s1);
            if (n2 > 0) std::copy (data + n1, data + n1 + n2, buffer.begin() + s2);
            fifo.finishedWrite (n1 + n2);
        }

        int pull (float* dest, int maxSamples) noexcept
        {
            int s1, n1, s2, n2;
            fifo.prepareToRead (maxSamples, s1, n1, s2, n2);
            if (n1 > 0) std::copy (buffer.begin() + s1, buffer.begin() + s1 + n1, dest);
            if (n2 > 0) std::copy (buffer.begin() + s2, buffer.begin() + s2 + n2, dest + n1);
            fifo.finishedRead (n1 + n2);
            return n1 + n2;
        }

    private:
        static constexpr int capacity = 1 << 15;
        juce::AbstractFifo fifo { capacity };
        std::vector<float> buffer = std::vector<float> ((size_t) capacity, 0.0f);
    };

    //==========================================================================
    struct FactoryPreset
    {
        juce::String category, name;
        std::vector<std::pair<juce::String, float>> values;   // plain (real-unit) values; unlisted params use defaults
    };

    /** Factory presets (exposed to the host as programs) + user presets saved as files. */
    class PresetManager
    {
    public:
        PresetManager (juce::AudioProcessorValueTreeState& s, std::vector<FactoryPreset> factoryList, juce::String plugin)
            : state (s), factory (std::move (factoryList)), pluginName (std::move (plugin)) {}

        /** Parameters a factory preset leaves alone (track settings rather than sound). */
        std::function<bool (const juce::String&)> keepParameter;

        int getNumFactory() const noexcept                         { return (int) factory.size(); }
        const FactoryPreset& getFactory (int i) const              { return factory[(size_t) juce::jlimit (0, getNumFactory() - 1, i)]; }
        int getCurrentFactoryIndex() const noexcept                { return currentFactory.load(); }
        juce::String getCurrentName() const                        { return state.state.getProperty ("presetName", factory.empty() ? "Init" : factory.front().name).toString(); }
        int getVersion() const noexcept                            { return version.load(); }

        void loadFactory (int index)
        {
            if (factory.empty()) return;
            index = juce::jlimit (0, getNumFactory() - 1, index);
            for (auto* p : state.processor.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (keepParameter == nullptr || ! keepParameter (rp->getParameterID()))
                        rp->setValueNotifyingHost (rp->getDefaultValue());
            for (const auto& [id, value] : factory[(size_t) index].values)
                if (auto* p = state.getParameter (id))
                    p->setValueNotifyingHost (p->convertTo0to1 (value));
            setCurrent (factory[(size_t) index].name, index);
        }

        juce::File getUserFolder() const
        {
            return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("YourCompany").getChildFile (pluginName).getChildFile ("Presets");
        }

        juce::StringArray getUserPresetNames() const
        {
            juce::StringArray names;
            for (const auto& f : getUserFolder().findChildFiles (juce::File::findFiles, false, "*.xpreset"))
                names.add (f.getFileNameWithoutExtension());
            names.sortNatural();
            return names;
        }

        bool saveUser (const juce::String& name)
        {
            const auto clean = juce::File::createLegalFileName (name.trim());
            if (clean.isEmpty()) return false;
            auto folder = getUserFolder();
            folder.createDirectory();
            setCurrent (clean, -1);
            auto copy = state.copyState();
            copy.removeProperty ("editorScale", nullptr);
            if (auto xml = copy.createXml())
                return xml->writeTo (folder.getChildFile (clean + ".xpreset"));
            return false;
        }

        bool loadUser (const juce::String& name)
        {
            auto xml = juce::XmlDocument::parse (getUserFolder().getChildFile (name + ".xpreset"));
            if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
                return false;
            const auto tree = juce::ValueTree::fromXml (*xml);
            for (auto* p : state.processor.getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    const auto child = tree.getChildWithProperty ("id", rp->getParameterID());
                    const float v = child.isValid() ? (float) child.getProperty ("value") : rp->convertFrom0to1 (rp->getDefaultValue());
                    rp->setValueNotifyingHost (rp->convertTo0to1 (v));
                }
            setCurrent (name, -1);
            return true;
        }

        /** After the host restores a session. */
        void syncFromState()
        {
            currentFactory.store ((int) state.state.getProperty ("factoryIndex", 0));
            ++version;
        }

    private:
        void setCurrent (const juce::String& name, int factoryIndex)
        {
            state.state.setProperty ("presetName", name, nullptr);
            state.state.setProperty ("factoryIndex", factoryIndex, nullptr);
            currentFactory.store (factoryIndex);
            ++version;
        }

        juce::AudioProcessorValueTreeState& state;
        std::vector<FactoryPreset> factory;
        juce::String pluginName;
        std::atomic<int> currentFactory { 0 }, version { 0 };
    };

    //==========================================================================
    /** Common plumbing: parameters, presets/programs, state, meters, analyser feed. */
    class MultibandProcessorBase : public juce::AudioProcessor
    {
    public:
        MultibandProcessorBase (juce::AudioProcessorValueTreeState::ParameterLayout layout, std::vector<FactoryPreset> presets)
            : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                               .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
              parameters (*this, nullptr, "PARAMETERS", std::move (layout)),
              presetManager (parameters, std::move (presets), JucePlugin_Name)
        {
            if (presetManager.getNumFactory() > 0)
                parameters.state.setProperty ("presetName", presetManager.getFactory (0).name, nullptr);
        }

        bool hasEditor() const override                     { return true; }
        const juce::String getName() const override         { return JucePlugin_Name; }
        bool acceptsMidi() const override                   { return false; }
        bool producesMidi() const override                  { return false; }
        bool isMidiEffect() const override                  { return false; }
        double getTailLengthSeconds() const override        { return 0.0; }
        void releaseResources() override                    {}

        int getNumPrograms() override                       { return juce::jmax (1, presetManager.getNumFactory()); }
        int getCurrentProgram() override                    { return juce::jmax (0, presetManager.getCurrentFactoryIndex()); }
        void setCurrentProgram (int index) override
        {
            // Hosts often re-send the current program after restoring a session: ignore it so user tweaks survive.
            if (index != presetManager.getCurrentFactoryIndex())
                presetManager.loadFactory (index);
        }
        const juce::String getProgramName (int index) override
        {
            return presetManager.getNumFactory() > 0 ? presetManager.getFactory (index).name : juce::String ("Init");
        }
        void changeProgramName (int, const juce::String&) override {}

        bool isBusesLayoutSupported (const BusesLayout& layouts) const override
        {
            const auto out = layouts.getMainOutputChannelSet();
            if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
                return false;
            return layouts.getMainInputChannelSet() == out;
        }

        void getStateInformation (juce::MemoryBlock& dest) override
        {
            auto state = parameters.copyState();
            state.setProperty ("editorScale", editorScale.load(), nullptr);
            if (auto xml = state.createXml())
                copyXmlToBinary (*xml, dest);
        }

        void setStateInformation (const void* data, int size) override
        {
            if (auto xml = getXmlFromBinary (data, size))
                if (xml->hasTagName (parameters.state.getType()))
                {
                    auto tree = juce::ValueTree::fromXml (*xml);
                    editorScale.store (juce::jlimit (0.6f, 1.6f, (float) tree.getProperty ("editorScale", 1.0f)));
                    parameters.replaceState (tree);
                    presetManager.syncFromState();
                }
        }

        juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return parameters; }
        PresetManager& getPresetManager() noexcept                      { return presetManager; }
        SpectrumFifo& getSpectrumFifo() noexcept                        { return spectrumFifo; }
        double getCurrentSampleRate() const noexcept                    { return currentSampleRate.load(); }
        float takeInputPeak() noexcept                                  { return inputPeak.exchange (0.0f); }
        float takeOutputPeak() noexcept                                 { return outputPeak.exchange (0.0f); }
        float getEditorScale() const noexcept                           { return editorScale.load(); }
        void setEditorScale (float s) noexcept                          { editorScale.store (s); }
        float getLatencyMs() const noexcept                             { return (float) (1000.0 * getLatencySamples() / juce::jmax (1.0, currentSampleRate.load())); }

        static void storeMax (std::atomic<float>& a, float v) noexcept
        {
            auto cur = a.load();
            while (v > cur && ! a.compare_exchange_weak (cur, v)) {}
        }

    protected:
        std::atomic<float>* raw (const juce::String& id) { return parameters.getRawParameterValue (id); }

        void prepareBase (double sr, int maxBlock)
        {
            currentSampleRate.store (sr);
            monoScratch.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
        }

        void measureInput (const juce::AudioBuffer<float>& b, int numChannels) noexcept
        {
            float peak = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                peak = juce::jmax (peak, b.getMagnitude (ch, 0, b.getNumSamples()));
            storeMax (inputPeak, peak);
        }

        void measureOutput (const juce::AudioBuffer<float>& b, int numChannels) noexcept
        {
            float peak = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                peak = juce::jmax (peak, b.getMagnitude (ch, 0, b.getNumSamples()));
            storeMax (outputPeak, peak);

            const int total = b.getNumSamples();
            const float scale = numChannels > 1 ? 0.5f : 1.0f;
            for (int start = 0; start < total; start += (int) monoScratch.size())
            {
                const int n = juce::jmin ((int) monoScratch.size(), total - start);
                for (int i = 0; i < n; ++i)
                {
                    float s = 0.0f;
                    for (int ch = 0; ch < numChannels; ++ch)
                        s += b.getSample (ch, start + i);
                    monoScratch[(size_t) i] = s * scale;
                }
                spectrumFifo.push (monoScratch.data(), n);
            }
        }

        juce::AudioProcessorValueTreeState parameters;
        PresetManager presetManager;

    private:
        SpectrumFifo spectrumFifo;
        std::vector<float> monoScratch;
        std::atomic<double> currentSampleRate { 44100.0 };
        std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f }, editorScale { 1.0f };
    };
}
