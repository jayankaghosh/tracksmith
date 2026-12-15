#pragma once

#include <JuceHeader.h>
#include <optional>

namespace ts
{
/** ffmpeg and ffprobe: Homebrew, Tracksmith's tools folder, the system, winget and Scoop, in that order. */
std::optional<juce::File> findFfmpeg();
std::optional<juce::File> findFfprobe();

/** What a video file is, with width and height as it is shown (a phone's sideways file with a
    rotation flag is already turned the right way up). */
struct VideoInfo
{
    int width = 0, height = 0;
    double fps = 0.0, duration = 0.0;
    bool hasAudio = false;
    juce::String transfer;      // "arib-std-b67" for HLG, "smpte2084" for PQ, "bt709" for ordinary video
};

/** Reads `ffprobe -print_format json -show_streams -show_format` output. Width 0 when there is no picture. */
VideoInfo parseProbe (const juce::var& json);

/** Runs ffprobe on `file`. Nothing, with the reason in `error`, when it can't be read as a video. */
std::optional<VideoInfo> probeVideo (const juce::File& file, juce::String& error);

/** `file`'s path as the value of a filter option inside an ffmpeg filtergraph (`lut3d=file=<here>`),
    escaped for both levels of ffmpeg's quoting. Backslashes become slashes, which Windows accepts too. */
juce::String filterPath (const juce::File& file);

/** One ffmpeg run in a child process, killed with the job. */
class FfmpegJob
{
public:
    ~FfmpegJob() { kill(); }

    /** Starts ffmpeg with `args` (the program itself is added). `frames` reads raw output from stdout
        only; otherwise stdout and stderr arrive together. False when ffmpeg is missing or won't start. */
    bool start (juce::StringArray args, bool frames);

    /** Waits for up to `bytes` of output; 0 or less once the process has ended. */
    int readSome (void* dest, int bytes);

    bool isRunning() { return process.isRunning(); }
    void kill() { process.kill(); }

    /** Seconds done, from a `-progress pipe:1` line (`out_time_us=2500000`); nothing for other lines. */
    static std::optional<double> progressSeconds (const juce::String& line);

private:
    juce::ChildProcess process;
};
}
