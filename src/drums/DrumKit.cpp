#include "DrumKit.h"

namespace ts
{
namespace
{
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    /** Repeatable white noise in -1..1. */
    struct Noise
    {
        explicit Noise (juce::uint32 seed) : state (seed) {}
        float next() { state = state * 1664525u + 1013904223u; return (float) ((state >> 8) * (1.0 / 8388608.0)) - 1.0f; }
        juce::uint32 state;
    };

    /** A plain biquad (RBJ cookbook), enough for shaping synthesised drums. */
    struct Filter
    {
        enum class Type { lowPass, highPass, bandPass };

        Filter (Type type, double rate, double hz, double q = 0.707)
        {
            auto w = twoPi * juce::jlimit (10.0, rate * 0.45, hz) / rate, cw = std::cos (w), alpha = std::sin (w) / (2.0 * q);
            double b0, b1, b2, a0 = 1.0 + alpha;

            switch (type)
            {
                case Type::lowPass:  b0 = (1.0 - cw) / 2.0; b1 = 1.0 - cw;    b2 = b0; break;
                case Type::highPass: b0 = (1.0 + cw) / 2.0; b1 = -(1.0 + cw); b2 = b0; break;
                case Type::bandPass: default: b0 = alpha;   b1 = 0.0;         b2 = -alpha; break;
            }

            c = { (float) (b0 / a0), (float) (b1 / a0), (float) (b2 / a0), (float) (-2.0 * cw / a0), (float) ((1.0 - alpha) / a0) };
        }

        float run (float x)
        {
            auto y = c[0] * x + z1;
            z1 = c[1] * x - c[3] * y + z2;
            z2 = c[2] * x - c[4] * y;
            return y;
        }

        std::array<float, 5> c {};
        float z1 = 0.0f, z2 = 0.0f;
    };

    using Gen = std::function<float (double t)>;

    /** Renders `seconds` of a generator, normalised to `peak`, with a short fade at the end. */
    juce::AudioBuffer<float> render (double rate, double seconds, float peak, const std::function<float (double, int)>& gen)
    {
        auto n = juce::jmax (16, (int) std::lround (seconds * rate));
        juce::AudioBuffer<float> b (1, n);

        for (int i = 0; i < n; ++i)
            b.setSample (0, i, gen (i / rate, i));

        if (auto m = b.getMagnitude (0, n); m > 0.0f)
            b.applyGain (peak / m);

        auto fade = juce::jmin (n / 4, (int) (0.004 * rate));
        b.applyGainRamp (n - fade, fade, 1.0f, 0.0f);
        return b;
    }

    // ---- Voices -------------------------------------------------------------

    struct KickShape { double startHz, endHz, sweep, decay, click, drive; };

    juce::AudioBuffer<float> kick (double rate, KickShape k)
    {
        double phase = 0.0;
        Noise noise (11);
        Filter clickFilter (Filter::Type::bandPass, rate, 3500.0, 0.8);

        return render (rate, k.decay * 7.0, 0.95f, [&] (double t, int)
        {
            auto hz = k.endHz + (k.startHz - k.endHz) * std::exp (-t / k.sweep);
            phase += twoPi * hz / rate;
            auto body = std::sin (phase) * std::exp (-t / k.decay);
            auto click = k.click * clickFilter.run (noise.next()) * std::exp (-t / 0.0015);
            auto x = body + click;
            return (float) (k.drive > 1.0 ? std::tanh (x * k.drive) / std::tanh (k.drive) : x);
        });
    }

    struct SnareShape { double toneHz, toneDecay, noiseDecay, noiseHz, noiseMix; };

    juce::AudioBuffer<float> snare (double rate, SnareShape s)
    {
        Noise noise (23);
        Filter hp (Filter::Type::highPass, rate, s.noiseHz), lp (Filter::Type::lowPass, rate, 11000.0);

        return render (rate, juce::jmax (s.toneDecay, s.noiseDecay) * 7.0, 0.85f, [&] (double t, int)
        {
            auto tone = (std::sin (twoPi * s.toneHz * t) + 0.5 * std::sin (twoPi * s.toneHz * 1.72 * t)) * std::exp (-t / s.toneDecay);
            auto rattle = lp.run (hp.run (noise.next())) * std::exp (-t / s.noiseDecay);
            return (float) ((1.0 - s.noiseMix) * tone + s.noiseMix * rattle * 1.6);
        });
    }

