#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "WaxPresets.h"

WaxXpertAudioProcessor::WaxXpertAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", wax::createLayout (ids)),
      presetManager (parameters, wax::factoryPresets(), JucePlugin_Name)
{
    for (const auto& id : ids)
        raw.push_back (parameters.getRawParameterValue (id));
    values.assign (raw.size(), 0.0f);
    ctx.v = values.data();
    for (auto& t : userTables) t.store (nullptr);
    for (auto& l : globalLfos) l.rng = &lfoRng;
    for (int l = 0; l < wax::numLfos; ++l) setLfoShape (l, wax::LfoShape());
    noteMap.fill (-1);
    presetManager.keepParameter = [] (const juce::String& id) { return id.startsWith ("kick"); };
    if (presetManager.getNumFactory() > 0)
        parameters.state.setProperty ("presetName", presetManager.getFactory (0).name, nullptr);
    wax::Library::get();   // build factory tables now, not on the audio thread
}

bool WaxXpertAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void WaxXpertAudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    ctx.sampleRate = sr;
    for (auto& v : voices) v.prepare (sr);
    fx.prepare (sr, juce::jmax (16, samplesPerBlock));
    scratchL.assign ((size_t) juce::jmax (16, samplesPerBlock), 0.0f);
    scratchR.assign ((size_t) juce::jmax (16, samplesPerBlock), 0.0f);
}

const wax::Wavetable* WaxXpertAudioProcessor::getTable (int osc) const noexcept
{
    const int t = juce::roundToInt (raw[(size_t) (wax::P::osc (osc) + wax::P::Table)]->load());
    if (t >= wax::numBuiltinTables)
        if (auto* u = userTables[(size_t) osc].load()) return u;
    return wax::Library::get().table (juce::jmin (t, wax::numBuiltinTables - 1));
}

bool WaxXpertAudioProcessor::installTable (int osc, std::unique_ptr<wax::Wavetable> t)
{
    if (t == nullptr) return false;
    const juce::ScopedLock sl (loadLock);
    userTables[(size_t) osc].store (t.get());
    ownedTables.push_back (std::move (t));
    if (auto* p = parameters.getParameter (ids[wax::P::osc (osc) + wax::P::Table]))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) wax::numBuiltinTables));
    return true;
}

bool WaxXpertAudioProcessor::loadUserWavetable (int osc, const juce::File& file)
{
    if (! installTable (osc, wax::Wavetable::fromFile (file))) return false;
    userPaths[(size_t) osc] = file.getFullPathName();
    genSpec[(size_t) osc] = {};
    voiceText[(size_t) osc] = {};
    voicePhones[(size_t) osc] = {};
    return true;
}

