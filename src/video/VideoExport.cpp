#include "VideoExport.h"
#include "core/ProjectFolder.h"

namespace ts
{
namespace
{
juce::String seconds (double s) { return juce::String (s, 3); }

/** The first of "name.mp4", "name 2.mp4"... in `dir` that doesn't exist (nor its partial file). */
juce::File freeName (const juce::File& dir, const juce::String& name)
{
    auto file = dir.getChildFile (name + ".mp4");

    for (int n = 2; file.exists() || file.getSiblingFile (file.getFileNameWithoutExtension() + ".partial.mp4").exists(); ++n)
        file = dir.getChildFile (name + " " + juce::String (n) + ".mp4");

    return file;
}

/** The project's export name: its video's name, made safe for a file name. */
juce::String exportName (const VideoProject& p)
{
    auto name = ProjectFolder::sanitiseName (p.video.getFileNameWithoutExtension());
    return name.isEmpty() ? juce::String ("Video") : name;
}

bool writeText (const juce::File& f, const juce::String& text)
{
    return f.replaceWithText (text, false, false, "\n") && f.getSize() == (juce::int64) text.getNumBytesAsUTF8();
}
}

ExportPlan planExport (const VideoProject& p, const FacePath* facePath, const juce::File& workDir, const juce::File& destination)
{
    ExportPlan plan;
    FacePath centred;
    auto& path = facePath != nullptr ? *facePath : centred;
    auto out = outputSize (p);
    auto fps = p.info.fps;
    auto crops = cropsFrame (p);

    plan.cube = workDir.getChildFile ("look.cube");
    plan.hlgCube = workDir.getChildFile ("hlg.cube");
    plan.mask = workDir.getChildFile ("mask.png");
    plan.cropCommands = workDir.getChildFile ("crop.cmd");
    plan.vignetteCommands = workDir.getChildFile ("vignette.cmd");
    plan.songWav = workDir.getChildFile ("song.wav");
    plan.destination = destination;
    plan.name = exportName (p);
    plan.partial = destination.getSiblingFile (destination.getFileNameWithoutExtension() + ".partial.mp4");
    plan.look = paramsFor (p.look);
    plan.width = out.x;
    plan.height = out.y;
    plan.length = p.trimmedLength();
    plan.hlg = p.info.transfer == "arib-std-b67";

    // The picture crop has one size for the clip (only x and y move): even, inside the source.
    auto even = [] (float v, int most) { return juce::jlimit (2, most / 2 * 2, juce::roundToInt (v / 2) * 2); };
    auto first = projectCrop (p, path, (int) std::lround (p.trimStart * fps));
    auto w = even (first.w, p.info.width), h = even (first.h, p.info.height);
    auto frames = (int) std::ceil (plan.length * fps - 1e-6);
    juce::Point<int> pic0, vig0;

    for (int i = 0; i < frames; ++i)
    {
        // Floored, so a frame's own (rounded) timestamp is never just before its line.
        auto t = std::floor (i / fps * 1e6) / 1e6;
        auto frame = (int) std::lround ((p.trimStart + t) * fps);
        auto crop = projectCrop (p, path, frame);
        auto x = juce::jlimit (0, p.info.width - w, juce::roundToInt (crop.x));
        auto y = juce::jlimit (0, p.info.height - h, juce::roundToInt (crop.y));
        auto cut = vignetteCut (crop, path, frame, out.x, out.y);
        auto time = juce::String (t, 6);

        if (i == 0) { pic0 = { x, y }; vig0 = cut; }

        if (crops)
            plan.cropText << time << " crop@pic x " << x << ", crop@pic y " << y << ";\n";

        plan.vignetteText << time << " crop@vig x " << cut.x << ", crop@vig y " << cut.y << ";\n";
    }

    // Each chain gets its own sendcmd: a command sent from one chain reaches a filter in the other a few frames late.
    auto rate = juce::String (fps, 6);
    juce::String picture = "[0:v]fps=" + rate;

    if (crops)
        picture << ",sendcmd=f=" << filterPath (plan.cropCommands) << ",crop@pic=" << w << ":" << h << ":" << pic0.x << ":" << pic0.y;

    picture << ",scale=" << out.x << ":" << out.y << ":flags=lanczos";

    // HLG: converted after the scale (on the output-size picture, not 4K), as the preview copy is.
    if (plan.hlg)
        picture << ":in_color_matrix=bt2020:in_range=tv,format=gbrp16le,lut3d=file=" << filterPath (plan.hlgCube);

    picture << ",format=gbrp[p]";

    // The mask is read and converted once, then repeated.
    auto mask = "[2:v]format=gbrp,loop=loop=-1:size=1:start=0,sendcmd=f=" + filterPath (plan.vignetteCommands) + ",crop@vig=" + juce::String (out.x) + ":" + juce::String (out.y)
              + ":" + juce::String (vig0.x) + ":" + juce::String (vig0.y) + "[m]";

    auto [fadeIn, fadeOut] = p.effectiveFades();
    juce::String graded = "[p][m]blend=all_mode=multiply:shortest=1,lut3d=file=" + filterPath (plan.cube) + ":interp=tetrahedral";

    if (fadeIn > 0)  graded << ",fade=t=in:st=0:d=" << seconds (fadeIn);
    if (fadeOut > 0) graded << ",fade=t=out:st=" << seconds (plan.length - fadeOut) << ":d=" << seconds (fadeOut);

    graded << ",scale=out_color_matrix=bt709:out_range=tv,format=yuv420p[v]";

    plan.args = hardwareDecoding();
    plan.args.addArray ({ "-v", "error", "-nostdin", "-nostats", "-progress", "pipe:1",
                          "-ss", juce::String (p.trimStart, 6), "-i", p.video.getFullPathName(),
                          "-i", plan.songWav.getFullPathName(),
                          "-framerate", rate, "-i", plan.mask.getFullPathName(),
                          "-filter_complex", picture + ";" + mask + ";" + graded,
                          "-map", "[v]", "-map", "1:a", "-t", juce::String (plan.length, 6),
                          "-c:v", "libx264", "-crf", "17", "-preset", "fast",
                          "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
                          "-c:a", "aac", "-b:a", "256k", "-movflags", "+faststart", "-y", "-f", "mp4", plan.partial.getFullPathName() });
    return plan;
}

juce::File exportDestination (const VideoProject& p, const juce::File& dir)
{
    return freeName (dir, exportName (p));
}

juce::Result renderSong (Session& session, const VideoProject& p, const juce::File& wav)
{
    constexpr double rate = 48000;
    juce::AudioBuffer<float> song;
    auto range = te::TimeRange (te::TimePosition::fromSeconds (p.trimStart), te::TimeDuration::fromSeconds (p.trimmedLength()));

    if (! session.renderRange (range, rate, song))
    {
        song.setSize (2, (int) std::lround (p.trimmedLength() * rate));   // nothing to play: silence
        song.clear();
    }

    wav.deleteFile();
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream (new juce::FileOutputStream (wav));
    auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24));

    if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (song, 0, song.getNumSamples()))
        return juce::Result::fail ("Tracksmith couldn't write the song for the video. Check there's free disk space.");

    return juce::Result::ok();
}

