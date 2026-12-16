#pragma once

#include <JuceHeader.h>
#include <atomic>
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

/** The input options that decode on the graphics chip: VideoToolbox on the Mac, D3D11 on Windows, VAAPI or
    CUDA on Linux when there is one. ffmpeg falls back to software when the chip can't. */
juce::StringArray hardwareDecoding();

/** One ffmpeg run in a child process, killed with the job. JUCE's posix ChildProcess reaps the process when
    asked whether it runs but keeps its PID and would still signal it, so the job remembers that it ended and
    never signals a PID the system may have given to another program since. */
class FfmpegJob
{
public:
    ~FfmpegJob() { kill(); wait (2000); }   // the wait reaps it: no zombie left

    /** Starts ffmpeg with `args` (the program itself is added). `frames` reads raw output from stdout
        only; otherwise stdout and stderr arrive together. False when ffmpeg is missing or won't start. */
    bool start (juce::StringArray args, bool frames);

    /** Waits for up to `bytes` of output; 0 or less once the process has ended. */
    int readSome (void* dest, int bytes);

    bool isRunning();

    /** Stops ffmpeg if it's still running (never signals one that has ended). */
    void kill();

    /** Waits for ffmpeg to end; true when it ended by itself without an error. */
    bool finishedOk() { return wait (10000) && ! killed && exitCode == 0; }

    /** True once kill() has signalled the process. */
    bool wasKilled() const { return killed; }

    /** Seconds done, from a `-progress pipe:1` line (`out_time_us=2500000`); nothing for other lines. */
    static std::optional<double> progressSeconds (const juce::String& line);

private:
    juce::ChildProcess process;
    std::atomic<bool> ended { true }, killed { false };
    std::atomic<int> exitCode { -1 };

    bool wait (int ms);
};
}