bool WaxXpertAudioProcessor::loadVoiceWavetable (int osc, const juce::String& text, bool autoSpeak)
{
    if (text.trim().isEmpty()) return false;
    wax::gen::Speech info;
    if (! installTable (osc, wax::gen::speechTable (text, &info))) return false;
    userPaths[(size_t) osc] = {};
    genSpec[(size_t) osc] = {};
    voiceText[(size_t) osc] = text.trim();
    voicePhones[(size_t) osc] = info.phones;

    if (autoSpeak)
    {
        auto setPlain = [this] (const juce::String& id, float v)
        {
            if (auto* p = parameters.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
        };
        const juce::String q = osc == 0 ? "a" : "b";
        setPlain (q + "On", 1.0f);
        setPlain (q + "Pos", 0.0f);
        // Env 3 sweeps WT Pos 0 -> 100 % over the length of the text
        setPlain ("e3Att", info.seconds); setPlain ("e3ACurve", 0.0f); setPlain ("e3Hold", 0.0005f);
        setPlain ("e3Dec", 1.0f); setPlain ("e3Sus", 100.0f); setPlain ("e3Rel", 0.3f);
        const int dst = (osc == 0 ? wax::DOscA : wax::DOscB) + wax::DPos;
        int slot = -1;
        for (int s = 0; s < wax::numSlots && slot < 0; ++s)
        {
            const int b = wax::P::slot (s);
            const int src = (int) raw[(size_t) (b + wax::P::MSrc)]->load(), d = (int) raw[(size_t) (b + wax::P::MDst)]->load();
            if ((src == wax::SEnv3 && d == dst) || src == wax::SNone) slot = s;
        }
        if (slot >= 0)
        {
            const juce::String p = "m" + juce::String (slot + 1);
            setPlain (p + "Src", (float) wax::SEnv3); setPlain (p + "Via", (float) wax::SNone);
            setPlain (p + "Dst", (float) dst); setPlain (p + "Amt", 100.0f);
        }
    }
    return true;
}

wax::gen::PromptResult WaxXpertAudioProcessor::generateFromPrompt (const juce::String& prompt, int variation)
{
    // GENERATE is repeatable (seed from the words); every VARIATE draws a new seed, so presses never repeat
    const juce::int64 seed = variation == 0 ? prompt.trim().toLowerCase().hashCode64()
                                            : juce::Random::getSystemRandom().nextInt64();
    juce::Random rng (seed);
    auto res = wax::gen::Prompt::build (prompt, variation);
    auto setV = [&] (const juce::String& id, float x)
    {
        for (auto& kv : res.preset.values) if (kv.first == id) { kv.second = x; return; }
        res.preset.values.push_back ({ id, x });
    };
    auto getV = [&] (const juce::String& id, float def)
    {
        for (auto& kv : res.preset.values) if (kv.first == id) return kv.second;
        return def;
    };
    const bool tonal = wax::ai::tonal (res.sound);

    // architecture variation: warp, filter flavour, movement - different on every VARIATE
    if (variation > 0 && tonal)
    {
        if (rng.nextFloat() < 0.5f)
        {
            static const int warps[] { 2, 3, 4, 5, 6, 8 };
            setV ("aWarpMode", (float) warps[rng.nextInt (6)]);
            setV ("aWarp", 10.0f + rng.nextFloat() * 50.0f);
        }
        if (rng.nextFloat() < 0.35f && getV ("f1On", 1.0f) > 0.5f)
        {
            static const int lp[] { 0, 1, 12 };   // LP 12, LP 24, Psy LP
            setV ("f1Type", (float) lp[rng.nextInt (3)]);
        }
        if (rng.nextFloat() < 0.6f)   // add a slow movement of the wavetable position
        {
            int slot = 0;
            for (int m = 1; m <= wax::numSlots; ++m) if ((int) getV ("m" + juce::String (m) + "Src", 0) != wax::SNone) slot = m;
            if (slot < wax::numSlots)
            {
                const juce::String m = "m" + juce::String (slot + 1);
                const bool lfo = rng.nextBool();
                setV (m + "Src", (float) (lfo ? wax::SLfo3 : wax::SEnv3));
                setV (m + "Dst", (float) (wax::DOscA + wax::DPos));
                setV (m + "Amt", (rng.nextBool() ? 1.0f : -1.0f) * (20.0f + rng.nextFloat() * 45.0f));
                if (lfo) { setV ("l3Shape", (float) rng.nextInt (3)); setV ("l3Rate", 0.05f + rng.nextFloat() * 0.8f); setV ("l3Mode", 0.0f); }
                else { setV ("e3Att", 0.0005f); setV ("e3Dec", 0.2f + rng.nextFloat() * 2.0f); setV ("e3Sus", rng.nextFloat() * 60.0f); }
            }
        }
        setV ("aPos", juce::jlimit (0.0f, 100.0f, getV ("aPos", 67.0f) + (rng.nextFloat() - 0.5f) * 40.0f));
    }

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! rp->getParameterID().startsWith ("kick"))   // KICK LOCK belongs to the track, not the patch
                rp->setValueNotifyingHost (rp->getDefaultValue());
    for (const auto& [id, value] : res.preset.values)
        if (auto* p = parameters.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    for (int l = 0; l < wax::numLfos; ++l)
        setLfoShape (l, wax::LfoShape::preset (0));

    // a brand-new wavetable from the words + the seed (pitched sounds only)
    for (int o = 0; o < wax::numOsc; ++o) genSpec[(size_t) o] = {};
    if (tonal)
    {
        auto spec = wax::ai::designTable (prompt, rng);
        if (installSpec (0, spec)) res.tags.add ("new wavetable");
        if (getV ("bOn", 0.0f) > 0.5f && rng.nextFloat() < 0.5f)
            installSpec (1, wax::ai::designTable (prompt, rng));
    }

    parameters.state.setProperty ("presetName", res.preset.name, nullptr);
    parameters.state.setProperty ("factoryIndex", -1, nullptr);
    presetManager.syncFromState();
    resetKickCal();
    lastPrompt = res;
    lastPromptText = prompt.trim();
    return res;
}

bool WaxXpertAudioProcessor::installSpec (int osc, const wax::ai::TableSpec& spec)
{
    if (! installTable (osc, spec.build())) return false;
    genSpec[(size_t) osc] = spec.toString();
    userPaths[(size_t) osc] = {};
    voiceText[(size_t) osc] = {};
    voicePhones[(size_t) osc] = {};
    return true;
}

//==============================================================================
juce::String WaxXpertAudioProcessor::aiCatalog (bool compact) const
{
    // compact: for a local model on a CPU every prompt token costs time, so keep what shapes a sound and
    // write the matrix source / destination lists once instead of for each of the slots
    static const juce::StringArray skip { "aHold", "aPhase", "aRand", "bPhase", "bRand", "subF1", "subF2", "noiseF1", "noiseF2", "noisePan", "subPan",
                                          "macro1", "macro2", "macro3", "macro4", "poly", "legato", "glideLegato", "bend", "velAmp", "eco",
                                          "transpose", "noteLo", "noteHi", "velCurve", "arpLatch", "arpSteps", "arpSwing",
                                          "l1Phase", "l2Phase", "l3Phase", "l4Phase", "l1Smooth", "l2Smooth", "l3Smooth", "l4Smooth",
                                          "l1Uni", "l2Uni", "l3Uni", "l4Uni", "dlyLo", "dlyHi", "revWidth" };
    juce::String out, srcList, dstList;
    for (auto* p : getParameters())
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (rp == nullptr) continue;
        const auto id = rp->getParameterID();
        if (id.startsWith ("kick") || (id.startsWith ("st") && id.containsAnyOf ("0123456789"))) continue;   // track settings, arp steps
        if (compact)
        {
            const bool slot = id.startsWithChar ('m') && id.substring (1, 2).containsOnly ("0123456789");
            if (skip.contains (id) || id.contains ("Curve") || id.startsWith ("e4") || id.startsWith ("l4") || id.startsWith ("arp")) continue;
            if (slot && id.substring (1).getIntValue() > 6) continue;
            if (slot && ! id.endsWith ("Amt"))
            {
                auto* c = dynamic_cast<juce::AudioParameterChoice*> (rp);
                if (c != nullptr && (id.endsWith ("Src") ? srcList : dstList).isEmpty())
                {
                    juce::StringArray opts;
                    for (int i = 0; i < c->choices.size(); ++i) opts.add (juce::String (i) + "=" + c->choices[i]);
                    (id.endsWith ("Src") ? srcList : dstList) = opts.joinIntoString (", ");
                }
                out << id << " | " << (id.endsWith ("Dst") ? "DEST list" : "SOURCE list") << "\n";
                continue;
            }
        }
        out << id << " | " << rp->getName (64) << " | ";
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (rp))
        {
            juce::StringArray opts;
            for (int i = 0; i < c->choices.size(); ++i) opts.add (juce::String (i) + "=" + c->choices[i]);
            out << opts.joinIntoString (", ");
        }
        else if (dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr) out << "0/1";
        else
        {
            const auto& r = rp->getNormalisableRange();
            out << juce::String (r.start, 4) << " .. " << juce::String (r.end, 4);
        }
        out << " | " << rp->getText (rp->getDefaultValue(), 32) << "\n";
    }
    if (compact)
        out << "\nSOURCE list (mNSrc, mNVia): " << srcList << "\nDEST list (mNDst): " << dstList << "\n";
    return out;
}

juce::String WaxXpertAudioProcessor::buildAiRequest (const juce::String& prompt, bool variation, bool local)
{
    const auto key = prompt.trim().toLowerCase();
    if (! variation) aiHistory[key].clear();
    const auto system = wax::ai::systemPrompt (aiCatalog (local));
    const auto user = wax::ai::userPrompt (prompt, aiHistory[key], juce::Random::getSystemRandom().nextInt (1000000));
    return local ? wax::ai::ollamaBody (wax::ai::Settings::ollamaModel(), system, user)
                 : wax::ai::requestBody (system, user);
}