juce::Result exportVideo (ExportPlan& plan, std::function<bool (float)> progress)
{
    auto diskFull = juce::Result::fail ("Tracksmith couldn't write its work files for the export. Check there's free disk space.");

    if (! writeCube (plan.look, plan.cube) || (plan.hlg && ! writeHlgCube (plan.hlgCube))
        || (plan.cropText.isNotEmpty() && ! writeText (plan.cropCommands, plan.cropText)) || ! writeText (plan.vignetteCommands, plan.vignetteText))
        return diskFull;

    {
        plan.mask.deleteFile();
        juce::FileOutputStream stream (plan.mask);
        juce::PNGImageFormat png;

        if (! stream.openedOk() || ! png.writeImageToStream (vignetteMask (plan.width, plan.height, plan.look), stream) || (stream.flush(), stream.getStatus().failed()))
            return diskFull;
    }

    if (! plan.destination.getParentDirectory().createDirectory())
        return juce::Result::fail ("Tracksmith couldn't make the folder " + plan.destination.getParentDirectory().getFullPathName() + ".");

    FfmpegJob job;

    if (! job.start (plan.args, false))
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

            if (auto done = FfmpegJob::progressSeconds (line))
            {
                if (progress && ! progress ((float) juce::jlimit (0.0, 0.99, *done / std::max (0.001, plan.length))))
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

    auto ok = ! cancelled && job.finishedOk() && ended && plan.partial.getSize() > 0;

    // A cancel during ffmpeg's last step (moving the index to the front) comes after its last progress line.
    if (ok && progress && ! progress (1.0f))
        ok = false, cancelled = true;

    if (ok)
    {
        // Something may have appeared under the name since the plan was made: never replace it.
        if (plan.destination.exists())
            plan.destination = freeName (plan.destination.getParentDirectory(), plan.name);

        ok = plan.partial.moveFileTo (plan.destination);

        if (! ok)
            errors = "it couldn't be saved in " + plan.destination.getParentDirectory().getFullPathName();
    }

    if (! ok)
    {
        job.kill();
        job.finishedOk();   // the file is closed before it's removed (Windows won't delete an open file)
        plan.partial.deleteFile();
        return juce::Result::fail (cancelled ? "Stopped." : "The video couldn't be exported" + (errors.isEmpty() ? juce::String (".") : ": " + errors));
    }

    return juce::Result::ok();
}
}
