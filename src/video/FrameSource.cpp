#include "FrameSource.h"
#include <cmath>

namespace ts
{
namespace
{
constexpr size_t ringSize = 8, stillsKept = 30;
}

FrameSource::FrameSource (const juce::File& p, int previewHeight) : proxy (p)
{
    juce::String error;

    if (auto info = probeVideo (proxy, error))
    {
        height = std::max (2, previewHeight / 2 * 2);
        width = std::max (2, (int) std::lround ((double) height * info->width / info->height / 2) * 2);
        fps = info->fps;
    }
}

FrameSource::~FrameSource() { stop(); }

juce::StringArray FrameSource::decodeArgs (int firstFrame) const
{
    juce::StringArray args { "-v", "error", "-nostats" };

    // A quarter frame early: ffmpeg keeps the frames from the seek time on, so the first is exactly `firstFrame`.
    if (firstFrame > 0)
        args.addArray ({ "-ss", juce::String ((firstFrame - 0.25) / fps, 6) });

    args.addArray ({ "-i", proxy.getFullPathName(), "-an", "-sn",
                     "-vf", "fps=" + juce::String (fps, 6) + ",scale=" + juce::String (width) + ":" + juce::String (height) + ":flags=area",
                     "-f", "rawvideo", "-pix_fmt", "bgra", "pipe:1" });   // bgra in memory is JUCE's ARGB on little-endian machines
    return args;
}

bool FrameSource::readFrame (FfmpegJob& from, juce::Image& image)
{
    juce::Image::BitmapData pixels (image, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < height; ++y)
        for (int held = 0; held < width * 4;)
        {
            auto n = from.readSome (pixels.getLinePointer (y) + held, width * 4 - held);

            if (n <= 0)
                return false;

            held += n;
        }

    return true;
}

void FrameSource::playFrom (double seconds)
{
    stop();

    if (width == 0)
        return;

    auto firstFrame = (int) std::floor (std::max (0.0, seconds) * fps + 1.0e-6);
    {
        std::lock_guard<std::mutex> l (lock);
        ring.clear();
        asked = -1.0e9;
        stopping = false;
    }

    job = std::make_unique<FfmpegJob>();

    if (! job->start (decodeArgs (firstFrame), true))
    {
        job.reset();
        return;
    }

    thread = std::thread ([this, firstFrame] { decode (firstFrame); });
}

void FrameSource::decode (int firstFrame)
{
    for (int n = firstFrame;; ++n)
    {
        juce::Image image;
        {
            std::lock_guard<std::mutex> l (lock);

            if (! spare.empty())
            {
                image = spare.back();
                spare.pop_back();
            }
        }

        if (! image.isValid())
            image = juce::Image (juce::Image::ARGB, width, height, false, juce::SoftwareImageType());

        if (! readFrame (*job, image))
            return;

        std::unique_lock<std::mutex> l (lock);
        wake.wait (l, [this] { return stopping || ring.size() < ringSize; });

        if (stopping)
            return;

        ring.push_back ({ n / fps, image });
    }
}

void FrameSource::stop()
{
    {
        std::lock_guard<std::mutex> l (lock);
        stopping = true;
    }

    wake.notify_all();

    if (job != nullptr)
        job->kill();

    if (thread.joinable())
        thread.join();

    if (job != nullptr)
        job->finishedOk();   // reaps the killed process
}

bool FrameSource::isDecoding()
{
    return job != nullptr && job->isRunning();
}

juce::Image FrameSource::frameAt (double seconds)
{
    std::lock_guard<std::mutex> l (lock);
    asked = seconds;

    // Frames older than the newest one due are never shown again: their space goes to the decoder.
    while (ring.size() >= 2 && ring[1].time <= asked + 1.0e-6)
    {
        if (ring.front().image.getReferenceCount() == 1)   // nobody outside holds it, so it can be written over
            spare.push_back (ring.front().image);

        ring.pop_front();
    }

    wake.notify_all();
    return ! ring.empty() && ring.front().time <= seconds + 1.0e-6 ? ring.front().image : juce::Image();
}

juce::Image FrameSource::stillAt (double seconds)
{
    if (width == 0)
        return {};

    auto frame = (int) std::floor (std::max (0.0, seconds) * fps + 1.0e-6);

    if (auto found = stills.find (frame); found != stills.end())
        return found->second;

    auto args = decodeArgs (frame);
    args.insert (args.indexOf ("-f"), "-frames:v");
    args.insert (args.indexOf ("-f"), "1");

    FfmpegJob still;
    juce::Image image (juce::Image::ARGB, width, height, false, juce::SoftwareImageType());

    if (! still.start (args, true) || ! readFrame (still, image))
        return {};

    stills[frame] = image;
    stillOrder.push_back (frame);

    if (stillOrder.size() > stillsKept)
    {
        stills.erase (stillOrder.front());
        stillOrder.pop_front();
    }

    return image;
}
}