bool WaxXpertAudioProcessor::generateWithAI (const juce::String& prompt, bool variation)
{
    const int engine = wax::ai::Settings::engine();
    const bool local = engine == wax::ai::Settings::Ollama;
    const auto apiKey = wax::ai::Settings::key();
    if (engine == wax::ai::Settings::Offline || (! local && apiKey.isEmpty())) return false;
    if (prompt.trim().isEmpty() || ai->state.load() == 1) return false;
    const auto body = buildAiRequest (prompt, variation, local);
    const auto host = wax::ai::Settings::ollamaHost();
    const auto modelName = wax::ai::Settings::ollamaModel();
    {
        const juce::ScopedLock sl (ai->lock);
        ai->message = local ? "Designing on your computer (" + modelName + ")..." : juce::String ("Claude is designing the sound...");
        ai->description = {};
        ai->started = juce::Time::getMillisecondCounterHiRes();
    }
    ai->state = 1;
    auto shared = ai;
    juce::Thread::launch ([this, shared, apiKey, body, prompt, local, host, modelName]
    {
        auto stop = [shared] { return ! shared->alive.load(); };
        auto note = [shared] (const juce::String& m) { const juce::ScopedLock sl (shared->lock); shared->message = m; };
        auto send = [&] { return local ? wax::ai::callOllama (host, modelName, body, stop, note) : wax::ai::call (apiKey, body, stop); };
        auto reply = send();
        if (! reply.ok && reply.retry && ! stop()) reply = send();
        if (stop()) return;
        juce::MessageManager::callAsync ([this, shared, reply, prompt, local, modelName]
        {
            if (! shared->alive.load()) return;   // the plugin was closed meanwhile
            juce::String err;
            const bool ok = reply.ok && applyDesign (reply.design, prompt, err);
            const juce::ScopedLock sl (shared->lock);
            shared->finished = juce::Time::getMillisecondCounterHiRes();
            if (ok)
            {
                shared->message = local ? "Designed by " + modelName : juce::String ("Designed by Claude");
                shared->description = reply.design.getProperty ("description", juce::var()).toString();
                shared->state = 2;
            }
            else
            {
                shared->message = reply.ok ? err : reply.error;
                shared->state = 3;
            }
        });
    });
    return true;
}

WaxXpertAudioProcessor::AiStatus WaxXpertAudioProcessor::getAiStatus() const
{
    const juce::ScopedLock sl (ai->lock);
    AiStatus s;
    s.state = ai->state.load();
    s.message = ai->message;
    s.description = ai->description;
    const double end = s.state == 1 ? juce::Time::getMillisecondCounterHiRes() : ai->finished;
    s.seconds = ai->started > 0.0 ? (end - ai->started) * 0.001 : 0.0;
    return s;
}

bool WaxXpertAudioProcessor::applyDesign (const juce::var& d, const juce::String& prompt, juce::String& error)
{
    auto* params = d.getProperty ("params", juce::var()).getArray();
    if (params == nullptr || params->isEmpty()) { error = "The design has no parameters."; return false; }

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! rp->getParameterID().startsWith ("kick"))
                rp->setValueNotifyingHost (rp->getDefaultValue());
    for (int l = 0; l < wax::numLfos; ++l)
        setLfoShape (l, wax::LfoShape::preset (0));

    int applied = 0;
    wax::gen::PromptResult res;
    for (auto& item : *params)
    {
        const auto id = item.getProperty ("id", juce::var()).toString();
        const double value = item.getProperty ("value", 0.0);
        if (id.startsWith ("kick") || ! std::isfinite (value)) continue;
        if (auto* p = parameters.getParameter (id))
        {
            p->setValueNotifyingHost (p->convertTo0to1 ((float) value));   // clamps to the range
            res.preset.values.push_back ({ id, (float) value });
            ++applied;
        }
    }
    if (applied == 0) { error = "None of the parameters matched."; return false; }

    for (int o = 0; o < wax::numOsc; ++o)
    {
        genSpec[(size_t) o] = {};
        const auto t = d.getProperty (o == 0 ? "oscA_wavetable" : "oscB_wavetable", juce::var());
        if (t.isObject())
        {
            auto spec = wax::ai::TableSpec::fromVar (t);
            if (spec.isValid())
            {
                spec.name = "AI: " + spec.name;
                installSpec (o, spec);
                if (auto* p = parameters.getParameter (ids[wax::P::osc (o) + wax::P::On]))
                    p->setValueNotifyingHost (1.0f);
            }
        }
    }

    const auto name = d.getProperty ("name", "AI sound").toString().trim();
    const auto description = d.getProperty ("description", juce::var()).toString().trim();
    aiHistory[prompt.trim().toLowerCase()].add (name + ": " + description);
    res.sound = name;
    res.tags.add ("claude");   // marks an AI design (shows the description instead of tags)
    res.preset.category = "Generated";
    res.preset.name = "AI: " + name.substring (0, 28);
    parameters.state.setProperty ("presetName", res.preset.name, nullptr);
    parameters.state.setProperty ("factoryIndex", -1, nullptr);
    presetManager.syncFromState();
    resetKickCal();
    lastPrompt = res;
    lastPromptText = prompt.trim();
    return true;
}

//==============================================================================
bool WaxXpertAudioProcessor::loadKickLoop (const juce::File& file)
{
    auto r = wax::kick::Reference::fromFile (file);
    if (r == nullptr) return false;
    const juce::ScopedLock sl (loadLock);
    kickRef.store (r.get());
    ownedKicks.push_back (std::move (r));
    kickPath = file.getFullPathName();
    return true;
}

bool WaxXpertAudioProcessor::loadKickLoop (const juce::AudioBuffer<float>& buffer, double sr, const juce::String& name)
{
    auto r = wax::kick::Reference::fromBuffer (buffer, sr, name);
    if (r == nullptr) return false;
    const juce::ScopedLock sl (loadLock);
    kickRef.store (r.get());
    ownedKicks.push_back (std::move (r));
    kickPath = {};
    return true;
}

void WaxXpertAudioProcessor::clearKickLoop()
{
    kickRef.store (nullptr);
    kickPath = {};
}

/** KICK LOCK at note-on.
    1. Finds the start phase that best follows the kick inside the chosen window, weighting each
       moment by the kick level AND by how close the kick's pitch is to the bass: the transient and
       the early pitch sweep don't pull the result however loud they are.
    2. A silent voice starts directly at that phase; a sounding voice (retrigger) keeps its phase
       and glides into place, so there is never a jump.
    3. The voice then keeps following the kick while the window lasts (see Voice::steer). */
