#pragma once
// WaxXpert AI sound design.
//
// Two engines behind the GEN page's prompt box:
//   1. CLAUDE (online, needs the user's Anthropic API key): Claude designs the whole patch -
//      parameters, modulation routes and the harmonic content of new wavetables for OSC A/B -
//      from the description. Every press asks for a clearly different design.
//   2. GENERATOR (offline): the keyword engine picks the sound family, then a spectral designer
//      builds brand-new morphing wavetables and varies the architecture with a fresh seed on
//      every VARIATE, so no two presses sound alike.
//
// The API key lives in the user's settings file (never in the DAW session or a preset) and is
// only ever shown masked (last 4 characters).
#include <JuceHeader.h>
#include "WaxTables.h"
#include "WaxGen.h"
#include <vector>
#include <cmath>

namespace wax::ai
{
    //==========================================================================
    //  Wavetable from harmonic amplitudes (one list per frame)
    //==========================================================================
    struct TableSpec
    {
        juce::String name;
        std::vector<std::vector<float>> frames;   // [frame][harmonic-1], amplitude 0..1
        static constexpr int maxFrames = 32, maxHarmonics = 256;

        bool isValid() const
        {
            for (auto& f : frames) for (auto a : f) if (a > 1.0e-4f) return true;
            return false;
        }

        void sanitise()
        {
            if ((int) frames.size() > maxFrames) frames.resize ((size_t) maxFrames);
            for (auto& f : frames)
            {
                if ((int) f.size() > maxHarmonics) f.resize ((size_t) maxHarmonics);
                for (auto& a : f) a = std::isfinite (a) ? juce::jlimit (0.0f, 1.0f, std::abs (a)) : 0.0f;
            }
        }

        /** Additive synthesis of every frame (sine phase, exact integer-harmonic lookup). */
        std::unique_ptr<Wavetable> build() const
        {
            if (frames.empty() || ! isValid()) return nullptr;
            static const std::vector<float> sinTab = [] {
                std::vector<float> s ((size_t) tableSize);
                for (int i = 0; i < tableSize; ++i) s[(size_t) i] = (float) std::sin (juce::MathConstants<double>::twoPi * i / tableSize);
                return s;
            }();
            std::vector<std::vector<float>> cycles;
            for (auto& f : frames)
            {
                std::vector<float> c ((size_t) tableSize, 0.0f);
                for (int h = 1; h <= (int) f.size() && h < tableSize / 2; ++h)
                {
                    const float a = f[(size_t) h - 1];
                    if (a <= 1.0e-5f) continue;
                    // spread the start phases a little (fixed pattern) so the wave doesn't spike
                    const int off = (h * h * 37) & tableMask;
                    for (int i = 0; i < tableSize; ++i) c[(size_t) i] += a * sinTab[(size_t) ((h * i + (h > 1 ? off : 0)) & tableMask)];
                }
                cycles.push_back (std::move (c));
            }
            return Wavetable::fromCycles (name.isEmpty() ? juce::String ("AI table") : name, cycles);
        }

        juce::String toString() const
        {
            juce::Array<juce::var> fs;
            for (auto& f : frames)
            {
                juce::Array<juce::var> h;
                for (auto a : f) h.add (std::round (a * 10000.0f) / 10000.0f);
                fs.add (h);
            }
            auto* o = new juce::DynamicObject();
            o->setProperty ("name", name);
            o->setProperty ("frames", fs);
            return juce::JSON::toString (juce::var (o), true);
        }

        static TableSpec fromVar (const juce::var& v)
        {
            TableSpec t;
            t.name = v.getProperty ("name", "AI table").toString();
            auto frames = v.getProperty ("frames", juce::var());
            if (auto* fa = frames.getArray())
                for (auto& f : *fa)
                {
                    // accepts [a1, a2, ...] or { "harmonics": [...] }
                    const auto list = f.isArray() ? f : f.getProperty ("harmonics", juce::var());
                    std::vector<float> h;
                    if (auto* ha = list.getArray()) for (auto& a : *ha) h.push_back ((float) (double) a);
                    t.frames.push_back (std::move (h));
                }
            t.sanitise();
            return t;
        }
        static TableSpec fromString (const juce::String& s) { return fromVar (juce::JSON::parse (s)); }
    };

