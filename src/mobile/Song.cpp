#include "Song.h"
#include "effects/Registry.h"
#include "core/WavRepair.h"

namespace ts::mobile
{
ChainStep makeStep (const juce::String& effectId, const juce::String& presetName)
{
    ChainStep step;
    auto* info = effects::find (effectId);

    if (info == nullptr)
        return step;

    step.effectId = effectId;

    for (auto& p : info->params)
        step.values.push_back (p.def);

    for (auto& preset : info->presets)
    {
        if (preset.name != presetName)
            continue;

        step.presetName = presetName;

        for (auto& [id, value] : preset.values)
            if (auto i = info->indexOf (id); i >= 0)
                step.values[(size_t) i] = value;
    }

    return step;
}

Chain makeChain (const juce::String& chainName)
{
    Chain chain;

    for (auto& c : effects::chains())
        if (c.name == chainName)
            for (auto& [id, preset] : c.steps)
                if (auto step = makeStep (id, preset); step.effectId.isNotEmpty())
                    chain.push_back (step);

    return chain;
}

bool effectsOn (const Chain& chain)
{
    return chain.empty() || std::any_of (chain.begin(), chain.end(), [] (const ChainStep& s) { return ! s.bypassed; });
}

void setEffectsOn (Chain& chain, bool on)
{
    for (auto& step : chain)
        step.bypassed = ! on;
}

VocalSettings toSettings (const Chain& chain, float volumeDb)
{
    VocalSettings s;
    s.volumeDb = volumeDb;

    for (auto& step : chain)
    {
        auto* info = effects::find (step.effectId);

        if (info == nullptr || step.bypassed)
            continue;

        std::vector<std::pair<juce::String, float>> values;

        for (size_t i = 0; i < info->params.size() && i < step.values.size(); ++i)
            values.emplace_back (info->params[i].id, step.values[i]);

        s.effects.emplace_back (step.effectId, std::move (values));
    }

    return s;
}

Chain fromSettings (const VocalSettings& s)
{
    Chain chain;

    for (auto& [id, values] : s.effects)
    {
        auto step = makeStep (id);

        if (step.effectId.isEmpty())
            continue;

        auto* info = effects::find (id);

        for (auto& [paramId, value] : values)
            if (auto i = info->indexOf (paramId); i >= 0)
                step.values[(size_t) i] = value;

        chain.push_back (step);
    }

    return chain;
}

//==============================================================================
namespace
{
    juce::ValueTree chainToTree (const Chain& chain)
    {
        juce::ValueTree t ("Chain");

        for (auto& step : chain)
        {
            juce::ValueTree e ("Effect");
            e.setProperty ("id", step.effectId, nullptr);
            e.setProperty ("preset", step.presetName, nullptr);
            e.setProperty ("bypassed", step.bypassed, nullptr);
            juce::StringArray values;

            for (auto v : step.values)
                values.add (juce::String (v, 6));

            e.setProperty ("values", values.joinIntoString (" "), nullptr);
            t.appendChild (e, nullptr);
        }

        return t;
    }