    juce::AudioBuffer<float> rim (double rate, double pitch)
    {
        Noise noise (31);
        Filter bp (Filter::Type::bandPass, rate, 2500.0 * pitch, 2.0);

        return render (rate, 0.12, 0.7f, [&] (double t, int)
        {
            auto tone = std::sin (twoPi * 1700.0 * pitch * t) * std::exp (-t / 0.007) + 0.6 * std::sin (twoPi * 470.0 * pitch * t) * std::exp (-t / 0.012);
            return (float) (tone + 0.5 * bp.run (noise.next()) * std::exp (-t / 0.01));
        });
    }

    juce::AudioBuffer<float> clap (double rate, double tail)
    {
        Noise noise (41);
        Filter bp (Filter::Type::bandPass, rate, 1150.0, 1.4), hp (Filter::Type::highPass, rate, 600.0);

        return render (rate, 0.03 + tail * 7.0, 0.8f, [&] (double t, int)
        {
            // Three quick slaps, then the room.
            double env = 0.0;
            for (int k = 0; k < 3; ++k)
                if (t >= k * 0.011) env = juce::jmax (env, std::exp (-(t - k * 0.011) / 0.004));
            if (t >= 0.03) env = juce::jmax (env, 0.8 * std::exp (-(t - 0.03) / tail));
            return (float) (hp.run (bp.run (noise.next())) * env * 3.0);
        });
    }

    /** The classic drum-machine cymbal: six detuned square waves, filtered to a shimmer. */
    struct MetalShape { double decay, hpHz, noiseMix, pitch, peak, attackDecay = 0.0; };

    juce::AudioBuffer<float> metal (double rate, MetalShape m, juce::uint32 seed)
    {
        static const double freqs[] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
        std::array<double, 6> phase {};
        Noise noise (seed);
        Filter hp1 (Filter::Type::highPass, rate, m.hpHz), hp2 (Filter::Type::highPass, rate, m.hpHz), bp (Filter::Type::bandPass, rate, m.hpHz * 1.4, 0.6);

        return render (rate, m.decay * 7.0, m.peak, [&] (double t, int)
        {
            double sq = 0.0;
            for (size_t k = 0; k < 6; ++k)
            {
                phase[k] = std::fmod (phase[k] + freqs[k] * m.pitch / rate, 1.0);
                sq += phase[k] < 0.5 ? 1.0 : -1.0;
            }

            auto x = (1.0 - m.noiseMix) * sq / 6.0 + m.noiseMix * noise.next();
            auto env = std::exp (-t / m.decay);
            if (m.attackDecay > 0.0) env = 0.6 * env + 0.4 * std::exp (-t / m.attackDecay);
            return (float) (hp2.run (hp1.run (bp.run ((float) x))) * env);
        });
    }

    juce::AudioBuffer<float> tom (double rate, double hz, double decay, double noiseMix)
    {
        double phase = 0.0;
        Noise noise (53 + (juce::uint32) hz);
        Filter lp (Filter::Type::lowPass, rate, hz * 6.0);

        return render (rate, decay * 7.0, 0.85f, [&] (double t, int)
        {
            auto f = hz * (1.0 + 0.5 * std::exp (-t / 0.04));
            phase += twoPi * f / rate;
            auto body = std::sin (phase) * std::exp (-t / decay);
            return (float) (body + noiseMix * lp.run (noise.next()) * std::exp (-t / 0.03));
        });
    }