    //==========================================================================
    //  Offline spectral designer: new tables from the words + a seed
    //==========================================================================
    inline TableSpec designTable (const juce::String& prompt, juce::Random& rng, int frames = 16)
    {
        const auto t = " " + gen::fold (prompt) + " ";
        auto has = [&] (std::initializer_list<const char*> ws) { for (auto* w : ws) if (t.contains (w)) return true; return false; };
        const bool bright = has ({ "bright", "brilh", "claro", "aere", "agud", "shin" });
        const bool dark = has ({ "dark", "escur", "sombr", "abafad", "muffl", "fechad", "grave" });
        const bool soft = has ({ "soft", "suave", "warm", "quent", "doce", "delicad" });
        const bool hollow = has ({ "hollow", "oco", "square", "quadrad", "clarinet", "flaut", "flute" });
        const bool metal = has ({ "metal", "bell", "sino", "glass", "vidro", "cristal", "chime", "gong" });
        const bool vocal = has ({ "voz", "vocal", "choir", "coro", "vowel", "vogal", "voice", "aah", "ooh", "talk" });
        const bool harsh = has ({ "agress", "suj", "dirty", "harsh", "distor", "brutal", "growl", "pesad", "heavy", "acid" });

        constexpr int H = 96;
        const int keys = 2 + rng.nextInt (3);
        std::vector<std::vector<float>> kf;
        for (int k = 0; k < keys; ++k)
        {
            float roll = 1.0f + (rng.nextFloat() - 0.5f) * 0.5f;
            if (bright) roll = 0.55f + rng.nextFloat() * 0.35f;
            if (dark)   roll = 1.6f + rng.nextFloat() * 0.8f;
            if (soft)   roll = juce::jmax (roll, 1.3f + rng.nextFloat() * 0.5f);
            if (harsh)  roll = juce::jmin (roll, 0.7f + rng.nextFloat() * 0.3f);
            std::vector<float> a ((size_t) H, 0.0f);
            for (int h = 1; h <= H; ++h)
                a[(size_t) h - 1] = 1.0f / std::pow ((float) h, roll) * (0.7f + 0.6f * rng.nextFloat());

            const float evenK = hollow ? rng.nextFloat() * 0.12f : (rng.nextFloat() < 0.5f ? 0.05f + rng.nextFloat() * 0.6f : 1.0f);
            for (int h = 2; h <= H; h += 2) a[(size_t) h - 1] *= evenK;

            auto bump = [&] (float centre, float width, float gain)
            {
                for (int h = 1; h <= H; ++h)
                {
                    const float d = ((float) h - centre) / width;
                    a[(size_t) h - 1] *= 1.0f + gain * std::exp (-d * d);
                }
            };
            if (vocal)   // two formants: F1 around harmonics 3-8, F2 around 10-24
            {
                bump (3.0f + rng.nextFloat() * 5.0f, 1.5f, 6.0f + rng.nextFloat() * 6.0f);
                bump (10.0f + rng.nextFloat() * 14.0f, 2.5f, 5.0f + rng.nextFloat() * 6.0f);
            }
            else if (metal)   // sparse, stretched partials: emphasise a non-harmonic ladder
            {
                const float ratio = 2.2f + rng.nextFloat() * 3.4f;
                for (float c = ratio; c < (float) H; c *= ratio * (0.75f + rng.nextFloat() * 0.3f))
                    bump (c, 0.6f, 10.0f + rng.nextFloat() * 12.0f);
                for (int h = 2; h <= H; ++h) a[(size_t) h - 1] *= 0.35f;
            }
            else
            {
                // one or two resonances; dark sounds keep theirs low so they stay dark but differ
                const float top = dark || soft ? 8.0f : 24.0f;
                const int n = 1 + rng.nextInt (2);
                for (int i = 0; i < n; ++i)
                    bump (2.0f + rng.nextFloat() * top, 0.8f + rng.nextFloat() * 3.0f, 2.0f + rng.nextFloat() * 8.0f);
            }
            if (harsh) for (int i = 0; i < 4; ++i) bump (8.0f + rng.nextFloat() * 70.0f, 1.0f, 3.0f + rng.nextFloat() * 4.0f);
            if (rng.nextFloat() < 0.3f)   // comb notches
            {
                const int step = 3 + rng.nextInt (5), ph = rng.nextInt (step);
                for (int h = 1; h <= H; ++h) if (h % step == ph) a[(size_t) h - 1] *= 0.1f;
            }
            a[0] = juce::jmax (a[0], 0.35f);   // keep a fundamental (bass, KICK LOCK)
            float mx = 0; for (auto x : a) mx = juce::jmax (mx, x);
            for (auto& x : a) x /= mx;
            kf.push_back (std::move (a));
        }
        TableSpec spec;
        spec.name = "GEN " + juce::String::toHexString ((int) (rng.nextInt() & 0xffff)).toUpperCase();
        for (int f = 0; f < frames; ++f)   // morph through the key frames
        {
            const float x = (float) f / (float) juce::jmax (1, frames - 1) * (float) (keys - 1);
            const int k0 = juce::jmin (keys - 2, (int) x);
            const float u = x - (float) k0;
            std::vector<float> fr ((size_t) H);
            for (int h = 0; h < H; ++h) fr[(size_t) h] = kf[(size_t) k0][(size_t) h] * (1.0f - u) + kf[(size_t) k0 + 1][(size_t) h] * u;
            spec.frames.push_back (std::move (fr));
        }
        return spec;
    }