    Chain chainFromTree (const juce::ValueTree& t)
    {
        Chain chain;

        for (auto e : t)
        {
            auto step = makeStep (e["id"].toString());

            if (step.effectId.isEmpty())
                continue;   // an effect this version doesn't have

            step.presetName = e["preset"].toString();
            step.bypassed = e["bypassed"];
            auto values = juce::StringArray::fromTokens (e["values"].toString(), " ", {});

            for (int i = 0; i < values.size() && i < (int) step.values.size(); ++i)
                step.values[(size_t) i] = values[i].getFloatValue();

            chain.push_back (step);
        }

        return chain;
    }
}

bool Song::save() const
{
    juce::ValueTree t ("TracksmithMobileSong");
    t.setProperty ("name", name, nullptr);
    t.setProperty ("kind", kind == Kind::karaoke ? "karaoke" : "studio", nullptr);
    t.setProperty ("sampleRate", sampleRate, nullptr);
    t.setProperty ("length", lengthSeconds, nullptr);
    t.setProperty ("musicDb", musicDb, nullptr);
    t.setProperty ("originalDb", originalDb, nullptr);
    t.setProperty ("voiceDb", voiceDb, nullptr);
    t.setProperty ("bpm", bpm, nullptr);
    t.setProperty ("click", click, nullptr);
    t.setProperty ("lyricsTitle", lyricsTitle, nullptr);
    t.setProperty ("lyricsArtist", lyricsArtist, nullptr);
    t.setProperty ("englishLetters", englishLetters, nullptr);

    juce::ValueTree lyricsTree ("Lyrics");
    lyricsTree.setProperty ("lrc", toLrc (lyrics), nullptr);
    t.appendChild (lyricsTree, nullptr);

    auto voice = chainToTree (voiceChain);
    voice.setProperty ("role", "voice", nullptr);
    t.appendChild (voice, nullptr);

    for (auto& tr : tracks)
    {
        juce::ValueTree e ("Track");
        e.setProperty ("file", tr.file, nullptr);
        e.setProperty ("name", tr.name, nullptr);
        e.setProperty ("start", tr.start, nullptr);
        e.setProperty ("volumeDb", tr.volumeDb, nullptr);
        e.setProperty ("on", tr.on, nullptr);
        e.appendChild (chainToTree (tr.chain), nullptr);
        t.appendChild (e, nullptr);
    }

    auto xml = t.createXml();
    return xml != nullptr && xml->writeTo (folder.getChildFile ("song.xml"));   // writeTo goes through a temporary file
}

std::optional<Song> Song::load (const juce::File& dir)
{
    auto xml = juce::parseXML (dir.getChildFile ("song.xml"));

    if (xml == nullptr)
        return {};

    auto t = juce::ValueTree::fromXml (*xml);

    if (! t.hasType ("TracksmithMobileSong"))
        return {};

    Song s;
    s.folder = dir;
    s.name = t["name"].toString();
    s.kind = t["kind"].toString() == "studio" ? Kind::studio : Kind::karaoke;
    s.sampleRate = t.getProperty ("sampleRate", 48000.0);
    s.lengthSeconds = t["length"];
    s.musicDb = t.getProperty ("musicDb", 0.0f);
    s.originalDb = t.getProperty ("originalDb", -60.0f);
    s.voiceDb = t.getProperty ("voiceDb", 0.0f);
    s.bpm = t.getProperty ("bpm", 100.0);
    s.click = t["click"];
    s.lyricsTitle = t["lyricsTitle"].toString();
    s.lyricsArtist = t["lyricsArtist"].toString();
    s.englishLetters = t.getProperty ("englishLetters", true);
    s.lyrics = parseLrc (t.getChildWithName ("Lyrics")["lrc"].toString());

    for (auto c : t)
    {
        if (c.hasType ("Chain") && c["role"].toString() == "voice")
            s.voiceChain = chainFromTree (c);

        if (! c.hasType ("Track"))
            continue;

        Track tr;
        tr.file = c["file"].toString();
        tr.name = c["name"].toString();
        tr.start = c["start"];
        tr.volumeDb = c["volumeDb"];
        tr.on = c.getProperty ("on", true);
        tr.chain = chainFromTree (c.getChildWithName ("Chain"));
        s.tracks.push_back (tr);
    }

    // Songs made before karaoke used Studio's chain: an untouched live voice gets Studio's now.
    if (s.kind == Kind::karaoke)
    {
        auto same = [] (const Chain& a, const Chain& b)
        {
            return a.size() == b.size() && std::equal (a.begin(), a.end(), b.begin(), [] (const ChainStep& x, const ChainStep& y)
                       { return x.effectId == y.effectId && x.presetName == y.presetName && x.values == y.values && x.bypassed == y.bypassed; });
        };

        if (same (s.voiceChain, makeChain ("Karaoke Voice")))
        {
            s.voiceChain = makeChain ("Vocal");
            s.voiceDb = 0.0f;
        }
    }

    // Never lose a take: a take the app was killed in the middle of is repaired and listed.
    for (auto& f : s.takesFolder().findChildFiles (juce::File::findFiles, false, "*.wav"))
    {
        repairWavHeader (f);

        auto listed = std::any_of (s.tracks.begin(), s.tracks.end(), [&] (const Track& tr) { return tr.file == f.getFileName(); });

        if (! listed && audioFileSeconds (f) > 0.0)
        {
            Track tr;
            tr.file = f.getFileName();
            tr.name = f.getFileNameWithoutExtension() + " (recovered)";
            tr.chain = s.voiceChain;
            s.tracks.push_back (tr);
            s.save();
        }
    }

    return s;
}

juce::String Song::newTakeFileName() const
{
    for (int i = 1;; ++i)
        if (auto name = "Take " + juce::String (i) + ".wav"; ! takesFolder().getChildFile (name).exists())
            return name;
}

double Song::duration() const
{
    auto d = lengthSeconds;

    for (auto& tr : tracks)
        d = juce::jmax (d, tr.start + audioFileSeconds (fileOf (tr)));

    return d;
}

//==============================================================================
juce::File songsFolder()
{
    auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Songs");
    f.createDirectory();
    return f;
}

std::vector<Song> allSongs()
{
    std::vector<std::pair<juce::Time, Song>> found;

    for (auto& dir : songsFolder().findChildFiles (juce::File::findDirectories, false))
        if (auto s = Song::load (dir))
            found.emplace_back (dir.getChildFile ("song.xml").getLastModificationTime(), std::move (*s));

    std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.first > b.first; });

    std::vector<Song> songs;

    for (auto& [time, s] : found)
        songs.push_back (std::move (s));

    return songs;
}

void removeUnfinishedSongs()
{
    // A song the app was killed while preparing (out of memory, say) has no song.xml and is never listed.
    for (auto& dir : songsFolder().findChildFiles (juce::File::findDirectories, false))
        if (! dir.getChildFile ("song.xml").existsAsFile())
            dir.deleteRecursively();
}

juce::File newSongFolder (const juce::String& name)
{
    auto clean = juce::File::createLegalFileName (name.trim()).substring (0, 60).trim();

    if (clean.isEmpty())
        clean = "Song";

    auto dir = songsFolder().getNonexistentChildFile (clean, {}, true);
    dir.createDirectory();
    dir.getChildFile ("Takes").createDirectory();
    return dir;
}

double audioFileSeconds (const juce::File& f)
{
    juce::WavAudioFormat wav;

    if (auto stream = f.createInputStream())
        if (std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (stream.release(), true)); r != nullptr && r->sampleRate > 0)
            return (double) r->lengthInSamples / r->sampleRate;

    return 0.0;
}
}
