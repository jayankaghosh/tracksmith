#include "Proxy.h"
#include "VideoLook.h"

namespace ts
{
juce::Result makeProxy (const juce::File& video, const VideoInfo& info, const juce::File& proxy, std::function<bool (float)> progress)
{
    if (info.width <= 0 || info.height <= 0 || info.fps <= 0)
        return juce::Result::fail ("That doesn't look like a video Tracksmith can read.");

    // Short side 960 px (never enlarged), long side in proportion, both even.
    auto shortSide = std::min (960, std::min (info.width, info.height) / 2 * 2);
    auto even = [] (double v) { return std::max (2, (int) std::lround (v / 2) * 2); };
    auto w = info.width >= info.height ? even ((double) info.width * shortSide / info.height) : shortSide;
    auto h = info.width >= info.height ? shortSide : even ((double) info.height * shortSide / info.width);

    auto work = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Tracksmith").getNonexistentChildFile ("proxy", {}, false);
    work.createDirectory();
    struct Cleanup { juce::File dir; ~Cleanup() { dir.deleteRecursively(); } } cleanup { work };

    auto filters = "fps=" + juce::String (info.fps, 6) + ",scale=" + juce::String (w) + ":" + juce::String (h) + ":flags=area";

    if (info.transfer == "arib-std-b67")
    {
        auto cube = work.getChildFile ("hlg.cube");
        writeHlgCube (cube);

        if (cube.getSize() <= 0)
            return juce::Result::fail ("Tracksmith couldn't write its colour file for this HDR video. Check there's free disk space.");

        // Resized first, so the 16-bit conversion and the LUT work on a proxy-sized picture, not 4K.
        filters << ":in_color_matrix=bt2020:in_range=tv,format=gbrp16le,lut3d=file=" << filterPath (cube)
                << ",scale=out_color_matrix=bt709:out_range=tv";
    }

    filters << ",format=yuv420p,setparams=color_primaries=bt709:color_trc=bt709:colorspace=bt709";

    auto partial = proxy.getSiblingFile (proxy.getFileNameWithoutExtension() + ".partial.mp4");
    auto args = hardwareDecoding();
    args.addArray ({ "-v", "error", "-nostats", "-progress", "pipe:1", "-i", video.getFullPathName(), "-an", "-sn", "-vf", filters,
                     "-c:v", "libx264", "-preset", "veryfast", "-crf", "20", "-g", "12",
                     "-color_primaries", "bt709", "-color_trc", "bt709", "-colorspace", "bt709",   // older ffmpeg tags the file from these, not the frames
                     "-y", "-f", "mp4", partial.getFullPathName() });

    FfmpegJob job;

    if (! job.start (args, false))
        return juce::Result::fail ("Video tools aren't installed. Open Tracksmith > Setup to install them.");

    juce::String pending, errors;
    bool ended = false, cancelled = false;
    char buffer[1024];

    for (int n; ! cancelled && (n = job.readSome (buffer, sizeof (buffer))) > 0;)
    {
        pending << juce::String::fromUTF8 (buffer, n);

        while (pending.containsChar ('\n'))
        {
            auto line = pending.upToFirstOccurrenceOf ("\n", false, false).trim();
            pending = pending.fromFirstOccurrenceOf ("\n", false, false);

            if (auto seconds = FfmpegJob::progressSeconds (line))
            {
                auto done = (float) juce::jlimit (0.0, 0.99, *seconds / std::max (0.001, info.duration));

                if (progress && ! progress (done))
                {
                    cancelled = true;
                    break;
                }
            }
            else if (line == "progress=end")
                ended = true;
            else if (line.isNotEmpty() && ! line.containsChar ('='))
                errors = line;
        }
    }

    if (cancelled)
        job.kill();

    auto ok = ! cancelled && job.finishedOk() && ended && partial.getSize() > 0;

    if (ok && ! partial.moveFileTo (proxy))
    {
        partial.deleteFile();
        return juce::Result::fail ("Tracksmith couldn't save the preview copy in " + proxy.getParentDirectory().getFullPathName() + ".");
    }

    if (! ok)
    {
        job.kill();
        job.finishedOk();   // the file is closed before it's removed (Windows won't delete an open file)
        partial.deleteFile();
        return juce::Result::fail (cancelled ? "Stopped." : "Tracksmith couldn't make a preview copy of this video" + (errors.isEmpty() ? juce::String (".") : ": " + errors));
    }

    if (progress)
        progress (1.0f);

    return juce::Result::ok();
}
}