    /** Sound families that are not built on a pitched wavetable (they keep the factory tables). */
    inline bool tonal (const juce::String& sound)
    {
        for (auto* s : { "Kick", "Snare", "Hi-hat", "Wind / Ocean", "Impact" }) if (sound == s) return false;
        return true;
    }

    //==========================================================================
    //  Settings (API key) - per user, outside the session
    //==========================================================================
    class Settings
    {
    public:
        static juce::PropertiesFile& file()
        {
            static juce::PropertiesFile f ([] {
                juce::PropertiesFile::Options o;
                o.applicationName = "WaxXpert"; o.folderName = "WaxXpert"; o.filenameSuffix = "settings";
                o.osxLibrarySubFolder = "Application Support";
                return o;
            }());
            return f;
        }
        static juce::String key()            { return file().getValue ("anthropicKey").trim(); }
        static void setKey (const juce::String& k)
        {
            if (k.trim().isEmpty()) file().removeValue ("anthropicKey"); else file().setValue ("anthropicKey", k.trim());
            file().saveIfNeeded();
        }
        enum Engine { Offline = 0, Ollama = 1, Claude = 2 };
        static int engine()                  { return juce::jlimit (0, 2, file().getIntValue ("engine", Offline)); }
        static void setEngine (int e)        { file().setValue ("engine", e); file().saveIfNeeded(); }
        static juce::String ollamaModel()    { return file().getValue ("ollamaModel", "qwen3:8b-q4_K_M").trim(); }
        static void setOllamaModel (const juce::String& m) { file().setValue ("ollamaModel", m.trim()); file().saveIfNeeded(); }
        // 127.0.0.1, not "localhost": on Windows localhost can resolve to IPv6 (::1), where Ollama doesn't listen
        static juce::String ollamaHost()     { return file().getValue ("ollamaHost", "http://127.0.0.1:11434").trim().trimCharactersAtEnd ("/"); }
        static void setOllamaHost (const juce::String& h) { file().setValue ("ollamaHost", h); file().saveIfNeeded(); }
        static juce::String masked()
        {
            const auto k = key();
            return k.isEmpty() ? juce::String() : juce::String::fromUTF8 ("\xe2\x80\xa6") + k.getLastCharacters (4);
        }
    };

    //==========================================================================
    //  Claude request / response
    //==========================================================================
    constexpr const char* model = "claude-opus-5-6";