    juce::AudioBuffer<float> ride (double rate, double decay, double pitch)
    {
        auto wash = metal (rate, { decay, 5000.0, 0.35, pitch * 1.6, 1.0f }, 67);
        auto n = wash.getNumSamples();
        juce::AudioBuffer<float> b (1, n);

        for (int i = 0; i < n; ++i)
        {
            auto t = i / rate;
            auto bell = 0.5 * (std::sin (twoPi * 3200.0 * pitch * t) + 0.6 * std::sin (twoPi * 4870.0 * pitch * t)) * std::exp (-t / (decay * 0.5));
            b.setSample (0, i, 0.45f * wash.getSample (0, i) + (float) bell * 0.3f);
        }

        b.applyGain (0.5f / juce::jmax (1.0e-6f, b.getMagnitude (0, n)));
        auto fade = (int) (0.004 * rate);
        b.applyGainRamp (n - fade, fade, 1.0f, 0.0f);
        return b;
    }

    void setPans (KitSamples& k)
    {
        // Audience view: hats and high tom to the right, floor tom to the left.
        k.pan = { 0.0f, 0.0f, 0.05f, 0.0f, 0.3f, 0.3f, -0.35f, -0.05f, 0.25f, 0.4f, -0.35f };
    }

    std::shared_ptr<KitSamples> synthKit (const juce::String& id, double rate)
    {
        auto k = std::make_shared<KitSamples>();
        k->kitId = id;
        k->sampleRate = rate;
        setPans (*k);
        auto& s = k->sounds;
        using V = DrumVoice;
        auto at = [&] (V v) -> juce::AudioBuffer<float>& { return s[(size_t) v]; };

        if (id == "electronic")
        {
            at (V::kick)      = kick (rate, { 220.0, 52.0, 0.025, 0.22, 0.5, 2.2 });
            at (V::snare)     = snare (rate, { 210.0, 0.05, 0.11, 2500.0, 0.7 });
            at (V::rim)       = rim (rate, 1.15);
            at (V::clap)      = clap (rate, 0.09);
            at (V::closedHat) = metal (rate, { 0.03, 8000.0, 0.7, 1.2, 0.55f }, 71);
            at (V::openHat)   = metal (rate, { 0.18, 7500.0, 0.7, 1.2, 0.5f }, 73);
            at (V::lowTom)    = tom (rate, 80.0, 0.22, 0.1);
            at (V::midTom)    = tom (rate, 120.0, 0.2, 0.1);
            at (V::highTom)   = tom (rate, 170.0, 0.18, 0.1);
            at (V::crash)     = metal (rate, { 0.9, 4500.0, 0.6, 1.1, 0.45f, 0.08 }, 79);
            at (V::ride)      = ride (rate, 0.8, 1.1);
        }
        else if (id == "studio")
        {
            at (V::kick)      = kick (rate, { 110.0, 55.0, 0.03, 0.18, 0.9, 1.4 });
            at (V::snare)     = snare (rate, { 190.0, 0.07, 0.17, 1800.0, 0.62 });
            at (V::rim)       = rim (rate, 0.9);
            at (V::clap)      = clap (rate, 0.14);
            at (V::closedHat) = metal (rate, { 0.04, 6500.0, 0.85, 1.0, 0.5f }, 83);
            at (V::openHat)   = metal (rate, { 0.32, 6000.0, 0.85, 1.0, 0.45f }, 89);
            at (V::lowTom)    = tom (rate, 85.0, 0.3, 0.25);
            at (V::midTom)    = tom (rate, 125.0, 0.26, 0.25);
            at (V::highTom)   = tom (rate, 175.0, 0.22, 0.25);
            at (V::crash)     = metal (rate, { 1.4, 3800.0, 0.8, 0.95, 0.45f, 0.1 }, 97);
            at (V::ride)      = ride (rate, 1.3, 0.95);
        }
        else
        {
            k->kitId = "classic";
            at (V::kick)      = kick (rate, { 160.0, 48.0, 0.04, 0.42, 0.25, 1.0 });
            at (V::snare)     = snare (rate, { 185.0, 0.06, 0.15, 1500.0, 0.55 });
            at (V::rim)       = rim (rate, 1.0);
            at (V::clap)      = clap (rate, 0.12);
            at (V::closedHat) = metal (rate, { 0.045, 7000.0, 0.15, 1.0, 0.5f }, 101);
            at (V::openHat)   = metal (rate, { 0.3, 7000.0, 0.15, 1.0, 0.45f }, 103);
            at (V::lowTom)    = tom (rate, 90.0, 0.3, 0.05);
            at (V::midTom)    = tom (rate, 130.0, 0.27, 0.05);
            at (V::highTom)   = tom (rate, 180.0, 0.24, 0.05);
            at (V::crash)     = metal (rate, { 1.2, 4500.0, 0.4, 1.0, 0.45f, 0.06 }, 107);
            at (V::ride)      = ride (rate, 1.2, 1.0);
        }

        return k;
    }

