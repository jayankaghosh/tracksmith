#include "Lyrics.h"

namespace ts
{
std::vector<LyricLine> parseLrc (const juce::String& text)
{
    std::vector<LyricLine> lines;
    double offset = 0.0;

    for (auto raw : juce::StringArray::fromLines (text))
    {
        auto line = raw.trim();

        if (line.startsWithIgnoreCase ("[offset:"))
        {
            // A positive offset means the lyrics come earlier.
            offset = line.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf ("]", false, false).trim().getDoubleValue() / 1000.0;
            continue;
        }

        std::vector<double> times;

        while (line.startsWithChar ('['))
        {
            auto tag = line.substring (1).upToFirstOccurrenceOf ("]", false, false);
            auto minutes = tag.upToFirstOccurrenceOf (":", false, false);

            if (! tag.containsChar (':') || ! minutes.containsOnly ("0123456789"))
                break;

            times.push_back (minutes.getIntValue() * 60.0 + tag.fromFirstOccurrenceOf (":", false, false).getDoubleValue());
            line = line.fromFirstOccurrenceOf ("]", false, false).trimStart();
        }

        for (auto t : times)
            lines.push_back ({ t, line.trim() });
    }

    for (auto& l : lines)
        l.time -= offset;

    std::stable_sort (lines.begin(), lines.end(), [] (auto& a, auto& b) { return a.time < b.time; });
    return lines;
}

juce::String toLrc (const std::vector<LyricLine>& lines)
{
    juce::String out;

    for (auto& l : lines)
    {
        auto t = juce::jmax (0.0, l.time);
        auto minutes = (int) (t / 60.0);
        out << "[" << juce::String (minutes).paddedLeft ('0', 2) << ":"
            << juce::String (t - minutes * 60.0, 2).paddedLeft ('0', 5) << "]" << l.text << "\n";
    }

    return out;
}

int lineAt (const std::vector<LyricLine>& lines, double seconds)
{
    int found = -1;

    for (int i = 0; i < (int) lines.size() && lines[(size_t) i].time <= seconds; ++i)
        found = i;

    return found;
}

float progressThrough (const std::vector<LyricLine>& lines, int line, double seconds)
{
    if (! juce::isPositiveAndBelow (line, (int) lines.size()))
        return 0.0f;

    auto start = lines[(size_t) line].time;
    auto end = line + 1 < (int) lines.size() ? lines[(size_t) line + 1].time : start + 4.0;
    return (float) juce::jlimit (0.0, 1.0, (seconds - start) / juce::jmax (0.1, end - start));
}

juce::String searchTextFor (const juce::String& fileName)
{
    auto s = fileName;

    // Bracketed extras: (Official Music Video), [Lyrical Video], (Audio)...
    for (;;)
    {
        auto open = s.indexOfAnyOf ("([");
        if (open < 0) break;
        auto close = s.indexOfChar (open, s[open] == '(' ? ')' : ']');
        if (close < 0) break;
        s = s.substring (0, open) + " " + s.substring (close + 1);
    }

    for (auto junk : { "SnapYT.App", "SnapYT", "y2mate.com", "y2mate", "ytmp3", "320kbps", "128kbps", "Official Video", "Lyric Video", "Lyrics" })
        s = s.replace (junk, " ", true);

    s = s.replace ("_", " ").replace (" - ", " ");

    // Hyphens join words in downloaded names ("Dont-Cry"); a leading track number and "HD" add nothing.
    s = s.replace ("-", " ");
    auto words = juce::StringArray::fromTokens (s, " ", "");
    words.removeEmptyStrings();

    if (! words.isEmpty() && words[0].containsOnly ("0123456789"))
        words.remove (0);

    while (! words.isEmpty() && (words[words.size() - 1].equalsIgnoreCase ("HD") || words[words.size() - 1].equalsIgnoreCase ("App")
                                 || words[words.size() - 1] == "."))
        words.remove (words.size() - 1);

    return words.joinIntoString (" ").trim();
}

std::vector<LyricsResult> parseSearchResults (const juce::String& json)
{
    std::vector<LyricsResult> out;
    auto parsed = juce::JSON::parse (json);

    if (auto* list = parsed.getArray())
        for (auto& item : *list)
        {
            LyricsResult r;
            r.title = item["trackName"].toString();
            r.artist = item["artistName"].toString();
            r.duration = (double) item["duration"];
            r.synced = item["syncedLyrics"].isString() ? item["syncedLyrics"].toString() : juce::String();
            r.plain = item["plainLyrics"].isString() ? item["plainLyrics"].toString() : juce::String();

            if (r.synced.isNotEmpty() || r.plain.isNotEmpty())
                out.push_back (r);
        }

    return out;
}

const LyricsResult* bestMatch (const std::vector<LyricsResult>& results, double songSeconds)
{
    const LyricsResult* best = nullptr;
    double bestScore = 1.0e9;

    for (auto& r : results)
    {
        auto gap = std::abs (r.duration - songSeconds);

        // Downloads differ from the release by an intro or outro, but not by much more than 10 s.
        if (gap > 10.0)
            continue;

        auto score = gap + (r.synced.isEmpty() ? 30.0 : 0.0);

        if (score < bestScore)
        {
            bestScore = score;
            best = &r;
        }
    }

    return best;
}

std::vector<LyricsResult> searchLyricsOnline (const juce::String& query)
{
    auto url = juce::URL ("https://lrclib.net/api/search").withParameter ("q", query);
    auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                       .withExtraHeaders ("User-Agent: Tracksmith")
                       .withConnectionTimeoutMs (10000);

    if (auto stream = url.createInputStream (options))
        return parseSearchResults (stream->readEntireStreamAsString());

    return {};
}

namespace
{
    /** When singing starts after a pause: the start of each phrase in the separated vocal. */
    std::vector<double> phraseStarts (const juce::AudioBuffer<float>& vocal, double rate)
    {
        auto frame = juce::jmax (1, (int) (rate * 0.02));
        std::vector<float> db;

        for (int s = 0; s + frame <= vocal.getNumSamples(); s += frame)
            db.push_back (juce::Decibels::gainToDecibels (vocal.getRMSLevel (0, s, frame), -120.0f));

        std::vector<double> starts;

        if (db.empty())
            return starts;

        auto top = *std::max_element (db.begin(), db.end());
        int quietFrames = 1000;

        for (size_t i = 0; i < db.size(); ++i)
        {
            if (db[i] > top - 25.0f)
            {
                if (quietFrames >= 15)   // at least 300 ms of rest before it
                    starts.push_back ((double) i * frame / rate);

                quietFrames = 0;
            }
            else
            {
                ++quietFrames;
            }
        }

        return starts;
    }
}

namespace
{
/** The best shift and how well it fits (0..1, the average closeness of each line to a phrase start). */
std::pair<double, float> lineUp (const std::vector<LyricLine>& lines, const std::vector<double>& starts)
{
    if (lines.empty() || starts.empty())
        return { 0.0, 0.0f };

    // Every line should begin near a phrase start: try shifts within 40 s and keep the best fit.
    auto fit = [&] (double shift)
    {
        double score = 0.0;

        for (auto& l : lines)
        {
            auto t = l.time + shift;
            auto it = std::lower_bound (starts.begin(), starts.end(), t);
            auto d = 1.0e9;
            if (it != starts.end())   d = std::min (d, *it - t);
            if (it != starts.begin()) d = std::min (d, t - *std::prev (it));
            score += std::exp (-(d * d) / (2.0 * 0.25 * 0.25));
        }

        return score;
    };

    double best = 0.0, bestScore = -1.0;

    for (double shift = -40.0; shift <= 40.0; shift += 0.05)
        if (auto s = fit (shift); s > bestScore + 1.0e-9)
        {
            bestScore = s;
            best = shift;
        }

    // Refine to 10 ms around the best coarse shift.
    for (double shift = best - 0.05; shift <= best + 0.05; shift += 0.01)
        if (auto s = fit (shift); s > bestScore + 1.0e-9)
        {
            bestScore = s;
            best = shift;
        }

    return { best, (float) (bestScore / (double) lines.size()) };
}
}

double lineUpWithSinging (const std::vector<LyricLine>& lines, const juce::AudioBuffer<float>& vocal, double rate)
{
    return lineUp (lines, phraseStarts (vocal, rate)).first;
}

std::optional<ChosenLyrics> chooseLyrics (const std::vector<LyricsResult>& results, double songSeconds,
                                          const juce::AudioBuffer<float>& vocal, double rate)
{
    auto starts = phraseStarts (vocal, rate);
    std::optional<ChosenLyrics> best;

    for (auto& r : results)
    {
        if (std::abs (r.duration - songSeconds) > 15.0)
            continue;

        ChosenLyrics c { r.title, r.artist, {}, 0.0f, r.synced.isEmpty() };

        if (r.synced.isNotEmpty())
        {
            c.lines = parseLrc (r.synced);
            auto [shift, fit] = lineUp (c.lines, starts);
            for (auto& l : c.lines) l.time += shift;
            c.fit = fit;
            refineToSinging (c.lines, vocal, rate);
        }
        else
        {
            c.lines = timeToPhrases (juce::StringArray::fromLines (r.plain), vocal, rate);
        }

        // Synced lyrics that land on the singing beat anything else; plain ones are a last resort.
        auto better = ! best.has_value() || (best->timedToPhrases && ! c.timedToPhrases) || (c.timedToPhrases == best->timedToPhrases && c.fit > best->fit);

        if (! c.lines.empty() && better)
            best = std::move (c);
    }

    return best;
}

void snapToSinging (std::vector<LyricLine>& lines, const juce::AudioBuffer<float>& vocal, double rate, double within)
{
    auto frame = juce::jmax (1, (int) (rate * 0.02));
    std::vector<float> db;

    for (int s = 0; s + frame <= vocal.getNumSamples(); s += frame)
        db.push_back (juce::Decibels::gainToDecibels (vocal.getRMSLevel (0, s, frame), -120.0f));

    if (db.empty())
        return;

    auto top = *std::max_element (db.begin(), db.end());

    for (size_t i = 0; i < lines.size(); ++i)
    {
        // Never past the next line's own start.
        auto limit = juce::jmin (lines[i].time + within, i + 1 < lines.size() ? lines[i + 1].time : 1.0e9);

        for (auto f = (size_t) juce::jmax (0.0, lines[i].time * rate / frame); f < db.size() && f * frame / rate < limit; ++f)
            if (db[f] > top - 25.0f)
            {
                lines[i].time = (double) f * frame / rate;
                break;
            }
    }
}

void refineToSinging (std::vector<LyricLine>& lines, const juce::AudioBuffer<float>& vocal, double rate, double window)
{
    auto starts = phraseStarts (vocal, rate);
    double previous = -1.0e9;

    for (auto& l : lines)
    {
        auto best = l.time;
        auto bestGap = window;

        for (auto s : starts)
            if (std::abs (s - l.time) < bestGap && s > previous + 0.2)
            {
                bestGap = std::abs (s - l.time);
                best = s;
            }

        l.time = best;
        previous = l.time;
    }
}

std::vector<LyricLine> keepSungLines (const std::vector<LyricLine>& lines, const juce::AudioBuffer<float>& vocal, double rate)
{
    auto frame = juce::jmax (1, (int) (rate * 0.02));
    std::vector<float> db;

    for (int s = 0; s + frame <= vocal.getNumSamples(); s += frame)
        db.push_back (juce::Decibels::gainToDecibels (vocal.getRMSLevel (0, s, frame), -120.0f));

    auto top = db.empty() ? -120.0f : *std::max_element (db.begin(), db.end());
    auto sungNear = [&] (double t)
    {
        for (auto f = (size_t) juce::jmax (0.0, t * rate / frame); f < db.size() && f * frame / rate < t + 3.0; ++f)
            if (db[f] > top - 25.0f)
                return true;

        return false;
    };

    // What Whisper writes over music or silence, learned from subtitles.
    static const juce::StringArray invented { "thank you", "thanks for watching", "thank you for watching", "please subscribe",
                                              "subscribe", "you", "bye", "thank you very much", "subtitles by the amara.org community" };
    std::vector<LyricLine> kept;
    int run = 0;

    for (auto& l : lines)
    {
        auto plain = l.text.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz .").trim().trimCharactersAtEnd (".").trim();

        if (invented.contains (plain) || ! sungNear (l.time))
            continue;

        run = (! kept.empty() && kept.back().text.equalsIgnoreCase (l.text)) ? run + 1 : 1;

        if (run <= 2)
            kept.push_back (l);
    }

    return kept;
}

std::vector<LyricLine> timeToPhrases (const juce::StringArray& texts, const juce::AudioBuffer<float>& vocal, double rate)
{
    auto starts = phraseStarts (vocal, rate);
    std::vector<LyricLine> lines;

    for (int i = 0; i < texts.size(); ++i)
    {
        auto t = i < (int) starts.size() ? starts[(size_t) i]
                                          : (lines.empty() ? 0.0 : lines.back().time) + 3.0;
        lines.push_back ({ t, texts[i].trim() });
    }

    return lines;
}
}