    /** JSON schema for the design (structured outputs: every object closed, every key required). */
    inline juce::var designSchema()
    {
        auto obj = [] (std::initializer_list<std::pair<const char*, juce::var>> props)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("type", "object");
            auto* p = new juce::DynamicObject();
            juce::Array<juce::var> req;
            for (auto& [k, v] : props) { p->setProperty (k, v); req.add (juce::String (k)); }
            o->setProperty ("properties", juce::var (p));
            o->setProperty ("required", req);
            o->setProperty ("additionalProperties", false);
            return juce::var (o);
        };
        auto type = [] (const char* t) { auto* o = new juce::DynamicObject(); o->setProperty ("type", t); return juce::var (o); };
        auto array = [] (juce::var items) { auto* o = new juce::DynamicObject(); o->setProperty ("type", "array"); o->setProperty ("items", items); return juce::var (o); };
        auto nullable = [] (juce::var v)
        {
            auto* o = new juce::DynamicObject();
            juce::Array<juce::var> any { v };
            auto* n = new juce::DynamicObject(); n->setProperty ("type", "null"); any.add (juce::var (n));
            o->setProperty ("anyOf", any);
            return juce::var (o);
        };
        const auto table = obj ({ { "name", type ("string") },
                                  { "frames", array (obj ({ { "harmonics", array (type ("number")) } })) } });
        return obj ({ { "name", type ("string") },
                      { "description", type ("string") },
                      { "params", array (obj ({ { "id", type ("string") }, { "value", type ("number") } })) },
                      { "oscA_wavetable", nullable (table) },
                      { "oscB_wavetable", nullable (table) } });
    }

    inline juce::String systemPrompt (const juce::String& catalog)
    {
        return juce::String (
            "You are the sound designer inside WaxXpert, a wavetable synthesizer plugin (2 wavetable oscillators A/B with unison, warp modes and "
            "position, a sub oscillator, noise, 2 multimode filters (serial or parallel), 4 envelopes (Env 1 = amp, Env 2/3/4 free), 4 LFOs, "
            "a 16-slot modulation matrix (mN Src / Via / Dst / Amt) and an FX rack). Given a description, design a complete, playable patch.\n\n"
            "Rules:\n"
            "- Every parameter not listed in your answer is reset to its default (listed below), so list everything the sound needs, "
            "including the oscillators you use, the filter, envelopes, LFOs, matrix routes and effects.\n"
            "- Values are plain values in the parameter's own units and range. For choice parameters give the option index (0-based) "
            "from the list. Booleans are 0 or 1.\n"
            "- To create new timbres, return oscA_wavetable / oscB_wavetable: 2 to 16 frames, each a list of up to 128 harmonic "
            "amplitudes (0..1, first entry = fundamental). The table morphs across frames, so make the frames differ and move WT Pos "
            "with an envelope or LFO when the sound should evolve. Return null to keep a factory table instead. When you return a "
            "table, that oscillator plays it automatically.\n"
            "- Keep the output level sensible (master around -6 dB, no runaway feedback) and make the sound immediately playable "
            "from a MIDI keyboard.\n"
            "- name: 2 to 4 words. description: one or two sentences on what you built and how to play it.\n\n"
            "Parameters (id | name | range or options | default):\n") + catalog;
    }

    inline juce::String userPrompt (const juce::String& prompt, const juce::StringArray& previous, int seed)
    {
        juce::String s = "Design this sound: " + prompt.trim() + "\n";
        if (! previous.isEmpty())
        {
            s << "\nThis is a new variation. Earlier designs for the same description were:\n";
            for (auto& p : previous) s << "- " << p << "\n";
            s << "Make this one clearly different from all of them (another architecture, wavetable and movement) while still "
                 "matching the description.\n";
        }
        s << "\nVariation seed: " << seed << "\n";
        return s;
    }

    /** Body of POST /v1/messages. */
    inline juce::String requestBody (const juce::String& system, const juce::String& user)
    {
        auto* sys = new juce::DynamicObject();
        sys->setProperty ("type", "text");
        sys->setProperty ("text", system);
        auto* cc = new juce::DynamicObject(); cc->setProperty ("type", "ephemeral");
        sys->setProperty ("cache_control", juce::var (cc));   // the catalog is the same on every call

        auto* msg = new juce::DynamicObject();
        msg->setProperty ("role", "user");
        msg->setProperty ("content", user);

        auto* fmt = new juce::DynamicObject();
        fmt->setProperty ("type", "json_schema");
        fmt->setProperty ("schema", designSchema());
        auto* oc = new juce::DynamicObject();
        oc->setProperty ("effort", "medium");
        oc->setProperty ("format", juce::var (fmt));

        auto* body = new juce::DynamicObject();
        body->setProperty ("model", model);
        body->setProperty ("max_tokens", 16000);
        body->setProperty ("system", juce::Array<juce::var> { juce::var (sys) });
        body->setProperty ("messages", juce::Array<juce::var> { juce::var (msg) });
        body->setProperty ("output_config", juce::var (oc));
        body->setProperty ("fallbacks", "default");   // on a policy decline the API retries on a fallback model
        return juce::JSON::toString (juce::var (body), true);
    }

    /** A shorter brief for local models (smaller context, slower output). */
    inline juce::String localNotes()
    {
        return "\n\nLocal-model limits: give 3 to 8 frames per wavetable and at most 32 harmonic amplitudes per frame. "
               "Set an empty frames list to keep the factory wavetable. List only the parameters you change (about 20 to 60).";
    }

    /** Ollama has no null in its grammar for every version: tables are always objects; empty frames = none. */
    inline juce::var localSchema()
    {
        auto schema = designSchema();
        auto table = schema.getProperty ("properties", juce::var()).getProperty ("oscA_wavetable", juce::var())
                           .getProperty ("anyOf", juce::var())[0];
        if (auto* props = schema.getProperty ("properties", juce::var()).getDynamicObject())
        {
            props->setProperty ("oscA_wavetable", table);
            props->setProperty ("oscB_wavetable", table);
        }
        return schema;
    }

    /** Body of POST {host}/api/chat (Ollama, runs on the user's computer). */
    inline juce::String ollamaBody (const juce::String& modelName, const juce::String& system, const juce::String& user)
    {
        auto msg = [] (const char* role, const juce::String& text)
        {
            auto* m = new juce::DynamicObject(); m->setProperty ("role", role); m->setProperty ("content", text); return juce::var (m);
        };
        auto* opts = new juce::DynamicObject();
        opts->setProperty ("num_ctx", 10240);    // compact catalog ~4k tokens + the answer
        opts->setProperty ("num_predict", 4000);
        opts->setProperty ("temperature", 0.9);  // variety between presses
        auto* body = new juce::DynamicObject();
        body->setProperty ("model", modelName);
        body->setProperty ("messages", juce::Array<juce::var> { msg ("system", system + localNotes()), msg ("user", user) });
        body->setProperty ("format", localSchema());
        body->setProperty ("stream", true);      // pieces arrive as they are written: progress, and no timeout while it works
        body->setProperty ("think", false);
        body->setProperty ("keep_alive", "30m"); // the next press skips loading the model
        body->setProperty ("options", juce::var (opts));
        return juce::JSON::toString (juce::var (body), true);
    }

    struct Reply
    {
        bool ok = false;
        juce::String error;     // shown to the user
        juce::var design;       // parsed JSON when ok
        bool retry = false;     // schema_enforcement_failed: worth one more try
    };

    /** Reads a Messages API response (status + body). */
    inline Reply parseResponse (int status, const juce::String& body)
    {
        Reply r;
        const auto j = juce::JSON::parse (body);
        if (status != 200)
        {
            const auto msg = j.getProperty ("error", juce::var()).getProperty ("message", juce::var()).toString();
            if (status == 401) r.error = "API key rejected (401). Check the key in AI KEY.";
            else if (status == 429 || status == 529) r.error = "Claude is busy (" + juce::String (status) + "). Try again in a moment.";
            else if (status <= 0) r.error = "No connection to api.anthropic.com.";
            else r.error = "API error " + juce::String (status) + (msg.isNotEmpty() ? ": " + msg : juce::String());
            return r;
        }
        const auto stop = j.getProperty ("stop_reason", juce::var()).toString();
        if (stop == "refusal") { r.error = "Claude declined this description. Try wording it differently."; return r; }
        if (stop == "schema_enforcement_failed") { r.error = "Design came back malformed."; r.retry = true; return r; }
        if (stop == "max_tokens") { r.error = "Design was cut off (too long). Try again."; return r; }
        juce::String text;
        if (auto* content = j.getProperty ("content", juce::var()).getArray())
            for (auto& b : *content)
                if (b.getProperty ("type", juce::var()).toString() == "text") text << b.getProperty ("text", juce::var()).toString();
        r.design = juce::JSON::parse (text);
        if (! r.design.isObject()) { r.error = "Could not read the design."; r.retry = true; return r; }
        r.ok = true;
        return r;
    }

    /** A streamed answer is one JSON object per line: join the pieces of message.content. */
    inline juce::String joinOllamaStream (const juce::String& body)
    {
        juce::StringArray lines;
        lines.addLines (body.trim());
        lines.removeEmptyStrings();
        // one object per line = streamed; a single (possibly pretty-printed) object = whole answer
        if (lines.size() < 2 || ! juce::JSON::parse (lines[0]).isObject()) return body;
        juce::String content, error;
        for (auto& l : lines)
        {
            const auto j = juce::JSON::parse (l);
            if (! j.isObject()) continue;
            if (j.hasProperty ("error")) error = j["error"].toString();
            content += j.getProperty ("message", juce::var()).getProperty ("content", juce::var()).toString();
        }
        auto* m = new juce::DynamicObject(); m->setProperty ("content", content);
        auto* o = new juce::DynamicObject(); o->setProperty ("message", juce::var (m));
        if (error.isNotEmpty()) o->setProperty ("error", error);
        return juce::JSON::toString (juce::var (o), true);
    }

    inline Reply parseOllama (int status, const juce::String& rawBody, const juce::String& modelName)
    {
        Reply r;
        const auto body = joinOllamaStream (rawBody);
        const auto j = juce::JSON::parse (body);
        if (status == 200 && j.hasProperty ("error"))
        {
            const auto e = j["error"].toString();
            r.error = "Ollama error: " + e;
            return r;
        }
        if (status <= 0) { r.error = "Could not reach Ollama. Check that it is open (llama icon by the clock) and try again."; return r; }
        if (status != 200)
        {
            const auto e = j.getProperty ("error", juce::var()).toString();
            if (status == 404 || e.containsIgnoreCase ("not found"))
                r.error = "Model " + modelName + " is not installed. In a terminal run: ollama pull " + modelName;
            else
                r.error = "Ollama error " + juce::String (status) + (e.isNotEmpty() ? ": " + e : juce::String());
            return r;
        }
        auto text = j.getProperty ("message", juce::var()).getProperty ("content", juce::var()).toString().trim();
        if (text.startsWith ("```")) text = text.fromFirstOccurrenceOf ("\n", false, false).upToLastOccurrenceOf ("```", false, false);
        r.design = juce::JSON::parse (text);
        if (! r.design.isObject()) { r.error = "The local model returned something unreadable."; r.retry = true; return r; }
        r.ok = true;
        return r;
    }

    //==========================================================================
    //  Plain HTTP over a socket, for Ollama on this computer. The system web stack (WinINet on Windows)
    //  applies proxy / browser settings that can refuse or misroute even 127.0.0.1; a direct socket can't.
    //==========================================================================
    struct HttpResult { int status = 0; juce::String body; bool connected = false, timedOut = false; };

    inline bool splitHost (const juce::String& url, juce::String& hostOut, int& portOut)
    {
        auto h = url.fromFirstOccurrenceOf ("://", false, false);
        if (h.isEmpty()) h = url;
        h = h.upToFirstOccurrenceOf ("/", false, false);
        hostOut = h.upToLastOccurrenceOf (":", false, false);
        portOut = h.contains (":") ? h.fromLastOccurrenceOf (":", false, false).getIntValue() : 80;
        if (hostOut.isEmpty()) { hostOut = h; portOut = 80; }
        if (hostOut == "localhost") hostOut = "127.0.0.1";
        return hostOut.isNotEmpty() && portOut > 0;
    }

    /** idleMs: give up when nothing arrives for that long (a streamed answer can take many minutes in total).
        onBytes: called with the raw bytes as they arrive (progress). */
    inline HttpResult socketHttp (const juce::String& url, const juce::String& method, const juce::String& path, const juce::String& body,
                                  int connectMs, int idleMs, std::function<bool()> shouldStop = {},
                                  std::function<void (const char*, int)> onBytes = {})
    {
        HttpResult r;
        juce::String host; int port = 0;
        if (! splitHost (url, host, port)) return r;
        juce::StreamingSocket sock;
        if (! sock.connect (host, port, connectMs)) return r;
        r.connected = true;

        juce::MemoryOutputStream req;
        const juce::MemoryBlock payload (body.toRawUTF8(), body.getNumBytesAsUTF8());
        req << method << " " << path << " HTTP/1.1\r\nHost: " << host << ":" << port << "\r\n"
            << "Accept: application/json\r\nConnection: close\r\n";
        if (method == "POST") req << "Content-Type: application/json\r\nContent-Length: " << (int) payload.getSize() << "\r\n";
        req << "\r\n";
        req.write (payload.getData(), payload.getSize());
        const auto& out = req.getMemoryBlock();
        for (size_t sent = 0; sent < out.getSize();)
        {
            const int n = sock.write (static_cast<const char*> (out.getData()) + sent, (int) (out.getSize() - sent));
            if (n <= 0) return r;
            sent += (size_t) n;
        }

        juce::MemoryOutputStream in;
        auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) idleMs;
        char buf[16384];
        for (;;)
        {
            if (shouldStop && shouldStop()) return r;
            if (juce::Time::getMillisecondCounter() > deadline) { r.timedOut = true; return r; }
            const int ready = sock.waitUntilReady (true, 200);
            if (ready < 0) break;
            if (ready == 0) continue;
            const int n = sock.read (buf, (int) sizeof (buf), false);
            if (n <= 0) break;   // closed: the whole answer is in
            in.write (buf, (size_t) n);
            if (onBytes) onBytes (buf, n);
            deadline = juce::Time::getMillisecondCounter() + (juce::uint32) idleMs;
        }
        const auto all = in.toString();
        const auto head = all.upToFirstOccurrenceOf ("\r\n\r\n", false, false);
        auto content = all.fromFirstOccurrenceOf ("\r\n\r\n", false, false);
        r.status = head.fromFirstOccurrenceOf (" ", false, false).getIntValue();
        if (head.containsIgnoreCase ("transfer-encoding: chunked"))
        {
            juce::String joined;
            for (auto rest = content; rest.isNotEmpty();)
            {
                const auto sizeLine = rest.upToFirstOccurrenceOf ("\r\n", false, false);
                const int len = sizeLine.trim().getHexValue32();
                if (len <= 0) break;
                // sizes count bytes: cut on the UTF-8 bytes, not on characters
                const auto afterSize = rest.fromFirstOccurrenceOf ("\r\n", false, false);
                const auto bytes = juce::MemoryBlock (afterSize.toRawUTF8(), afterSize.getNumBytesAsUTF8());
                const int take = juce::jmin (len, (int) bytes.getSize());
                joined += juce::String::fromUTF8 (static_cast<const char*> (bytes.getData()), take);
                rest = juce::String::fromUTF8 (static_cast<const char*> (bytes.getData()) + take, (int) bytes.getSize() - take)
                           .fromFirstOccurrenceOf ("\r\n", false, false);
            }
            content = joined;
        }
        r.body = content;
        return r;
    }

    struct OllamaProbe { bool reachable = false; juce::String host; juce::StringArray models; };

    /** Looks for a running Ollama (configured address, then 127.0.0.1 and localhost) and lists its models.
        Blocking - call it from a background thread. */
    inline OllamaProbe probeOllama (const juce::String& configured, int timeoutMs = 6000)
    {
        OllamaProbe p;
        juce::StringArray hosts { configured, "http://127.0.0.1:11434", "http://localhost:11434" };
        hosts.removeDuplicates (true);
        for (auto& host : hosts)
        {
            juce::String text;
            auto res = socketHttp (host, "GET", "/api/tags", {}, juce::jmin (timeoutMs, 3000), timeoutMs);
            if (res.status == 200) text = res.body;
            else
            {
                int status = 0;   // fall back to the system web stack (a remote host, a proxy that is needed)
                auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                .withConnectionTimeoutMs (timeoutMs).withStatusCode (&status);
                auto stream = juce::URL (host + "/api/tags").createInputStream (opts);
                if (stream == nullptr || status != 200) continue;
                text = stream->readEntireStreamAsString();
            }
            const auto j = juce::JSON::parse (text);
            p.reachable = true;
            p.host = host;
            if (auto* models = j.getProperty ("models", juce::var()).getArray())
                for (auto& m : *models) p.models.add (m.getProperty ("name", juce::var()).toString());
            break;
        }
        return p;
    }
    inline juce::StringArray ollamaModels (const juce::String& host) { return probeOllama (host, 1500).models; }

    /** True when Ollama's model runner died (out of memory, GPU driver, 0xc0000409 on Windows...). */
    inline bool ollamaCrashed (int status, const juce::String& body)
    {
        if (status < 500 && ! body.contains ("\"error\"")) return false;   // a streamed answer reports it in a line
        const auto e = juce::JSON::parse (body).getProperty ("error", juce::var()).toString() + body;
        return e.containsIgnoreCase ("terminated") || e.containsIgnoreCase ("0xc0000") || e.containsIgnoreCase ("memory")
            || e.containsIgnoreCase ("exit status") || e.containsIgnoreCase ("unexpectedly") || e.containsIgnoreCase ("cuda")
            || e.containsIgnoreCase ("vulkan") || e.containsIgnoreCase ("llama runner");
    }

    /** Same request with lighter settings for Ollama: step 1 runs on the CPU only (a GPU driver or a small
        graphics card is the usual crash), step 2 also shrinks the context, the batch and the answer. */
    inline juce::String lighterOllamaBody (const juce::String& body, int step)
    {
        auto j = juce::JSON::parse (body);
        auto* opts = j.getProperty ("options", juce::var()).getDynamicObject();
        if (opts == nullptr) return body;
        opts->setProperty ("num_gpu", 0);
        if (step >= 2)
        {
            opts->setProperty ("num_ctx", 8192);
            opts->setProperty ("num_batch", 128);
            opts->setProperty ("num_predict", 3000);
        }
        return juce::JSON::toString (j, true);
    }

    inline Reply callOllamaOnce (const juce::String& host, const juce::String& modelName, const juce::String& body,
                                 std::function<bool()> shouldStop, int* statusOut = nullptr, juce::String* rawOut = nullptr,
                                 std::function<void (const juce::String&)> progress = {})
    {
        // loading the model and reading the prompt send nothing for a while (10 min allowed); after that
        // a piece arrives every fraction of a second, so the total time is not limited
        int pieces = 0;
        auto lastReport = juce::Time::getMillisecondCounter();
        auto onBytes = [&] (const char* data, int n)
        {
            for (int i = 0; i + 9 < n; ++i) if (std::memcmp (data + i, "\"content\"", 9) == 0) ++pieces;
            const auto now = juce::Time::getMillisecondCounter();
            if (progress && pieces > 0 && now - lastReport > 500) { lastReport = now; progress ("Writing the patch... " + juce::String (pieces) + " tokens"); }
        };
        auto res = socketHttp (host, "POST", "/api/chat", body, 5000, 600000, shouldStop, onBytes);
        if (res.timedOut)
        {
            if (statusOut != nullptr) *statusOut = 0;
            Reply r;
            r.error = "Ollama took the request but sent nothing for 10 minutes: this PC is too slow or short on memory for " + modelName
                    + ". Use a smaller model: in cmd run  ollama pull qwen3:4b  (or qwen3:1.7b on 8 GB of RAM), then pick it in MODEL.";
            return r;
        }
        if (res.status == 0 && ! res.connected && ! shouldStop())   // the socket could not connect: try the system web stack
        {
            int status = 0;
            auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                            .withExtraHeaders ("Content-Type: application/json")
                            .withConnectionTimeoutMs (900000)
                            .withStatusCode (&status)
                            .withHttpRequestCmd ("POST")
                            .withProgressCallback ([shouldStop] (int, int) { return ! shouldStop(); });
            if (auto stream = juce::URL (host + "/api/chat").withPOSTData (body).createInputStream (opts))
                res.body = stream->readEntireStreamAsString();
            res.status = status;
        }
        if (statusOut != nullptr) *statusOut = res.status;
        if (rawOut != nullptr) *rawOut = res.body;
        return parseOllama (res.status, res.body, modelName);
    }

    inline Reply callOllama (const juce::String& host, const juce::String& modelName, const juce::String& body, std::function<bool()> shouldStop,
                             std::function<void (const juce::String&)> onRetry = {})
    {
        int status = 0; juce::String raw;
        {
            // load the model first (empty prompt): it tells "can't load it" apart from "slow to answer"
            if (onRetry) onRetry ("Loading " + modelName + " into memory...");
            const auto t0 = juce::Time::getMillisecondCounter();
            auto* o = new juce::DynamicObject();
            o->setProperty ("model", modelName); o->setProperty ("prompt", ""); o->setProperty ("keep_alive", "30m"); o->setProperty ("stream", false);
            const auto load = socketHttp (host, "POST", "/api/generate", juce::JSON::toString (juce::var (o), true), 5000, 300000, shouldStop);
            if (shouldStop()) return {};
            if (load.timedOut)
            {
                Reply r;
                r.error = "Ollama could not load " + modelName + " in 5 minutes: this PC probably does not have enough free memory for it. "
                          "Close other programs, or use a smaller model: in cmd run  ollama pull qwen3:4b  (or qwen3:1.7b on 8 GB of RAM), then pick it in MODEL.";
                return r;
            }
            if (load.status == 404) return parseOllama (404, load.body, modelName);
            if (onRetry) onRetry ("Model loaded in " + juce::String ((juce::Time::getMillisecondCounter() - t0) / 1000) + " s - reading the request...");
        }
        auto r = callOllamaOnce (host, modelName, body, shouldStop, &status, &raw, onRetry);
        for (int step = 1; step <= 2 && ! r.ok && ! shouldStop() && ollamaCrashed (status, raw); ++step)
        {
            if (onRetry) onRetry (step == 1 ? "Ollama crashed - retrying on the CPU only..." : "Retrying with lighter settings...");
            juce::Thread::sleep (1500);   // let Ollama restart its runner
            r = callOllamaOnce (host, modelName, lighterOllamaBody (body, step), shouldStop, &status, &raw, onRetry);
        }
        if (! r.ok && ollamaCrashed (status, raw))
        {
            r.retry = false;
            const auto code = raw.fromFirstOccurrenceOf ("0x", true, true).initialSectionContainingOnly ("0123456789abcdefABCDEFx");
            r.error = "Ollama crashed while running " + modelName + (code.length() > 3 ? " (error " + code + ")" : juce::String())
                    + ". This happens inside Ollama, usually from memory or the graphics driver. Fixes: update Ollama (ollama.com), "
                      "update the graphics driver, close other heavy programs, or use a smaller model: in cmd run  ollama pull qwen3:4b  "
                      "then pick it in ENGINE > OLLAMA.";
        }
        return r;
    }

    /** One blocking HTTPS call (run it on a background thread). shouldStop cancels it. */
    inline Reply call (const juce::String& key, const juce::String& body, std::function<bool()> shouldStop)
    {
        int status = 0;
        juce::StringPairArray respHeaders;
        const juce::String headers = "Content-Type: application/json\r\n"
                                     "x-api-key: " + key + "\r\n"
                                     "anthropic-version: 2026-10-21\r\n"
                                     "anthropic-beta: server-side-fallback-2026-07-01";   // no trailing CRLF: JUCE adds it
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                        .withExtraHeaders (headers)
                        .withConnectionTimeoutMs (180000)
                        .withStatusCode (&status)
                        .withResponseHeaders (&respHeaders)
                        .withHttpRequestCmd ("POST")
                        .withProgressCallback ([shouldStop] (int, int) { return ! shouldStop(); });
        auto stream = juce::URL ("https://api.anthropic.com/v1/messages").withPOSTData (body).createInputStream (opts);
        if (stream == nullptr) return parseResponse (status, {});
        const auto text = stream->readEntireStreamAsString();
        return parseResponse (status, text);
    }
}
