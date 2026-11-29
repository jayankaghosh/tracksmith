#include "SongDownload.h"

namespace ts
{
namespace
{
    juce::String withScheme (const juce::String& link)
    {
        auto s = link.trim();
        return s.startsWithIgnoreCase ("http://") || s.startsWithIgnoreCase ("https://") ? s : "https://" + s;
    }
}

namespace
{
    bool isYouTubeId (const juce::String& id)
    {
        return id.length() == 11 && id.containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") && ! id.startsWith ("-");
    }

    // youtu.be/<id>, youtube.com/watch?v=<id>, /shorts/<id>, /embed/<id>, /live/<id>, on any of YouTube's hosts.
    juce::String youTubeSong (const juce::URL& url)
    {
        auto host = url.getDomain().toLowerCase();
        auto path = url.getSubPath();   // without the query
        juce::String id;

        if (host == "youtu.be")
        {
            id = path.upToFirstOccurrenceOf ("/", false, false);
        }
        else if (host == "youtube.com" || host == "www.youtube.com" || host == "m.youtube.com" || host == "music.youtube.com")
        {
            if (path == "watch")
                id = url.getParameterValues()[url.getParameterNames().indexOf ("v")];
            else
                for (auto kind : { "shorts/", "embed/", "live/", "v/" })
                    if (path.startsWith (kind))
                        id = path.fromFirstOccurrenceOf (kind, false, false).upToFirstOccurrenceOf ("/", false, false);
        }

        return isYouTubeId (id) ? "https://www.youtube.com/watch?v=" + id : juce::String();
    }

    // Where songs can come from by link. Each turns a pasted link into one clean link, or nothing.
    struct LinkSource
    {
        const char* name;
        juce::String (*song) (const juce::URL&);
    };

