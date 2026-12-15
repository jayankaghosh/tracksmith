#pragma once

#include "Ffmpeg.h"
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

namespace ts
{
/** Frames of a proxy at preview size, decoded by ffmpeg. playFrom streams on a background thread into a
    ring of 8 frames; frameAt picks from it and never waits, so a slow decoder drops frames instead of
    drifting. Call everything from one thread (the message thread). Images handed out are never written again. */
class FrameSource
{
public:
    explicit FrameSource (const juce::File& proxy, int previewHeight = 960);
    ~FrameSource();

    /** Starts a decoder at `seconds` (stopping any earlier one). */
    void playFrom (double seconds);
    void stop();

    /** The newest decoded frame at or before `seconds`; empty until the first arrives. */
    juce::Image frameAt (double seconds);

    /** One exact frame, decoded now (for scrubbing while paused); the last 30 are kept. Empty past the end. */
    juce::Image stillAt (double seconds);

    /** True while the streaming ffmpeg is alive. */
    bool isDecoding();

private:
    struct Frame { double time; juce::Image image; };

    juce::File proxy;
    int width = 0, height = 0;
    double fps = 0;

    std::unique_ptr<FfmpegJob> job;
    std::thread thread;
    std::mutex lock;
    std::condition_variable wake;
    std::deque<Frame> ring;
    std::vector<juce::Image> spare;   // frames nobody holds any more, written over instead of allocating
    double asked = -1.0e9;
    bool stopping = false;

    std::map<int, juce::Image> stills;
    std::deque<int> stillOrder;

    juce::StringArray decodeArgs (int firstFrame) const;
    bool readFrame (FfmpegJob&, juce::Image&);
    void decode (int firstFrame);
};
}
