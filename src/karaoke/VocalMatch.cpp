#include "VocalMatch.h"
#include "effects/Registry.h"

namespace ts
{
namespace
{
    int frameLength (double rate) { return juce::jmax (1, (int) std::lround (rate * 0.02)); }

    std::vector<float> frameDb (const juce::AudioBuffer<float>& b, double rate)
    {
        auto frame = frameLength (rate);
        std::vector<float> out;

        for (int s = 0; s + frame <= b.getNumSamples(); s += frame)
            out.push_back (juce::Decibels::gainToDecibels (b.getRMSLevel (0, s, frame), -120.0f));

        return out;
    }

    double power (float db) { return std::pow (10.0, db / 10.0); }

    /** Runs one built-in effect over a mono buffer, keeping it in time (its delay is taken back out). */
    juce::AudioBuffer<float> runEffect (const juce::String& id, const std::vector<std::pair<juce::String, float>>& values,
                                        const juce::AudioBuffer<float>& in, double rate)
    {
        auto* info = effects::find (id);

        if (info == nullptr)
            return in;

        auto processor = info->create();
        constexpr int block = 512;
        processor->prepare (rate, block, 2);

        std::vector<float> params;
        for (auto& p : info->params) params.push_back (p.def);
        for (auto& [key, value] : values)
            if (auto i = info->indexOf (key); i >= 0)
                params[(size_t) i] = value;

        auto latency = (int) std::lround (processor->latencySeconds() * rate);
        auto n = in.getNumSamples();
        juce::AudioBuffer<float> stereo (2, n + latency);
        stereo.clear();

        for (int ch = 0; ch < 2; ++ch)
            stereo.copyFrom (ch, 0, in, 0, 0, n);

        for (int start = 0; start < stereo.getNumSamples(); start += block)
            processor->process (stereo, start, juce::jmin (block, stereo.getNumSamples() - start), params.data(), { rate, 120.0 });

        juce::AudioBuffer<float> out (1, n);
        out.copyFrom (0, 0, stereo, 0, latency, n);
        out.addFrom (0, 0, stereo, 1, latency, n);
        out.applyGain (0.5f);
        return out;
    }