    const LinkSource linkSources[] { { "YouTube", youTubeSong } };
}

std::optional<SongLink> recogniseLink (const juce::String& pasted)
{
    auto link = withScheme (pasted);

    if (link.containsAnyOf (" \t\n") || ! (link.startsWithIgnoreCase ("https://") || link.startsWithIgnoreCase ("http://")))
        return {};

    juce::URL url (link);

    for (auto& source : linkSources)
        if (auto clean = source.song (url); clean.isNotEmpty())
            return SongLink { source.name, clean };

    return {};
}

bool isVideoLink (const juce::String& raw)
{
    return recogniseLink (raw).has_value();
}

juce::StringArray downloadArguments (const juce::String& link, const juce::File& folder)
{
   #if JUCE_LINUX
    // Linux has no system AAC decoder, so yt-dlp has ffmpeg turn the audio into FLAC, which JUCE reads.
    return { "-f", "bestaudio",
             "-x", "--audio-format", "flac",
             "--no-playlist",
             "--newline", "--progress",
             "-o", folder.getFullPathName() + "/%(title)s.%(ext)s",
             "--print", "after_move:TRACKSMITH_FILE:%(filepath)s",
             "--",
             withScheme (link) };
   #else
    return { "-f", "bestaudio[ext=m4a]/bestaudio[ext=mp4]/bestaudio",
             "--no-playlist",
             "--newline", "--progress",
             "-o", folder.getFullPathName() + "/%(title)s.%(ext)s",
             "--print", "after_move:TRACKSMITH_FILE:%(filepath)s",
             "--",
             withScheme (link) };
   #endif
}

std::optional<float> downloadProgress (const juce::String& line)
{
    auto s = line.trim();

    if (! s.startsWith ("[download]") || ! s.containsChar ('%'))
        return std::nullopt;

    auto number = s.fromFirstOccurrenceOf ("[download]", false, false).upToFirstOccurrenceOf ("%", false, false).trim();

    if (number.isEmpty() || ! number.containsOnly ("0123456789."))
        return std::nullopt;

    return juce::jlimit (0.0f, 1.0f, number.getFloatValue() / 100.0f);
}

juce::String downloadedFile (const juce::String& line)
{
    auto s = line.trim();
    return s.startsWith ("TRACKSMITH_FILE:") ? s.fromFirstOccurrenceOf ("TRACKSMITH_FILE:", false, false) : juce::String();
}

juce::Array<juce::File> recentSongs (const juce::File& folder, juce::Time now, juce::RelativeTime maxAge)
{
    juce::Array<juce::File> songs;

    for (auto& f : folder.findChildFiles (juce::File::findFiles, false))
        if (! f.getFileName().startsWithChar ('.') && f.hasFileExtension ("mp3;m4a;aac;wav;aif;aiff;flac;caf;ogg")
             && now - f.getLastModificationTime() <= maxAge)
            songs.add (f);

    std::sort (songs.begin(), songs.end(), [] (auto& a, auto& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
    return songs;
}

juce::File toolsDir()
{
   #if JUCE_WINDOWS
    // Local, not roaming: the models are gigabytes and belong to this PC.
    return juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Tracksmith").getChildFile ("Tools");
   #elif JUCE_LINUX
    auto data = juce::SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
    auto base = juce::File::isAbsolutePath (data) ? juce::File (data)
                                                  : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".local/share");
    return base.getChildFile ("Tracksmith").getChildFile ("Tools");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Application Support").getChildFile ("Tracksmith").getChildFile ("Tools");
   #endif
}

juce::File installedDownloader()
{
   #if JUCE_WINDOWS
    return toolsDir().getChildFile ("yt-dlp.exe");
   #else
    return toolsDir().getChildFile ("yt-dlp");
   #endif
}

juce::Array<juce::File> downloaderPlaces()
{
   #if JUCE_WINDOWS
    auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    return { juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Microsoft/WinGet/Links/yt-dlp.exe"),
             home.getChildFile ("scoop/shims/yt-dlp.exe"), installedDownloader() };
   #elif JUCE_LINUX
    // Tracksmith's own copy first: distribution packages of yt-dlp are often too old for YouTube.
    return { installedDownloader(), juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".local/bin/yt-dlp"),
             juce::File ("/usr/local/bin/yt-dlp"), juce::File ("/usr/bin/yt-dlp") };
   #else
    return { juce::File ("/opt/homebrew/bin/yt-dlp"), juce::File ("/usr/local/bin/yt-dlp"), installedDownloader() };
   #endif
}

std::optional<juce::File> findDownloader()
{
    for (auto& f : downloaderPlaces())
        if (f.existsAsFile() && f.hasReadAccess())
            return f;

    return std::nullopt;
}

DownloadResult downloadSong (const juce::String& link, const juce::File& folder, const std::function<bool (float)>& progress)
{
    auto tool = findDownloader();

    if (! tool)
        return { {}, "yt-dlp isn't installed. Open Tracksmith > Setup to install it." };

    // Only the clean link reaches yt-dlp, never what was pasted.
    auto song = recogniseLink (link);

    if (! song)
        return { {}, "That isn't a link Tracksmith can get a song from." };

    folder.createDirectory();
    juce::StringArray command { tool->getFullPathName() };
    command.addArray (downloadArguments (song->url, folder));

    juce::ChildProcess process;

    if (! process.start (command, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        return { {}, "yt-dlp couldn't be started." };

    juce::String pending, file, lastLines;
    char buffer[1024];

    // Read what it prints as it goes: progress lines, and at the end the file it wrote.
    while (process.isRunning() || pending.isNotEmpty())
    {
        auto n = process.readProcessOutput (buffer, sizeof (buffer));

        if (n > 0)
            pending += juce::String::fromUTF8 (buffer, n);
        else if (! process.isRunning())
            pending += "\n";

        while (pending.containsChar ('\n'))
        {
            auto line = pending.upToFirstOccurrenceOf ("\n", false, false);
            pending = pending.fromFirstOccurrenceOf ("\n", false, false);

            if (auto p = downloadProgress (line))
            {
                if (! progress (*p))
                {
                    process.kill();
                    return { {}, "Stopped." };
                }
            }
            else if (auto f = downloadedFile (line); f.isNotEmpty())
            {
                file = f;
            }
            else if (line.trim().isNotEmpty())
            {
                lastLines = line.trim();
            }
        }

        if (n <= 0 && ! process.isRunning())
            break;
    }

    if (file.isEmpty() || ! juce::File (file).existsAsFile())
        return { {}, lastLines.startsWith ("ERROR:") ? lastLines.fromFirstOccurrenceOf ("ERROR:", false, false).trim()
                                                      : juce::String ("The download didn't finish.") };

    return { juce::File (file), {} };
}

#if JUCE_LINUX
std::optional<juce::File> findFfmpeg()
{
    for (auto* place : { "/usr/bin/ffmpeg", "/usr/local/bin/ffmpeg" })
        if (juce::File f (place); f.existsAsFile())
            return f;

    return std::nullopt;
}
#endif
}