void WaxXpertAudioProcessor::applyKickLock (wax::Voice& vc)
{
    const float* v = values.data();
    vc.endKickTrack();
    if (v[wax::P::Kick + wax::P::KOn] < 0.5f) return;
    const auto* ref = kickRef.load();
    if (ref == nullptr) return;
    if (! blockPlaying) { kickLive.skipped.fetch_add (1); return; }

    const double bpm = ctx.bpm;
    const double beats = blockPpq + (double) eventOffset / sampleRate * bpm / 60.0
                         - (double) v[wax::P::Kick + wax::P::KOffset] * 0.001 * bpm / 60.0;
    const double tb = ref->secondsSinceHit (beats, bpm);
    const double from = v[wax::P::Kick + wax::P::KFrom] * 0.001;
    const double to = from + v[wax::P::Kick + wax::P::KLen] * 0.001;
    if (tb < 0.0 || tb > ref->lengthSeconds() - 0.02)
    {
        kickLive.sinceHit.store ((float) tb); kickLive.skipped.fetch_add (1);
        return;
    }
    const double trim = juce::degreesToRadians ((double) v[wax::P::Kick + wax::P::KTrim]);
    const float startPitch = vc.getPitch();
    const bool serial = v[wax::P::FRoute] > 0.5f;
    const bool sounding = vc.ampLevel() > 0.02f && v[wax::P::Kick + wax::P::KGlide] > 0.05f;
    if (sounding) vc.restorePrevPhases();   // no jump: glide from where the wave is

    auto filterPath = [&] (bool f1, bool f2, double hz)
    {
        auto resp = [&] (int f)
        {
            const int b = wax::P::filt (f);
            if (v[b + wax::P::FOn] < 0.5f) return std::complex<double> (1.0, 0.0);
            const float cut = wax::cutoffFromNorm (wax::normFromCutoff (v[b + wax::P::FCut]))
                              * std::pow (2.0f, ((float) vc.note - 60.0f) * v[b + wax::P::FKey] * 0.01f / 12.0f);
            return wax::filterResponse ((int) v[b + wax::P::FType], cut, v[b + wax::P::FRes] * 0.01f, v[b + wax::P::FMix] * 0.01f, hz, sampleRate);
        };
        if (f1 && serial) return resp (1) * resp (0);
        if (f1 && f2) return resp (0) + resp (1);
        if (f1) return resp (0);
        if (f2) return resp (1);
        return std::complex<double> (1.0, 0.0);
    };

    // returns the start phase (cycles) and fills the readout
    bool outsideWin = false;
    finishKickMeasure();
    const double cal = kickCalFor (vc.note);
    auto solve = [&] (double hz, std::complex<double> sys, float defaultBase, bool report, float& out) -> bool
    {
        if (std::abs (sys) < 1.0e-6 || hz <= 0.0) return false;
        double w = 0.0;
        bool outside = false;
        const auto S = ref->correlate (tb, hz, from, to, &w, &outside);
        if (w <= 1.0e-3 || std::abs (S) < 1.0e-9) return false;
        const double psi = std::arg (S) + trim;                     // wanted phase of the bass fundamental
        const double p = (psi - std::arg (sys) - cal) / wax::kick::twoPi;   // cal: learned from the real output
        out = (float) (p - std::floor (p));
        if (report)
        {
            outsideWin = outside;
            const double defPsi = wax::kick::twoPi * defaultBase + std::arg (sys);
            kickLive.noteHz.store ((float) hz);
            kickLive.lockedPsi.store ((float) psi);
            kickLive.defaultPsi.store ((float) defPsi);
            kickLive.corrDeg.store ((float) juce::radiansToDegrees (std::remainder (psi - defPsi, wax::kick::twoPi)));
            kickLive.matchAfter.store ((float) (std::real (S * std::polar (1.0, -psi)) / w));
            kickLive.matchBefore.store ((float) (std::real (S * std::polar (1.0, -defPsi)) / w));
        }
        return true;
    };

    std::array<std::complex<double>, 3> harm {};
    std::array<bool, 3> use {};
    std::array<float, 3> freeStart {};
    std::array<double, 3> pathHz {}, sysArg {};
    bool reported = false, any = false;
    for (int o = 0; o < wax::numOsc; ++o)
    {
        const int b = wax::P::osc (o);
        if (v[b + wax::P::On] < 0.5f || ctx.tables[(size_t) o] == nullptr) continue;
        const auto* t = ctx.tables[(size_t) o];
        const float fpos = juce::jlimit (0.0f, 1.0f, v[b + wax::P::Pos] * 0.01f) * (float) (t->frames - 1);
        const int f0 = (int) fpos, f1 = juce::jmin (t->frames - 1, f0 + 1);
        const float ft = fpos - (float) f0;
        const auto h = wax::kick::firstHarmonic (t->get (f0, 0), wax::tableSize) * (1.0 - ft)
                     + wax::kick::firstHarmonic (t->get (f1, 0), wax::tableSize) * (double) ft;
        const float semis = startPitch + 12.0f * v[b + wax::P::Oct] + v[b + wax::P::Semi] + v[b + wax::P::Fine] * 0.01f;
        const double hz = 440.0 * std::pow (2.0, (semis - 69.0) / 12.0);
        const auto sys = h * filterPath (v[b + wax::P::ToF1] > 0.5f, v[b + wax::P::ToF2] > 0.5f, hz);
        const float base = v[b + wax::P::Phase] / 360.0f;
        float p = 0.0f;
        if (solve (hz, sys, base, ! reported, p))
        {
            freeStart[(size_t) o] = sounding ? vc.oscPhase (o) : base;
            if (! sounding) vc.lockOscPhase (o, p);
            harm[(size_t) o] = h; use[(size_t) o] = true; pathHz[(size_t) o] = hz; sysArg[(size_t) o] = std::arg (sys);
            reported = true; any = true;
        }
    }
    if (v[wax::P::Sub + wax::P::SOn] > 0.5f)
    {
        const auto h = wax::kick::firstHarmonic (wax::Library::get().sub()->get ((int) v[wax::P::Sub + wax::P::SWave], 0), wax::tableSize);
        const double hz = 440.0 * std::pow (2.0, (startPitch + 12.0f * v[wax::P::Sub + wax::P::SOct] - 69.0) / 12.0);
        const auto sys = h * filterPath (v[wax::P::Sub + wax::P::SF1] > 0.5f, v[wax::P::Sub + wax::P::SF2] > 0.5f, hz);
        float p = 0.0f;
        if (solve (hz, sys, 0.0f, ! reported, p))
        {
            freeStart[2] = sounding ? vc.subPhaseNow() : 0.0f;
            if (! sounding) vc.lockSubPhase (p);
            harm[2] = h; use[2] = true; pathHz[2] = hz; sysArg[2] = std::arg (sys);
            reported = true; any = true;
        }
    }
    kickLive.sinceHit.store ((float) tb);
    kickLive.outside.store (outsideWin);
    if (! any) { kickLive.skipped.fetch_add (1); return; }

    const auto id = ++kickTraceId;
    for (int i = 0; i < wax::KickTrace::n; ++i)
    {
        kickTrace.locked[(size_t) i].store (0.0f); kickTrace.free[(size_t) i].store (0.0f); kickTrace.weight[(size_t) i].store (0.0f);
    }
    kickTrace.filled.store (0);
    kickTrace.owner.store (id);
    vc.beginKickTrack (tb, harm, use, sounding, id, freeStart, sysArg);
    vc.setKickAdj (cal);
    if (! sounding) vc.warmFilters (v, harm, use, pathHz, sampleRate);   // start with the filters settled
    kickLive.glided.store (sounding);
    kickLive.locks.fetch_add (1);
}

//==============================================================================
double WaxXpertAudioProcessor::kickCalFor (int note) const noexcept
{
    if (note < 0 || note > 127) return 0.0;
    if (kickCalValid[(size_t) note]) return kickCal[(size_t) note];
    for (int d = 1; d <= 12; ++d)   // the phase an FX adds changes slowly with pitch: borrow a neighbour
        for (int s : { note - d, note + d })
            if (s >= 0 && s < 128 && kickCalValid[(size_t) s]) return kickCal[(size_t) s];
    return 0.0;
}

