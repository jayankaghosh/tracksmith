#include "TestHelpers.h"
#include "video/VideoController.h"
#include "video/VideoExport.h"

namespace ts
{
struct VideoExportTests : juce::UnitTest
{
    VideoExportTests() : juce::UnitTest ("VideoExport", "Tracksmith") {}

    /** "0.041666 crop@pic x 12, crop@pic y 34;" as { time, 12, 34 }. */
    static std::array<double, 3> parseLine (const juce::String& line)
    {
        auto t = juce::StringArray::fromTokens (line.removeCharacters (",;"), " ", "");
        return { t[0].getDoubleValue(), t[3].getDoubleValue(), t[6].getDoubleValue() };
    }

    static juce::StringArray linesOf (const juce::String& text)
    {
        juce::StringArray lines;
        lines.addLines (text);
        lines.removeEmptyStrings();
        return lines;
    }

    static juce::String filterOf (const ExportPlan& plan) { return plan.args[plan.args.indexOf ("-filter_complex") + 1]; }

    /** The W:H of `name=W:H:...` in the filtergraph. */
    static juce::Point<int> sizeIn (const ExportPlan& plan, const juce::String& name)
    {
        auto t = juce::StringArray::fromTokens (filterOf (plan).fromFirstOccurrenceOf (name + "=", false, false), ":", "");
        return { t[0].getIntValue(), t[1].getIntValue() };
    }

    /** Raw RGB24 bytes ffmpeg writes for `args` (the output options are added). */
    static juce::MemoryBlock rgbFrame (juce::StringArray args)
    {
        args.insert (0, "-v");
        args.insert (1, "error");
        args.addArray ({ "-frames:v", "1", "-f", "rawvideo", "-pix_fmt", "rgb24", "-" });
        FfmpegJob job;
        juce::MemoryOutputStream out;

        if (job.start (args, true))
        {
            char buffer[65536];

            for (int n; (n = job.readSome (buffer, sizeof (buffer))) > 0;)
                out.write (buffer, (size_t) n);
        }

        return out.getMemoryBlock();
    }

    static juce::String ffmpegChildren()
    {
       #if JUCE_WINDOWS
        return {};
       #else
        juce::ChildProcess p;
        p.start (juce::StringArray { "pgrep", "-P", juce::String (getpid()), "ffmpeg" });
        return p.readAllProcessOutput().trim();
       #endif
    }

    static bool waitFor (std::function<bool()> done, int ms)
    {
        auto until = juce::Time::getMillisecondCounter() + (juce::uint32) ms;

        while (! done())
        {
            if (juce::Time::getMillisecondCounter() > until)
                return false;

            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }

        return true;
    }