    // ---- Folder kits --------------------------------------------------------

    std::optional<DrumVoice> voiceForFileName (const juce::String& fileName)
    {
        auto name = fileName.toLowerCase();
        auto tokens = juce::StringArray::fromTokens (name.retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789 _-."), " _-.", {});
        auto has = [&] (const char* s) { return name.contains (s); };
        auto token = [&] (const char* s) { return tokens.contains (s); };
        using V = DrumVoice;

        if ((has ("hat") || token ("hh")) && has ("open")) return V::openHat;
        if (token ("ohh") || token ("oh"))                  return V::openHat;
        if (has ("hat") || token ("hh") || token ("chh"))  return V::closedHat;
        if (has ("kick") || token ("bd"))                  return V::kick;
        if (has ("rim") || has ("stick"))                  return V::rim;
        if (has ("snare") || token ("sd"))                 return V::snare;
        if (has ("clap"))                                  return V::clap;
        if (has ("ride"))                                  return V::ride;
        if (has ("crash") || has ("cymbal"))               return V::crash;

        if (has ("tom"))
        {
            if (has ("floor") || has ("low") || token ("lo")) return V::lowTom;
            if (has ("high") || token ("hi") || has ("rack")) return V::highTom;
            return V::midTom;
        }

        return std::nullopt;
    }

    juce::AudioBuffer<float> loadSound (juce::AudioFormatManager& formats, const juce::File& file, double rate)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
            return {};

        auto length = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 8.0));
        juce::AudioBuffer<float> raw ((int) juce::jmax (1u, reader->numChannels), length);
        reader->read (&raw, 0, length, 0, true, raw.getNumChannels() > 1);

        juce::AudioBuffer<float> mono (1, length);
        mono.clear();

        for (int ch = 0; ch < raw.getNumChannels(); ++ch)
            mono.addFrom (0, 0, raw, ch, 0, length, 1.0f / (float) raw.getNumChannels());

        if (std::abs (reader->sampleRate - rate) < 0.5)
            return mono;

        auto ratio = reader->sampleRate / rate;
        auto outLength = (int) std::lround (length / ratio);
        juce::AudioBuffer<float> out (1, outLength);
        juce::LagrangeInterpolator interpolator;
        interpolator.process (ratio, mono.getReadPointer (0), out.getWritePointer (0), outLength, length, 0);
        return out;
    }
}

std::vector<std::pair<juce::String, juce::String>> builtInKits()
{
    return { { "classic", "Classic machine" }, { "electronic", "Electronic" }, { "studio", "Studio" } };
}

juce::String kitDisplayName (const juce::String& kitId)
{
    if (kitId.startsWith ("folder:"))
        return juce::File (kitId.fromFirstOccurrenceOf ("folder:", false, false)).getFileName();

    for (auto& [id, name] : builtInKits())
        if (id == kitId)
            return name;

    return builtInKits().front().second;
}

std::shared_ptr<const KitSamples> buildKit (const juce::String& kitId, double rate)
{
    if (! kitId.startsWith ("folder:"))
        return synthKit (kitId, rate);

    auto kit = synthKit ("classic", rate);
    kit->kitId = kitId;
    juce::File folder (kitId.fromFirstOccurrenceOf ("folder:", false, false));

    if (! folder.isDirectory())
        return kit;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto files = folder.findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac");
    files.sort();
    std::array<bool, numDrumVoices> taken {};

    for (auto& f : files)
        if (auto v = voiceForFileName (f.getFileNameWithoutExtension()); v.has_value() && ! taken[(size_t) *v])
            if (auto sound = loadSound (formats, f, rate); sound.getNumSamples() > 0)
            {
                kit->sounds[(size_t) *v] = std::move (sound);
                taken[(size_t) *v] = true;
            }

    return kit;
}
}