void WaxXpertAudioProcessor::finishKickMeasure()
{
    if (kickMeas.id != 0 && kickMeas.windows >= 1 && kickMeas.note >= 0 && kickMeas.note < 128)
    {
        // what the loop settled on for this note becomes its starting point next time
        for (auto& vc : voices)
            if (vc.kickId() == kickMeas.id)
            {
                kickCal[(size_t) kickMeas.note] = (float) vc.kickAdj();
                kickCalValid[(size_t) kickMeas.note] = true;
                kickLive.calDeg.store ((float) juce::radiansToDegrees (vc.kickAdj()));
                break;
            }
    }
    kickMeas = {};
}

void WaxXpertAudioProcessor::measureKick (const float* mono, int numSamples)
{
    if (kickCalReset.exchange (false))
    {
        kickCalValid.fill (false);
        kickMeas = {};
    }
    const auto* ref = ctx.kick;
    wax::Voice* tracked = nullptr;
    int tracking = 0;
    for (auto& vc : voices)
        if (vc.isKickTracking()) { tracked = &vc; ++tracking; }
    if (ref == nullptr || tracking != 1 || ! blockPlaying)   // only a single tracked note can be told apart in the mix
    {
        if (tracking == 0 && kickMeas.id != 0) finishKickMeasure();
        return;
    }
    auto& vc = *tracked;
    const double hz = vc.kickHz();
    if (hz < 15.0 || hz > 400.0) return;
    if (vc.kickId() != kickMeas.id)
    {
        finishKickMeasure();
        kickMeas.id = vc.kickId();
        kickMeas.note = vc.note;
    }
    const double tEnd = vc.kickTime();
    const int span = juce::jmin (numSamples, (int) std::floor ((tEnd - vc.kickStart()) * sampleRate));
    if (span <= 0) return;
    const int period2 = juce::jmax (32, (int) std::round (2.0 * sampleRate / hz));   // two bass periods
    const double trim = ctx.kickTrim;
    for (int i = numSamples - span; i < numSamples; ++i)
    {
        const double t = tEnd - (double) (numSamples - i) / sampleRate;
        if (t - vc.kickStart() < 0.015) continue;   // skip the note's own start (attack, filter settling)
        if (kickMeas.count == 0) kickMeas.wsum = t;  // window start time
        const double x = mono[i];
        // flat window over whole bass periods: harmonics, the sub octave and 2f terms cancel exactly
        kickMeas.z += x * std::polar (1.0, -(ref->phaseAt (t) + trim));
        kickMeas.energy += std::abs (x);
        if (++kickMeas.count < period2) continue;

        // one window done: how far is the real bass fundamental from the kick?
        const double tMid = 0.5 * (kickMeas.wsum + t);
        const double w = ref->weight (tMid, hz, ctx.kickFrom, ctx.kickTo);
        const double coherence = kickMeas.energy > 1.0e-9 ? std::abs (kickMeas.z) / kickMeas.energy : 0.0;
        if (w > 0.05 && coherence > 0.2)
        {
            const double r = std::arg (kickMeas.z);   // + = bass ahead of the kick
            const double step = juce::jlimit (-1.0, 1.0, 0.5 * juce::jmin (1.0, 2.0 * w) * r);
            vc.addKickAdj (step);
            ++kickMeas.windows;
            kickLive.measuredDeg.store ((float) juce::radiansToDegrees (r));
            kickLive.measures.fetch_add (1);
            // the PHASE ERROR display shows what was measured on the output
            if (kickTrace.owner.load() == vc.kickId())
            {
                const double tw0 = kickMeas.wsum - vc.kickStart(), tw1 = t - vc.kickStart();
                for (int k = juce::jmax (0, (int) (tw0 / wax::KickTrace::step)); k <= (int) (tw1 / wax::KickTrace::step) && k < wax::KickTrace::n; ++k)
                    kickTrace.locked[(size_t) k].store ((float) juce::radiansToDegrees (r));
            }
        }
        kickMeas.z = {}; kickMeas.energy = 0.0; kickMeas.count = 0;
    }
}

juce::String WaxXpertAudioProcessor::getUserWavetableName (int osc) const
{
    if (auto* u = userTables[(size_t) osc].load()) return u->name;
    return "(no WAV loaded)";
}

void WaxXpertAudioProcessor::readParameters()
{
    for (size_t i = 0; i < raw.size(); ++i)
        values[i] = raw[i]->load (std::memory_order_relaxed);

    ctx.numActiveSlots = 0;
    for (int s = 0; s < wax::numSlots; ++s)
    {
        const int b = wax::P::slot (s);
        const int src = (int) values[(size_t) (b + wax::P::MSrc)], dst = (int) values[(size_t) (b + wax::P::MDst)];
        const float amt = values[(size_t) (b + wax::P::MAmt)] * 0.01f;
        if (src == wax::SNone || dst == wax::DNone || std::abs (amt) < 1.0e-4f) continue;
        ctx.slots[(size_t) ctx.numActiveSlots++] = { src, (int) values[(size_t) (b + wax::P::MVia)], dst, amt };
    }
    for (int o = 0; o < wax::numOsc; ++o)
        ctx.tables[(size_t) o] = getTable (o);
    for (int l = 0; l < wax::numLfos; ++l)
    {
        ctx.lfoTables[(size_t) l] = getLfoTable (l);
        globalLfos[(size_t) l].custom = ctx.lfoTables[(size_t) l];
    }
}

void WaxXpertAudioProcessor::setLfoShape (int l, wax::LfoShape shape)
{
    shape.sanitise();
    lfoShapes[(size_t) l] = std::move (shape);
    const int next = 1 - lfoTableIdx[(size_t) l].load();
    lfoShapes[(size_t) l].render (lfoTables[(size_t) l][(size_t) next].data());
    lfoTableIdx[(size_t) l].store (next);
}

void WaxXpertAudioProcessor::updateGlobalLfos (float dt, double ppq, bool synced)
{
    for (int l = 0; l < wax::numLfos; ++l)
    {
        const int b = wax::P::lfo (l);
        const int sync = (int) values[(size_t) (b + wax::P::LSync)];
        auto& g = globalLfos[(size_t) l];
        double rate = sync == 0 ? (double) values[(size_t) (b + wax::P::LRate)] : (double) ctx.bpm / 60.0 / wax::syncBeats (sync);
        if (sync > 0 && synced)
        {
            const double ph = ppq / wax::syncBeats (sync) + values[(size_t) (b + wax::P::LPhase)] / 360.0;
            const float newPhase = (float) (ph - std::floor (ph));
            if (newPhase < g.phase) { g.held = lfoRng.nextFloat() * 2.0f - 1.0f; g.prev = g.next; g.next = lfoRng.nextFloat() * 2.0f - 1.0f; }
            g.phase = newPhase;
            rate = 0.0;
        }
        float v = g.step ((int) values[(size_t) (b + wax::P::LShape)], rate, dt, false, values[(size_t) (b + wax::P::LSmooth)] * 0.01f);
        ctx.globalLfo[(size_t) l] = v;
    }
}