    void runTest() override
    {
        VideoProject p;
        p.video = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Clip.mov");
        p.info.width = 1280;
        p.info.height = 720;
        p.info.fps = 24;
        p.info.duration = 10;
        p.info.hasAudio = true;
        p.orientation = Orientation::portrait;
        p.format = "reels";
        p.trimStart = 1.5;
        p.trimEnd = 4.5;
        p.framing = 0.3f;

        FacePath path;

        for (int i = 0; i < 240; ++i)
        {
            path.cx.push_back (100.0f + 5.0f * (float) i);   // runs off the right edge: the crop must stop there
            path.cy.push_back (300.0f);
        }

        path.size = 100;
        auto work = test::tempDir();

        beginTest ("vertical: one crop line per output frame, from the face path frame trimStart later, inside the source");
        {
            auto plan = planExport (p, &path, work, work.getChildFile ("out.mp4"));
            auto pic = linesOf (plan.cropText), vig = linesOf (plan.vignetteText);
            expectEquals (pic.size(), 72);
            expectEquals (vig.size(), 72);
            expectEquals (plan.width, 1080);
            expectEquals (plan.height, 1920);

            auto size = sizeIn (plan, "crop@pic");
            expectWithinAbsoluteError ((float) size.x / (float) size.y, 9.0f / 16.0f, 0.01f);
            expect (size.x % 2 == 0 && size.y % 2 == 0, "even crop");

            for (int i = 0; i < pic.size(); ++i)
            {
                auto [t, x, y] = parseLine (pic[i]);
                expect (t <= i / 24.0 && t > i / 24.0 - 1e-5, "line " + juce::String (i) + " at " + juce::String (t, 6));
                expect (x >= 0 && x + size.x <= 1280 && y >= 0 && y + size.y <= 720, "inside the source: " + pic[i]);
                expect (pic[i].contains ("crop@pic x") && pic[i].contains ("crop@pic y") && pic[i].endsWith (";"));

                auto want = projectCrop (p, path, 36 + i);
                expectWithinAbsoluteError (x, (double) want.x, 1.0, "x from frame " + juce::String (36 + i));
                expectWithinAbsoluteError (y, (double) want.y, 1.0);

                auto [vt, vx, vy] = parseLine (vig[i]);
                auto cut = vignetteCut (want, path, 36 + i, 1080, 1920);
                expectEquals (vt, t);
                expectEquals ((int) vx, cut.x);
                expectEquals ((int) vy, cut.y);
                expect (vig[i].contains ("crop@vig x") && vig[i].contains ("crop@vig y"));
            }

            auto [t0, x0, y0] = parseLine (pic[0]);
            expectEquals (t0, 0.0);
            expectWithinAbsoluteError (x0, (double) projectCrop (p, path, 36).x, 1.0, "the first line uses face-path frame 36");
            expect (! juce::approximatelyEqual (x0, parseLine (pic[71])[1]), "the crop moves");

            auto ss = plan.args.indexOf ("-ss");
            expect (ss >= 0 && plan.args[ss + 1].getDoubleValue() == 1.5);
            expectEquals (plan.args[plan.args.indexOf ("-t") + 1].getDoubleValue(), 3.0);
            expect (plan.args.contains ("libx264") && plan.args.contains ("17") && plan.args.contains ("256k"));
            expectEquals (plan.args[plan.args.size() - 1], plan.partial.getFullPathName());
            expect (filterOf (plan).contains ("sendcmd=f=" + filterPath (plan.cropCommands)));
            expect (filterOf (plan).contains ("lut3d=file=" + filterPath (plan.cube)));
            expect (! filterOf (plan).contains (filterPath (plan.hlgCube)), "no HLG cube for SDR");
            expect (sizeIn (plan, "crop@vig") == juce::Point<int> (1080, 1920));
        }

        beginTest ("the fade-out starts at length - fadeOut");
        {
            p.fadeIn = 0.5;
            p.fadeOut = 0.8;
            auto plan = planExport (p, &path, work, work.getChildFile ("out.mp4"));
            expect (filterOf (plan).contains ("fade=t=in:st=0:d=0.500"), filterOf (plan));
            expect (filterOf (plan).contains ("fade=t=out:st=2.200:d=0.800"), filterOf (plan));

            p.fadeIn = p.fadeOut = 0;
            expect (! filterOf (planExport (p, &path, work, work.getChildFile ("out.mp4"))).contains ("fade"), "no fades");
            p.fadeIn = 1;
            p.fadeOut = 2;
        }

        beginTest ("landscape at 1.0x has no picture crop; HLG converts after the crop and scale");
        {
            auto flat = p;
            flat.orientation = Orientation::landscape;
            flat.format = "youtube";
            flat.framing = 0;
            flat.info.transfer = "arib-std-b67";
            auto plan = planExport (flat, &path, work, work.getChildFile ("out.mp4"));
            expect (plan.cropText.isEmpty());
            expect (! filterOf (plan).contains ("crop@pic"), filterOf (plan));
            expectEquals (linesOf (plan.vignetteText).size(), 72);
            expectEquals (plan.width, 1920);
            expect (plan.hlg);
            expect (filterOf (plan).contains ("in_color_matrix=bt2020:in_range=tv,format=gbrp16le,lut3d=file=" + filterPath (plan.hlgCube)), filterOf (plan));
        }

        beginTest ("the destination never overwrites: name 2.mp4");
        {
            auto dir = work.getChildFile ("Exports");
            expect (exportDestination (p, dir) == dir.getChildFile ("Clip.mp4"));
            dir.createDirectory();
            dir.getChildFile ("Clip.mp4").create();
            expect (exportDestination (p, dir) == dir.getChildFile ("Clip 2.mp4"));
            auto plan = planExport (p, &path, work, dir.getChildFile ("Clip 2.mp4"));
            expect (plan.partial == dir.getChildFile ("Clip 2.partial.mp4"));
            expectEquals (plan.name, juce::String ("Clip"));
        }

        live();
    }

