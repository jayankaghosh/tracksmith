#include "Ffmpeg.h"
#include "karaoke/SongDownload.h"
#include <atomic>
#include <chrono>
#include <thread>

namespace ts
{
namespace
{
std::optional<juce::File> findTool (const juce::String& name)
{
    juce::Array<juce::File> places;
   #if JUCE_WINDOWS
    auto exe = name + ".exe";
    auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    places = { toolsDir().getChildFile (exe), juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Microsoft/WinGet/Links/" + exe),
               home.getChildFile ("scoop/shims/" + exe),
               juce::File (juce::SystemStats::getEnvironmentVariable ("ProgramFiles", "C:\\Program Files")).getChildFile ("WinGet/Links/" + exe) };

    for (auto& entry : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("PATH", {}), ";", "\""))
        if (auto dir = entry.trim().unquoted(); juce::File::isAbsolutePath (dir))
            places.add (juce::File (dir).getChildFile (exe));
   #else
    places = { juce::File ("/opt/homebrew/bin/" + name), juce::File ("/usr/local/bin/" + name), toolsDir().getChildFile (name) };
    #if JUCE_LINUX
    places.add (juce::File ("/usr/bin/" + name));
    #endif
   #endif

    for (auto& f : places)
        if (f.existsAsFile() && f.hasReadAccess())
            return f;

    return std::nullopt;
}

double ratio (const juce::var& v)
{
    auto text = v.toString();
    auto num = text.upToFirstOccurrenceOf ("/", false, false).getDoubleValue();
    auto den = text.contains ("/") ? text.fromFirstOccurrenceOf ("/", false, false).getDoubleValue() : 1.0;
    return den > 0.0 ? num / den : 0.0;
}
}

std::optional<juce::File> findFfmpeg()  { return findTool ("ffmpeg"); }
std::optional<juce::File> findFfprobe() { return findTool ("ffprobe"); }

VideoInfo parseProbe (const juce::var& json)
{
    VideoInfo info;
    juce::var video;

    if (auto* streams = json["streams"].getArray())
        for (auto& s : *streams)
        {
            auto type = s["codec_type"].toString();

            if (type == "video" && video.isVoid() && s["disposition"]["attached_pic"] != juce::var (1))
                video = s;
            else if (type == "audio")
                info.hasAudio = true;
        }

    if (video.isVoid())
        return info;

    info.width = (int) video["width"];
    info.height = (int) video["height"];
    info.transfer = video["color_transfer"].toString();
    info.fps = ratio (video["avg_frame_rate"]);

    if (info.fps <= 0.0)
        info.fps = ratio (video["r_frame_rate"]);

    info.duration = video["duration"].toString().getDoubleValue();

    if (info.duration <= 0.0)
        info.duration = json["format"]["duration"].toString().getDoubleValue();

    // Phones store the picture sideways and add a rotation: either as display-matrix side data or an old "rotate" tag.
    double rotation = video["tags"]["rotate"].toString().getDoubleValue();

    if (auto* side = video["side_data_list"].getArray())
        for (auto& d : *side)
            if (d.hasProperty ("rotation"))
                rotation = (double) d["rotation"];

    if (((int) std::abs (std::round (rotation)) % 180) == 90)
        std::swap (info.width, info.height);

    return info;
}

std::optional<VideoInfo> probeVideo (const juce::File& file, juce::String& error)
{
    auto tool = findFfprobe();

    if (! tool)
    {
        error = "Video tools aren't installed. Open Tracksmith > Setup to install them.";
        return std::nullopt;
    }

    juce::ChildProcess process;

    if (! process.start (juce::StringArray { tool->getFullPathName(), "-v", "error", "-print_format", "json", "-show_streams", "-show_format",
                                             file.getFullPathName() }, juce::ChildProcess::wantStdOut))
    {
        error = "Tracksmith couldn't start the video tools.";
        return std::nullopt;
    }

    // A stuck ffprobe (say, a network drive that went away) is killed after 30 s instead of hanging the caller.
    std::atomic<bool> finished { false }, timedOut { false };
    std::thread watchdog ([&]
    {
        for (int i = 0; i < 300 && ! finished; ++i)
            std::this_thread::sleep_for (std::chrono::milliseconds (100));

        if (! finished)
        {
            timedOut = true;
            process.kill();
        }
    });

    auto output = process.readAllProcessOutput();
    finished = true;
    watchdog.join();

    if (timedOut)
    {
        error = "Reading that video took too long. Check that the file is on this computer and try again.";
        return std::nullopt;
    }

    auto info = parseProbe (juce::JSON::parse (output));

    if (info.width <= 0 || info.height <= 0)
    {
        error = "That doesn't look like a video Tracksmith can read.";
        return std::nullopt;
    }

    if (info.fps <= 0.0)
    {
        error = "Tracksmith couldn't tell this video's frame rate, so it can't use it.";
        return std::nullopt;
    }

    return info;
}

juce::String filterPath (const juce::File& file)
{
    // shortcut: a backslash in a Linux file name is read as a separator, fine for any real path.
    auto path = file.getFullPathName().replaceCharacter ('\\', '/');

    auto escape = [] (const juce::String& s, const juce::String& special)
    {
        juce::String out;

        for (auto c : s)
        {
            if (special.containsChar (c)) out << '\\';
            out << juce::String::charToString (c);
        }

        return out;
    };

    // Once for the option value (`\ ' :`), once for the filtergraph around it (`\ ' , ; [ ]` and spaces).
    return escape (escape (path, "\\':"), "\\',;[] ");
}

juce::StringArray hardwareDecoding()
{
   #if JUCE_MAC
    return { "-hwaccel", "videotoolbox" };
   #elif JUCE_WINDOWS
    return { "-hwaccel", "d3d11va" };
   #else
    return { "-hwaccel", "auto" };
   #endif
}

bool FfmpegJob::start (juce::StringArray args, bool frames)
{
    auto tool = findFfmpeg();

    if (! tool)
        return false;

    args.insert (0, tool->getFullPathName());
    killed = false;
    exitCode = -1;
    ended = ! process.start (args, frames ? juce::ChildProcess::wantStdOut : juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr);
    return ! ended;
}

bool FfmpegJob::isRunning()
{
    if (ended)
        return false;

    if (process.isRunning())
        return true;

    // Read once, right after the reap: JUCE forgets a signalled process's status and reports 0 for it later.
    exitCode = (int) process.getExitCode();
    ended = true;
    return false;
}

void FfmpegJob::kill()
{
    // An ended process that isn't reaped yet is a zombie, so its PID can't be reused before isRunning() reaps it.
    if (isRunning() && process.kill())
        killed = true;
}

bool FfmpegJob::wait (int ms)
{
    for (auto until = juce::Time::getMillisecondCounter() + (juce::uint32) ms; isRunning();)
    {
        if (juce::Time::getMillisecondCounter() >= until)
            return false;

        juce::Thread::sleep (2);
    }

    return true;
}

int FfmpegJob::readSome (void* dest, int bytes)
{
    return process.readProcessOutput (dest, bytes);
}

std::optional<double> FfmpegJob::progressSeconds (const juce::String& line)
{
    auto t = line.trim();

    if (! t.startsWith ("out_time_us="))
        return std::nullopt;

    auto value = t.fromFirstOccurrenceOf ("=", false, false);

    if (! value.containsOnly ("-0123456789") || value.isEmpty())
        return std::nullopt;

    return (double) value.getLargeIntValue() / 1.0e6;
}
}