void WaxXpertAudioProcessor::noteOn (int note, float velocity)
{
    const float* v = values.data();
    const bool mono = v[wax::P::Voice + wax::P::Mono] > 0.5f;
    const bool legato = v[wax::P::Voice + wax::P::Legato] > 0.5f;
    const bool glideOn = v[wax::P::Voice + wax::P::Glide] > 0.0015f;
    const bool glideLegatoOnly = v[wax::P::Voice + wax::P::GlideLegato] > 0.5f;
    sustained[(size_t) note] = false;

    if (mono)
    {
        const bool overlapping = ! heldNotes.empty();
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
        heldNotes.push_back (note);
        auto& vc = voices[0];
        for (size_t i = 1; i < voices.size(); ++i)
            if (voices[i].isActive()) voices[i].kill();
        const bool glide = glideOn && vc.isActive() && (overlapping || ! glideLegatoOnly);
        vc.age = ++noteCounter;
        const bool keep = legato && overlapping && vc.isActive();
        vc.start (note, velocity, ctx, keep, glide, vc.getPitch());
        if (! keep) applyKickLock (vc);
        lastPitch = (float) note;
        return;
    }

    const int poly = juce::jlimit (1, 32, (int) v[wax::P::Voice + wax::P::Poly]);
    int gated = 0;
    wax::Voice* oldestGated = nullptr;
    for (auto& vc : voices)
        if (vc.isActive() && vc.gate)
        {
            ++gated;
            if (oldestGated == nullptr || vc.age < oldestGated->age) oldestGated = &vc;
        }
    if (gated >= poly && oldestGated != nullptr)
        oldestGated->kill();

    wax::Voice* target = nullptr;
    for (auto& vc : voices)
        if (! vc.isActive()) { target = &vc; break; }
    if (target == nullptr)   // pool exhausted: reuse the oldest releasing voice
        for (auto& vc : voices)
            if (target == nullptr || (vc.isReleasing() && vc.age < target->age)) target = &vc;

    const bool glide = glideOn && (! glideLegatoOnly || gated > 0);
    target->age = ++noteCounter;
    target->start (note, velocity, ctx, false, glide, lastPitch);
    applyKickLock (*target);
    lastPitch = (float) note;
}

void WaxXpertAudioProcessor::noteOff (int note)
{
    const bool mono = values[wax::P::Voice + wax::P::Mono] > 0.5f;
    if (sustainPedal) { sustained[(size_t) note] = true; if (! mono) return; }

    if (mono)
    {
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
        auto& vc = voices[0];
        if (vc.note != note || sustainPedal) return;
        if (! heldNotes.empty())
        {
            const int back = heldNotes.back();
            if (values[wax::P::Voice + wax::P::Glide] > 0.0015f) vc.glideTo (back);
            else vc.start (back, vc.velocity, ctx, true, false, (float) back);
            lastPitch = (float) back;
        }
        else vc.release();
        return;
    }
    for (auto& vc : voices)
        if (vc.isActive() && vc.gate && vc.note == note) vc.release();
}

void WaxXpertAudioProcessor::inputNoteOn (int note, float velocity)
{
    const float* v = values.data();
    if (note < (int) v[wax::P::Arp + wax::P::NoteLo] || note > (int) v[wax::P::Arp + wax::P::NoteHi]) { noteMap[(size_t) note] = -1; return; }
    const int played = juce::jlimit (0, 127, note + (int) v[wax::P::Arp + wax::P::Transpose]);
    noteMap[(size_t) note] = played;
    const float e = std::pow (2.0f, v[wax::P::Arp + wax::P::VelCurve] * 0.015f);
    velocity = std::pow (juce::jlimit (0.0f, 1.0f, velocity), e);

    if (v[wax::P::Arp + wax::P::ArpOn] > 0.5f)
    {
        const bool latch = v[wax::P::Arp + wax::P::ArpLatch] > 0.5f;
        if (latch && arpPhysical == 0) arpHeld.clear();
        if (arpHeld.empty()) { arpPos = 0.0; arpNextStep = 0; arpNoteIdx = 0; arpLastEnd = -10.0; }
        arpHeld.erase (std::remove_if (arpHeld.begin(), arpHeld.end(), [played] (auto& h) { return h.first == played; }), arpHeld.end());
        arpHeld.push_back ({ played, velocity });
        ++arpPhysical;
        return;
    }
    noteOn (played, velocity);
}

void WaxXpertAudioProcessor::inputNoteOff (int note)
{
    const int played = noteMap[(size_t) note];
    noteMap[(size_t) note] = -1;
    if (played < 0) return;
    if (values[wax::P::Arp + wax::P::ArpOn] > 0.5f)
    {
        arpPhysical = juce::jmax (0, arpPhysical - 1);
        if (values[wax::P::Arp + wax::P::ArpLatch] < 0.5f)
            arpHeld.erase (std::remove_if (arpHeld.begin(), arpHeld.end(), [played] (auto& h) { return h.first == played; }), arpHeld.end());
        return;
    }
    noteOff (played);
}

void WaxXpertAudioProcessor::stopArp()
{
    for (auto& o : arpOffs) noteOff (o.note);
    arpOffs.clear();
    arpHeld.clear();
    arpPhysical = 0;
    arpStepLive.store (-1);
}

void WaxXpertAudioProcessor::triggerArpStep (long long k, double stepSamples)
{
    const float* v = values.data();
    const int steps = juce::jlimit (1, wax::P::numSteps, (int) v[wax::P::Arp + wax::P::ArpSteps]);
    const int s = (int) (((k % steps) + steps) % steps);
    arpStepLive.store (s);
    if (v[wax::P::stepOn (s)] < 0.5f || arpHeld.empty()) return;

    const int mode = (int) v[wax::P::Arp + wax::P::ArpMode];
    const int octaves = juce::jlimit (1, 4, (int) v[wax::P::Arp + wax::P::ArpOct]);
    std::vector<std::pair<int, float>> base = arpHeld;
    if (mode != 4) std::sort (base.begin(), base.end());
    std::vector<std::pair<int, float>> seq;
    for (int o = 0; o < octaves; ++o)
        for (auto& b : base) seq.push_back ({ b.first + 12 * o, b.second });

    std::vector<std::pair<int, float>> play;
    if (mode == 6) play = base;
    else
    {
        std::vector<std::pair<int, float>> order = seq;
        if (mode == 1 || mode == 3) std::reverse (order.begin(), order.end());
        if ((mode == 2 || mode == 3) && seq.size() > 1)
            for (int i = (int) order.size() - 2; i >= 1; --i) order.push_back (order[(size_t) i]);
        const auto& pick = mode == 5 ? seq[(size_t) arpRng.nextInt ((int) seq.size())] : order[(size_t) (arpNoteIdx % (int) order.size())];
        ++arpNoteIdx;
        play.push_back (pick);
    }

    const int trans = (int) v[wax::P::stepNote (s)];
    const float velScale = v[wax::P::stepVel (s)] * 0.01f;
    const double gate = juce::jmax (16.0, stepSamples * v[wax::P::Arp + wax::P::ArpGate] * 0.01);
    for (auto& [note, vel] : play)
    {
        const int nn = juce::jlimit (0, 127, note + trans);
        for (auto it = arpOffs.begin(); it != arpOffs.end();)
            if (it->note == nn) { noteOff (nn); it = arpOffs.erase (it); } else ++it;
        noteOn (nn, juce::jmax (0.01f, vel * velScale));
        arpOffs.push_back ({ nn, gate });
    }
}