    void live()
    {
        auto ffmpeg = findFfmpeg();

        if (! ffmpeg || ! findFfprobe())
        {
            logMessage ("ffmpeg isn't installed: the live export tests are skipped");
            return;
        }

        auto root = test::tempDir().getChildFile ("Sweet child's [take], 1");
        root.createDirectory();
        auto clip = root.getChildFile ("face clip.mp4"), exports = root.getChildFile ("Exports");
        auto photo = juce::File (TS_TEST_DATA_DIR).getChildFile ("face.jpg");
        auto song = test::writeSineWav (root.getChildFile ("song.wav"), 3.0, 330.0, 48000.0);

        beginTest ("live: test clip");
        {
            // The photo slides right (the crop follows) and down (the face moves inside the full-height crop, so the vignette's slice moves).
            FfmpegJob make;
            expect (make.start ({ "-v", "error", "-f", "lavfi", "-i", "color=c=0xc0c0c0:s=1280x720:r=24:d=4", "-loop", "1", "-i", photo.getFullPathName(),
                                  "-f", "lavfi", "-i", "sine=frequency=440:d=4", "-filter_complex", "[0:v][1:v]overlay=x='t*160':y='t*60':shortest=1,format=yuv420p[v]",
                                  "-map", "[v]", "-map", "2:a", "-t", "4", "-c:v", "libx264", "-crf", "12", "-c:a", "aac", clip.getFullPathName() }, false));
            expect (make.finishedOk() && clip.existsAsFile());
        }

        auto& engine = test::engine();
        ActiveSong active;
        VideoController c (engine, active, root.getChildFile ("Library"));
        expect (c.importVideo (clip, song).wasOk());
        expect (waitFor ([&] { return ! c.busy(); }, 120000), "jobs finish");
        c.setSongOffset (0.5);
        c.setTrim (0.5, 3.5);
        c.setFades (0.5, 0.5);
        c.setOrientation (Orientation::portrait);
        auto& proj = c.project();

        auto run = [&] (std::function<bool (float)> progress, ExportPlan& plan)
        {
            auto work = root.getChildFile ("Work");
            work.deleteRecursively();
            work.createDirectory();
            plan = planExport (proj, &c.facePath(), work, exportDestination (proj, exports));
            auto rendered = renderSong (*c.songSession(), proj, plan.songWav);
            expect (rendered.wasOk(), rendered.getErrorMessage());
            return exportVideo (plan, progress);
        };

        beginTest ("live: a 3 s export in a folder with quotes, brackets and a comma");
        {
            ExportPlan plan;
            float last = 0;
            auto r = run ([&] (float f) { last = f; return true; }, plan);
            expect (r.wasOk(), r.getErrorMessage());
            expect (plan.destination == exports.getChildFile ("face clip.mp4"), plan.destination.getFullPathName());
            expect (! plan.partial.exists(), "no partial left");
            expectEquals (last, 1.0f);

            juce::String error;
            auto info = probeVideo (plan.destination, error);
            expect (info.has_value(), error);

            if (info)
            {
                expectEquals (info->width, 1080);
                expectEquals (info->height, 1920);
                expectWithinAbsoluteError (info->duration, 3.0, 0.05);
                expect (info->hasAudio);
            }

            auto first = rgbFrame ({ "-i", plan.destination.getFullPathName(), "-vf", "scale=108:192" });
            expectEquals ((int) first.getSize(), 108 * 192 * 3);
            auto brightest = 0;

            for (size_t i = 0; i < first.getSize(); ++i)
                brightest = std::max (brightest, (int) ((juce::uint8*) first.getData())[i]);

            expect (brightest < 24, "the first frame is black (fade in): " + juce::String (brightest));

            // Frame 36 (1.5 s) of the export is source frame 48: crop and scale it the same way, then grade it as the preview does.
            auto line = parseLine (linesOf (plan.cropText)[36]);
            auto vig = parseLine (linesOf (plan.vignetteText)[36]);
            auto size = sizeIn (plan, "crop@pic");
            auto crop = "crop=" + juce::String (size.x) + ":" + juce::String (size.y) + ":" + juce::String ((int) line[1]) + ":" + juce::String ((int) line[2]);
            auto src = rgbFrame ({ "-i", clip.getFullPathName(), "-vf", "select=eq(n\\,48)," + crop + ",scale=1080:1920:flags=lanczos" });
            auto out = rgbFrame ({ "-i", plan.destination.getFullPathName(), "-vf", "select=eq(n\\,36)" });
            expectEquals ((int) src.getSize(), 1080 * 1920 * 3);
            expectEquals ((int) out.getSize(), 1080 * 1920 * 3);

            if (src.getSize() == out.getSize() && out.getSize() == 1080 * 1920 * 3)
            {
                juce::Image want (juce::Image::RGB, 1080, 1920, false, juce::SoftwareImageType());
                {
                    juce::Image::BitmapData d (want, juce::Image::BitmapData::writeOnly);
                    auto* s = (const juce::uint8*) src.getData();

                    for (int y = 0; y < 1920; ++y)
                        for (int x = 0; x < 1080; ++x, s += 3)
                            ((juce::PixelRGB*) d.getPixelPointer (x, y))->setARGB (255, s[0], s[1], s[2]);
                }

                LookPreview look;
                look.set (plan.look);
                look.apply (want, { (int) vig[1], (int) vig[2] });
                juce::Image::BitmapData d (want, juce::Image::BitmapData::readOnly);
                auto* o = (const juce::uint8*) out.getData();

                // 9x9 averages: the encoder's 4:2:0 and noise move single pixels more than the look does.
                for (auto [px, py, what] : { std::tuple { 540, 960, "centre" }, { 30, 30, "top-left corner" }, { 1050, 1890, "bottom-right corner" } })
                    for (int ch = 0; ch < 3; ++ch)
                    {
                        double a = 0, b = 0;

                        for (int y = py - 4; y <= py + 4; ++y)
                            for (int x = px - 4; x <= px + 4; ++x)
                            {
                                auto pixel = d.getPixelColour (x, y);
                                a += ch == 0 ? pixel.getRed() : ch == 1 ? pixel.getGreen() : pixel.getBlue();
                                b += o[(y * 1080 + x) * 3 + ch];
                            }

                        expectWithinAbsoluteError (b / 81, a / 81, 4.0, juce::String (what) + " channel " + juce::String (ch));
                    }
            }
        }

        beginTest ("live: cancelling part way leaves no partial file, no destination and no ffmpeg");
        {
            ExportPlan plan;
            auto r = run ([] (float) { return false; }, plan);
            expect (r.failed());
            expect (! plan.partial.exists(), "no partial");
            expect (! plan.destination.exists(), "no destination");
            expectEquals (plan.destination.getFileName(), juce::String ("face clip 2.mp4"));
            expectEquals (ffmpegChildren(), juce::String());
        }

        beginTest ("live: a cancel after the last progress line (while the file is finished) still stops it");
        {
            ExportPlan plan;
            auto r = run ([] (float f) { return f < 1.0f; }, plan);
            expect (r.failed());
            expect (! plan.partial.exists(), "no partial");
            expect (! plan.destination.exists(), "no destination");
        }

        beginTest ("live: a name taken during the export: the next free one, from the project's name");
        {
            ExportPlan plan;
            juce::File planned;
            auto r = run ([&] (float) { if (planned == juce::File()) { planned = plan.destination; planned.create(); } return true; }, plan);
            expect (r.wasOk(), r.getErrorMessage());
            expect (planned.existsAsFile() && planned.getSize() == 0, "the file that appeared is kept");
            expect (plan.destination != planned && plan.destination.getSize() > 0);
            // "face clip 3", not "face clip 2 2"
            expect (plan.destination.getFileName() == "face clip " + juce::String (planned.getFileNameWithoutExtension().getTrailingIntValue() + 1) + ".mp4",
                    planned.getFileName() + " -> " + plan.destination.getFileName());
        }
    }
};

static VideoExportTests videoExportTests;
}