    juce::AudioBuffer<float> crop (const juce::AudioBuffer<float>& b, int start, int length)
    {
        juce::AudioBuffer<float> out (1, length);
        out.clear();
        out.copyFrom (0, 0, b, 0, start, juce::jmin (length, b.getNumSamples() - start));
        return out;
    }
}

std::vector<bool> singingFrames (const juce::AudioBuffer<float>& voice, double rate)
{
    auto db = frameDb (voice, rate);
    auto top = db.empty() ? -120.0f : *std::max_element (db.begin(), db.end());
    std::vector<bool> singing;

    for (auto x : db)
        singing.push_back (top > -70.0f && x > top - 30.0f);

    return singing;
}

VoiceProfile measureVoice (const juce::AudioBuffer<float>& voice, const juce::AudioBuffer<float>& music,
                           const std::vector<bool>& singing, double rate)
{
    VoiceProfile p;
    auto frame = frameLength (rate);
    auto v = frameDb (voice, rate), m = frameDb (music, rate);
    auto n = std::min ({ v.size(), m.size(), singing.size() });
    double ve = 0.0, me = 0.0;
    std::vector<float> levels;

    for (size_t i = 0; i < n; ++i)
        if (singing[i])
        {
            ve += power (v[i]);
            me += power (m[i]);
            levels.push_back (v[i]);
        }

    if (levels.empty())
        return p;

    p.levelVsMusic = (float) (10.0 * std::log10 (juce::jmax (1.0e-12, ve) / juce::jmax (1.0e-12, me)));

    // Range: how much louder the loud passages are than the soft ones, which is what a compressor
    // evens out. Loudness is taken over 400 ms windows where the singer is singing, weighted by
    // energy, so room noise, breaths and reverb tails between notes barely count.
    auto ownTop = *std::max_element (v.begin(), v.begin() + (long) n);
    std::vector<float> windows;

    for (size_t w = 0; w + 20 <= n; w += 20)
    {
        int sung = 0;
        double e = 0.0;

        for (auto k = w; k < w + 20; ++k)
        {
            sung += singing[k] ? 1 : 0;
            e += power (v[k]);
        }

        if (sung >= 12)
            windows.push_back ((float) (10.0 * std::log10 (juce::jmax (1.0e-15, e / 20.0))));
    }

    std::sort (windows.begin(), windows.end());
    p.range = windows.size() < 3 ? 0.0f : windows[(size_t) ((windows.size() - 1) * 0.9)] - windows[(size_t) ((windows.size() - 1) * 0.1)];

    // Ring-out: where the voice suddenly falls away at the end of a phrase, what is left 100-400 ms
    // later against its last 300 ms. Dry, it drops to nothing; with reverb or echo a tail carries on.
    std::vector<float> tails;
    auto mean = [&] (size_t from, size_t to) { double e = 0.0; for (auto k = from; k < to; ++k) e += power (v[k]); return e / (double) (to - from); };

    for (size_t i = 15; i + 21 < n; ++i)
    {
        auto before = mean (i - 15, i);
        auto beforeDb = 10.0 * std::log10 (juce::jmax (1.0e-15, before));
        auto ending = beforeDb > ownTop - 15.0 && v[i + 2] < beforeDb - 8.0 && v[i - 1] > beforeDb - 6.0;

        if (! ending)
            continue;

        // No new phrase starting within the window.
        bool quiet = true;
        for (auto k = i + 5; k < i + 21 && quiet; ++k)
            quiet = v[k] < beforeDb - 6.0;

        if (quiet)
        {
            tails.push_back ((float) juce::jmax (-60.0, 10.0 * std::log10 (juce::jmax (1.0e-15, mean (i + 5, i + 20) / before))));
            i += 20;
        }
    }

    std::sort (tails.begin(), tails.end());
    p.ringOut = tails.empty() ? -60.0f : tails[tails.size() / 2];

    // Tone: the average spectrum of the singing, in eight bands.
    constexpr int order = 12, size = 1 << order;
    static const double edges[] = { 0, 120, 250, 500, 1000, 2500, 5000, 10000, 1.0e9 };
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> window (size, juce::dsp::WindowingFunction<float>::hann);
    std::vector<float> buf (2 * size);
    std::array<double, 8> energy {};

    for (size_t i = 0; i < n; i += 5)
    {
        auto start = (int) i * frame;

        if (! singing[i] || start + size > voice.getNumSamples())
            continue;

        std::fill (buf.begin(), buf.end(), 0.0f);
        std::copy_n (voice.getReadPointer (0, start), size, buf.begin());
        window.multiplyWithWindowingTable (buf.data(), size);
        fft.performFrequencyOnlyForwardTransform (buf.data());

        for (int bin = 1; bin < size / 2; ++bin)
        {
            auto hz = bin * rate / size;
            for (size_t band = 0; band < 8; ++band)
                if (hz >= edges[band] && hz < edges[band + 1])
                    energy[band] += (double) buf[(size_t) bin] * buf[(size_t) bin];
        }
    }

    double total = 0.0;
    for (auto e : energy) total += e;

    for (size_t band = 0; band < 8; ++band)
        p.tone[band] = (float) (10.0 * std::log10 (juce::jmax (1.0e-20, energy[band]) / juce::jmax (1.0e-20, total)));

    return p;
}

juce::String describe (const VoiceProfile& p)
{
    juce::String s;
    s << "level " << juce::String (p.levelVsMusic, 1) << " dB, range " << juce::String (p.range, 1)
      << " dB, ring-out " << juce::String (p.ringOut, 1) << " dB, tone";

    for (auto t : p.tone)
        s << " " << juce::String (t, 1);

    return s;
}

juce::AudioBuffer<float> processWith (const VocalSettings& settings, const juce::AudioBuffer<float>& take, double rate)
{
    auto out = take;

    for (auto& [id, values] : settings.effects)
        out = runEffect (id, values, out, rate);

    out.applyGain (juce::Decibels::decibelsToGain (settings.volumeDb));
    return out;
}

std::optional<VocalSettings> matchVocal (const juce::AudioBuffer<float>& takeIn, const juce::AudioBuffer<float>& referenceIn,
                                         const juce::AudioBuffer<float>& musicIn, double rate,
                                         const std::function<bool (float)>& progress)
{
    // Up to a minute and a half of the song, from just before the singing starts, is plenty to judge by.
    auto singingAll = singingFrames (referenceIn, rate);
    auto first = std::find (singingAll.begin(), singingAll.end(), true);

    if (first == singingAll.end())
        return {};

    auto frame = frameLength (rate);
    auto start = juce::jmax (0, (int) (first - singingAll.begin()) * frame - (int) (rate * 0.5));
    auto length = juce::jmin ((int) (rate * 90.0), referenceIn.getNumSamples() - start);
    auto take = crop (takeIn, start, length), reference = crop (referenceIn, start, length), music = crop (musicIn, start, length);
    auto singing = singingFrames (reference, rate);

    auto target = measureVoice (reference, music, singing, rate);
    auto dryTake = measureVoice (take, music, singing, rate);

    if (dryTake.levelVsMusic < -60.0f)   // nothing sung in the take
        return {};

    int step = 0;
    constexpr int steps = 2 + 6 * 4 + 1 + 21 + 3;
    auto next = [&] { return progress ((float) ++step / steps); };

    // 1. EQ in four wide bands, nudged towards the record's tone (worked out first: cutting boom or
    //    hiss changes how even the voice is, which the compressor is then chosen for).
    struct Band { const char* freq; const char* gain; const char* q; float hz; size_t from, to; };
    static const Band bands[] = { { "b1freq", "b1gain", "b1q", 150.0f, 0, 1 }, { "b2freq", "b2gain", "b2q", 500.0f, 2, 3 },
                                  { "b3freq", "b3gain", "b3q", 2500.0f, 4, 5 }, { "b4freq", "b4gain", "b4q", 8000.0f, 6, 7 } };
    std::array<float, 4> gains {};
    float highCut = 20000.0f;
    auto eqValues = [&]
    {
        std::vector<std::pair<juce::String, float>> v { { "highcut", highCut } };
        for (size_t b = 0; b < 4; ++b)
        {
            v.push_back ({ bands[b].freq, bands[b].hz });
            v.push_back ({ bands[b].gain, gains[b] });
            v.push_back ({ bands[b].q, 0.7f });
        }
        return v;
    };
    auto nudgeEq = [&] (const juce::AudioBuffer<float>& source)
    {
        auto now = measureVoice (runEffect ("eq", eqValues(), source, rate), music, singing, rate);

        for (size_t b = 0; b < 4; ++b)
        {
            auto want = 0.5f * (target.tone[bands[b].from] + target.tone[bands[b].to]);
            auto have = 0.5f * (now.tone[bands[b].from] + now.tone[bands[b].to]);
            gains[b] = juce::jlimit (-12.0f, 12.0f, gains[b] + 0.8f * (want - have));
        }
    };

    for (int pass = 0; pass < 2; ++pass)
    {
        nudgeEq (take);
        if (! next()) return {};
    }

    // 2. Compression, for the record's dynamic range, judged through that EQ.
    std::vector<float> loud;
    auto takeLevels = frameDb (take, rate);
    for (size_t i = 0; i < juce::jmin (takeLevels.size(), singing.size()); ++i)
        if (singing[i]) loud.push_back (takeLevels[i]);
    std::sort (loud.begin(), loud.end());
    auto p90 = loud.empty() ? -20.0f : loud[(size_t) (loud.size() * 0.9)];

    std::vector<std::pair<juce::String, float>> bestComp;
    juce::AudioBuffer<float> compressed = take;
    float bestError = std::abs (measureVoice (runEffect ("eq", eqValues(), take, rate), music, singing, rate).range - target.range);

    for (float ratio : { 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f })
        for (float below : { 4.0f, 10.0f, 16.0f, 22.0f })
        {
            std::vector<std::pair<juce::String, float>> comp { { "threshold", p90 - below }, { "ratio", ratio }, { "attack", 5.0f },
                                                               { "release", 120.0f }, { "knee", 6.0f }, { "makeup", 0.0f } };
            auto out = runEffect ("compressor", comp, take, rate);
            auto error = std::abs (measureVoice (runEffect ("eq", eqValues(), out, rate), music, singing, rate).range - target.range) + ratio * 0.02f;

            if (error < bestError)
            {
                bestError = error;
                bestComp = comp;
                compressed = out;
            }

            if (! next()) return {};
        }

    // 3. One more EQ nudge, now that the compressor is in; and if the top band can't take off
    //    enough hiss and air (a bright mic against an old, dark record), the high cut does the rest.
    nudgeEq (compressed);
    auto equalised = runEffect ("eq", eqValues(), compressed, rate);

    for (float cut : { 12000.0f, 9000.0f, 7000.0f })
    {
        if (measureVoice (equalised, music, singing, rate).tone[7] - target.tone[7] < 6.0f)
            break;

        highCut = cut;
        equalised = runEffect ("eq", eqValues(), compressed, rate);
    }

    if (! next()) return {};

    // 4. Reverb (and echo if reverb alone can't ring out as long), for the record's space.
    std::vector<std::pair<juce::String, float>> bestReverb;
    juce::AudioBuffer<float> spaced = equalised;
    auto ringNow = measureVoice (equalised, music, singing, rate).ringOut;
    bestError = std::abs (ringNow - target.ringOut);

    for (float decay : { 0.8f, 1.6f, 3.0f })
        for (float mix : { 5.0f, 10.0f, 15.0f, 22.0f, 30.0f, 40.0f, 50.0f })
        {
            std::vector<std::pair<juce::String, float>> reverb { { "size", 50.0f }, { "decay", decay }, { "damping", 50.0f },
                                                                 { "predelay", 20.0f }, { "lowcut", 200.0f }, { "mix", mix } };
            auto out = runEffect ("reverb", reverb, equalised, rate);
            auto ring = measureVoice (out, music, singing, rate).ringOut;
            // A little preference for less reverb, so a near tie stays clean.
            auto error = std::abs (ring - target.ringOut) + mix * 0.01f;

            if (error < bestError)
            {
                bestError = error;
                bestReverb = reverb;
                ringNow = ring;
                spaced = out;
            }

            if (! next()) return {};
        }

    std::vector<std::pair<juce::String, float>> bestDelay;

    if (bestError > 2.5f && ringNow < target.ringOut)
    {
        auto withReverb = spaced;

        for (float mix : { 10.0f, 18.0f, 26.0f })
        {
            std::vector<std::pair<juce::String, float>> delay { { "sync", 0.0f }, { "time", 320.0f }, { "feedback", 30.0f },
                                                                { "highcut", 6000.0f }, { "mix", mix } };
            auto out = runEffect ("delay", delay, withReverb, rate);
            auto error = std::abs (measureVoice (out, music, singing, rate).ringOut - target.ringOut);

            if (error < bestError)
            {
                bestError = error;
                bestDelay = delay;
                spaced = out;
            }

            if (! next()) return {};
        }
    }

    // 5. Volume last, so the voice sits in the music as the record's does.
    VocalSettings settings;
    if (! bestComp.empty())   settings.effects.push_back ({ "compressor", bestComp });
    settings.effects.push_back ({ "eq", eqValues() });
    if (! bestReverb.empty()) settings.effects.push_back ({ "reverb", bestReverb });
    if (! bestDelay.empty())  settings.effects.push_back ({ "delay", bestDelay });

    settings.volumeDb = juce::jlimit (-24.0f, 24.0f, target.levelVsMusic - measureVoice (spaced, music, singing, rate).levelVsMusic);
    return settings;
}
juce::var toVar (const VocalSettings& v)
{
    auto* root = new juce::DynamicObject();
    juce::Array<juce::var> effects;

    for (auto& [type, params] : v.effects)
    {
        auto* e = new juce::DynamicObject();
        e->setProperty ("type", type);
        juce::Array<juce::var> list;

        for (auto& [id, value] : params)
        {
            auto* p = new juce::DynamicObject();
            p->setProperty ("id", id);
            p->setProperty ("value", value);
            list.add (juce::var (p));
        }

        e->setProperty ("params", list);
        effects.add (juce::var (e));
    }

    root->setProperty ("effects", effects);
    root->setProperty ("volumeDb", v.volumeDb);
    return juce::var (root);
}

std::optional<VocalSettings> vocalSettingsFrom (const juce::var& data)
{
    auto* effects = data["effects"].getArray();

    if (effects == nullptr || ! data.hasProperty ("volumeDb"))
        return {};

    VocalSettings v;
    v.volumeDb = (float) data["volumeDb"];

    for (auto& e : *effects)
    {
        auto type = e["type"].toString();

        if (type.isEmpty())
            return {};

        std::vector<std::pair<juce::String, float>> params;

        if (auto* list = e["params"].getArray())
            for (auto& p : *list)
                params.emplace_back (p["id"].toString(), (float) p["value"]);

        v.effects.emplace_back (type, params);
    }

    return v;
}
}