void WaxXpertAudioProcessor::runArp (int n, double ppqStart, bool playing)
{
    const bool on = values[wax::P::Arp + wax::P::ArpOn] > 0.5f;
    if (! on)
    {
        if (arpWasOn) stopArp();
        arpWasOn = false;
        return;
    }
    arpWasOn = true;
    if (values[wax::P::Arp + wax::P::ArpLatch] < 0.5f && arpPhysical == 0) arpHeld.clear();

    const int rate = (int) values[wax::P::Arp + wax::P::ArpRate];
    const double beats = rate == 0 ? 0.25 : wax::syncBeats (rate);
    const double stepSamples = beats * 60.0 / ctx.bpm * sampleRate;

    for (auto it = arpOffs.begin(); it != arpOffs.end();)
    {
        it->samples -= n;
        if (it->samples <= 0) { noteOff (it->note); it = arpOffs.erase (it); } else ++it;
    }

    const double posStart = playing ? ppqStart / beats : arpPos;
    const double posEnd = posStart + (double) n / stepSamples;
    if (arpHeld.empty())
        arpStepLive.store (-1);
    else
    {
        if (playing && (! arpWasPlaying || std::abs (posStart - arpLastEnd) > 0.5))
            arpNextStep = (long long) std::ceil (posStart - 1.0e-6);
        const double swing = values[wax::P::Arp + wax::P::ArpSwing] * 0.01 * 0.5;
        for (int guard = 0; guard < 8; ++guard)
        {
            const double t = (double) arpNextStep + ((arpNextStep & 1) ? swing : 0.0);
            if (t >= posEnd) break;
            triggerArpStep (arpNextStep, stepSamples);
            ++arpNextStep;
        }
    }
    arpPos = posEnd;
    arpLastEnd = posEnd;
    arpWasPlaying = playing;
}

void WaxXpertAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                 inputNoteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())           inputNoteOff (m.getNoteNumber());
    else if (m.isPitchWheel())        bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
    else if (m.isChannelPressure())   after = (float) m.getChannelPressureValue() / 127.0f;
    else if (m.isAftertouch())
    {
        for (auto& vc : voices)
            if (vc.isActive() && vc.note == m.getNoteNumber()) vc.polyAfter = (float) m.getAfterTouchValue() / 127.0f;
    }
    else if (m.isController())
    {
        const int cc = m.getControllerNumber();
        if (cc == 1) wheel = (float) m.getControllerValue() / 127.0f;
        else if (cc == 64)
        {
            sustainPedal = m.getControllerValue() >= 64;
            if (! sustainPedal)
                for (int n = 0; n < 128; ++n)
                    if (sustained[(size_t) n]) { sustained[(size_t) n] = false; noteOff (n); }
        }
        else if (cc == 123 || cc == 120)
        {
            heldNotes.clear();
            arpHeld.clear(); arpPhysical = 0;
            for (auto& vc : voices) if (vc.isActive()) (cc == 120 ? vc.kill() : vc.release());
        }
    }
}

void WaxXpertAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto startTicks = juce::Time::getHighResolutionTicks();
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if ((int) scratchL.size() < numSamples) { scratchL.resize ((size_t) numSamples); scratchR.resize ((size_t) numSamples); }
    std::fill (scratchL.begin(), scratchL.begin() + numSamples, 0.0f);
    std::fill (scratchR.begin(), scratchR.begin() + numSamples, 0.0f);

    readParameters();
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    double ppq = 0.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) ctx.bpm = (float) juce::jlimit (20.0, 999.0, *b);
            if (auto p = pos->getPpqPosition()) ppq = *p;
            playing = pos->getIsPlaying();
        }
    blockPpq = ppq; blockPlaying = playing;
    kickLive.playing.store (playing);
    kickLive.bpm.store (ctx.bpm);
    if (const auto* kr = kickRef.load(); kr != nullptr && playing)
    {
        double lp = std::fmod (ppq - (double) values[wax::P::Kick + wax::P::KOffset] * 0.001 * ctx.bpm / 60.0, (double) kr->loopBeats);
        kickLive.loopPos.store ((float) (lp < 0.0 ? lp + kr->loopBeats : lp));
    }
    else kickLive.loopPos.store (-1.0f);
    {
        const float* kv = values.data() + wax::P::Kick;
        ctx.kick = kv[wax::P::KOn] > 0.5f ? kickRef.load() : nullptr;
        ctx.kickFrom = kv[wax::P::KFrom] * 0.001;
        ctx.kickTo = ctx.kickFrom + kv[wax::P::KLen] * 0.001;
        ctx.kickGlide = kv[wax::P::KGlide] * 0.001;
        ctx.kickTrim = juce::degreesToRadians ((double) kv[wax::P::KTrim]);
        ctx.kickFollow = kv[wax::P::KFollow] * 0.01f;
        ctx.kickTrace = &kickTrace;
    }
    ctx.wheel = wheel; ctx.after = after; ctx.bend = bend;

    const float glideT = values[wax::P::Voice + wax::P::Glide];
    auto midiIt = midi.cbegin();
    float* outL = scratchL.data();
    float* outR = scratchR.data();
    voiceFxValid = false;
    int maxActive = 0;

    for (int start = 0; start < numSamples; start += wax::ctrlBlock)
    {
        const int n = juce::jmin (wax::ctrlBlock, numSamples - start);
        for (; midiIt != midi.cend() && (*midiIt).samplePosition < start + n; ++midiIt)
        {
            eventOffset = (*midiIt).samplePosition;
            handleMidi ((*midiIt).getMessage());
        }
        eventOffset = start;
        ctx.wheel = wheel; ctx.after = after; ctx.bend = bend;
        runArp (n, ppq + (double) start / sampleRate * ctx.bpm / 60.0, playing);

        const float dt = (float) n / (float) sampleRate;
        updateGlobalLfos (dt, ppq + (double) start / sampleRate * ctx.bpm / 60.0, playing);
        const float glideCoef = glideT <= 0.0015f ? 1.0f : 1.0f - std::exp (-dt * 4.0f / glideT);

        int active = 0;
        wax::Voice* newest = nullptr;
        for (auto& vc : voices)
            if (vc.isActive() && (newest == nullptr || vc.age > newest->age)) newest = &vc;
        for (auto& vc : voices)
        {
            if (! vc.isActive()) continue;
            ++active;
            vc.render (ctx, outL + start, outR + start, n, glideCoef, &vc == newest ? voiceFxMod.data() : nullptr);
        }
        if (newest != nullptr) voiceFxValid = true;
        maxActive = juce::jmax (maxActive, active);
    }
    activeVoices.store (maxActive);

    {
        const wax::Voice* newest = nullptr;
        for (auto& vc : voices)
            if (vc.isActive() && (newest == nullptr || vc.age > newest->age)) newest = &vc;
        live.active.store (newest != nullptr);
        for (int l = 0; l < wax::numLfos; ++l)
        {
            const bool free = (int) values[(size_t) (wax::P::lfo (l) + wax::P::LMode)] == 0;
            live.lfo[(size_t) l].store (newest != nullptr && ! free ? newest->getLfo (l) : ctx.globalLfo[(size_t) l]);
            live.lfoPhase[(size_t) l].store (newest != nullptr && ! free ? newest->getLfoPhase (l) : globalLfos[(size_t) l].phase);
        }
        if (newest != nullptr)
        {
            const auto& m = newest->getMods();
            for (size_t d = 0; d < m.size(); ++d) live.mod[d].store (m[d]);
            for (int e = 0; e < wax::numEnvs; ++e) live.env[(size_t) e].store (newest->getEnv (e));
        }
        else
        {
            for (auto& m : live.mod) m.store (0.0f);
            for (auto& e : live.env) e.store (0.0f);
        }
    }

    // FX destinations: from the newest voice (it sees every source); else from global sources only
    if (! voiceFxValid)
    {
        float src[wax::srcCount] {};
        for (int l = 0; l < wax::numLfos; ++l) src[wax::SLfo1 + l] = values[(size_t) (wax::P::lfo (l) + wax::P::LUni)] > 0.5f ? 0.5f * (ctx.globalLfo[(size_t) l] + 1.0f) : ctx.globalLfo[(size_t) l];
        src[wax::SWheel] = wheel; src[wax::SAfter] = after; src[wax::SBend] = bend;
        for (int m = 0; m < wax::numMacros; ++m) src[wax::SMac1 + m] = values[(size_t) (wax::P::Macro + m)] * 0.01f;
        voiceFxMod.fill (0.0f);
        for (int s = 0; s < ctx.numActiveSlots; ++s)
        {
            const auto& sl = ctx.slots[(size_t) s];
            if (sl.dst >= wax::DFxFirst)
                voiceFxMod[(size_t) (sl.dst - wax::DFxFirst)] += src[sl.src] * (sl.via == wax::SNone ? 1.0f : src[sl.via]) * sl.amt;
        }
    }
    fxMod = voiceFxMod;

    fx.process (outL, outR, numSamples, values.data(), fxMod.data(), ctx.bpm);

    const float master = juce::Decibels::decibelsToGain (values[wax::P::Voice + wax::P::Master], -48.0f)
                         * juce::jmax (0.0f, 1.0f + fxMod[(size_t) (wax::DMaster - wax::DFxFirst)]);
    const int chans = buffer.getNumChannels();
    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        const float l = outL[i] * master, r = outR[i] * master;
        if (chans > 1) { buffer.setSample (0, i, l); buffer.setSample (1, i, r); }
        else buffer.setSample (0, i, 0.5f * (l + r));
        peak = juce::jmax (peak, std::abs (l), std::abs (r));
        outL[i] = 0.5f * (l + r);
    }
    measureKick (outL, numSamples);
    scopeFifo.push (outL, numSamples);
    auto cur = outputPeak.load();
    while (peak > cur && ! outputPeak.compare_exchange_weak (cur, peak)) {}

    const double secs = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks);
    const float load = (float) (secs / ((double) numSamples / sampleRate));
    cpuLoad.store (cpuLoad.load() * 0.9f + load * 0.1f);
}

void WaxXpertAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = parameters.copyState();
    state.setProperty ("editorScale", editorScale.load(), nullptr);
    for (int o = 0; o < wax::numOsc; ++o)
    {
        state.setProperty ("userWav" + juce::String (o), userPaths[(size_t) o], nullptr);
        state.setProperty ("voice" + juce::String (o), voiceText[(size_t) o], nullptr);
        state.setProperty ("genTable" + juce::String (o), genSpec[(size_t) o], nullptr);
    }
    for (int l = 0; l < wax::numLfos; ++l)
        state.setProperty ("lfoDraw" + juce::String (l), lfoShapes[(size_t) l].toString(), nullptr);
    if (const auto* kr = kickRef.load())
    {
        state.setProperty ("kickPath", kickPath, nullptr);
        state.setProperty ("kickRef", kr->toString(), nullptr);
    }
    else { state.removeProperty ("kickPath", nullptr); state.removeProperty ("kickRef", nullptr); }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void WaxXpertAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (parameters.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            editorScale.store (juce::jlimit (0.6f, 1.6f, (float) tree.getProperty ("editorScale", 1.0f)));
            parameters.replaceState (tree);
            for (int l = 0; l < wax::numLfos; ++l)
                if (tree.hasProperty ("lfoDraw" + juce::String (l)))
                    setLfoShape (l, wax::LfoShape::fromString (tree.getProperty ("lfoDraw" + juce::String (l)).toString()));
            for (int o = 0; o < wax::numOsc; ++o)
            {
                const juce::File f (tree.getProperty ("userWav" + juce::String (o)).toString());
                const auto voice = tree.getProperty ("voice" + juce::String (o)).toString();
                const auto gspec = tree.getProperty ("genTable" + juce::String (o)).toString();
                genSpec[(size_t) o] = {};
                if (f.existsAsFile() || voice.isNotEmpty() || gspec.isNotEmpty())
                {
                    const auto table = tree.getChildWithProperty ("id", ids[wax::P::osc (o) + wax::P::Table]).getProperty ("value");
                    if (voice.isNotEmpty()) loadVoiceWavetable (o, voice, false);
                    else if (gspec.isNotEmpty()) installSpec (o, wax::ai::TableSpec::fromString (gspec));
                    else loadUserWavetable (o, f);
                    if (auto* p = parameters.getParameter (ids[wax::P::osc (o) + wax::P::Table]))
                        p->setValueNotifyingHost (p->convertTo0to1 ((float) table));
                }
            }
            if (auto r = wax::kick::Reference::fromString (tree.getProperty ("kickRef").toString()))
            {
                const juce::ScopedLock sl (loadLock);
                kickRef.store (r.get());
                ownedKicks.push_back (std::move (r));
                kickPath = tree.getProperty ("kickPath").toString();
            }
            presetManager.syncFromState();
        }
}

juce::AudioProcessorEditor* WaxXpertAudioProcessor::createEditor()
{
    return new WaxXpertAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WaxXpertAudioProcessor();
}
