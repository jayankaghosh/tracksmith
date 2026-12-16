#include "TestHelpers.h"
#include "video/FrameSource.h"
#include "video/Proxy.h"

namespace ts
{
struct FrameSourceTests : juce::UnitTest
{
    FrameSourceTests() : juce::UnitTest ("FrameSource", "Tracksmith") {}

    juce::File ffmpeg, ffprobe;

    bool make (juce::StringArray args)
    {
        args.insert (0, ffmpeg.getFullPathName());
        args.insert (1, "-v");
        args.insert (2, "error");
        juce::ChildProcess p;
        return p.start (args) && p.waitForProcessToFinish (60000) && p.getExitCode() == 0;
    }

    juce::String probe (const juce::File& file, const juce::String& entries)
    {
        juce::ChildProcess p;
        p.start (juce::StringArray { ffprobe.getFullPathName(), "-v", "error", "-select_streams", "v:0", "-show_entries", entries,
                                     "-of", "csv=p=0", file.getFullPathName() });
        return p.readAllProcessOutput().trim();
    }

    /** The frame number burnt into a test clip: 8 stripes, left to right bit 0 to 7, white when set. */
    static int counter (const juce::Image& image)
    {
        int n = 0;

        for (int bit = 0; bit < 8; ++bit)
            if (image.getPixelAt ((int) ((bit + 0.5) * image.getWidth() / 8), image.getHeight() / 2).getBrightness() > 0.5f)
                n |= 1 << bit;

        return n;
    }

    VideoInfo info (const juce::File& file)
    {
        juce::String error;
        auto i = probeVideo (file, error);
        expect (i.has_value(), error);
        return i.value_or (VideoInfo {});
    }

    void runTest() override
    {
        auto foundFfmpeg = findFfmpeg();
        auto foundFfprobe = findFfprobe();

        if (! foundFfmpeg || ! foundFfprobe)
        {
            logMessage ("ffmpeg isn't installed: the proxy and preview tests are skipped");
            return;
        }

        ffmpeg = *foundFfmpeg;
        ffprobe = *foundFfprobe;
        auto sources = test::tempDir().getChildFile ("Camera roll");
        auto project = test::tempDir().getChildFile ("My video");
        sources.createDirectory();
        project.createDirectory();

        beginTest ("test clips are made");
        auto count = sources.getChildFile ("count.mp4");
        expect (make ({ "-f", "lavfi", "-i", "color=c=black:s=320x240:r=24:d=3,format=yuv420p,"
                                             "geq=lum='if(mod(floor(N/pow(2\\,floor(X*8/W)))\\,2)\\,235\\,16)':cb=128:cr=128",
                        "-c:v", "libx264", "-pix_fmt", "yuv420p", count.getFullPathName() }));

        auto countProxy = project.getChildFile ("proxy.mp4");

        beginTest ("a proxy is made in the project folder, upright, ordinary colour, with progress");
        {
            juce::Array<float> seen;
            auto result = makeProxy (count, info (count), countProxy, [&] (float p) { seen.add (p); return true; });
            expect (result.wasOk(), result.getErrorMessage());
            expect (countProxy.existsAsFile());
            expect (! seen.isEmpty());
            expectEquals (seen.getLast(), 1.0f);
            expect (std::all_of (seen.begin(), seen.end(), [] (float p) { return p >= 0.0f && p <= 1.0f; }));
            expectEquals (probe (countProxy, "stream=width,height,color_transfer"), juce::String ("320,240,bt709"));
            expectEquals (project.getNumberOfChildFiles (juce::File::findFilesAndDirectories), 1);
            expectEquals (sources.getNumberOfChildFiles (juce::File::findFilesAndDirectories), 1);
        }

        beginTest ("a variable frame rate clip gives a constant rate proxy with as many frames as its length");
        {
            // Matroska keeps the jittered times on every ffmpeg from 4.4 (Ubuntu 22.04) on; the fine encoder time base stops
            // them being rounded back onto a 1/24 grid.
            auto vfr = sources.getChildFile ("vfr.mkv");
            expect (make ({ "-f", "lavfi", "-i", "testsrc2=s=320x240:r=24:d=3", "-vf", "settb=1/24000,setpts='(N+0.45*mod(N\\,3))/24/TB'",
                            "-enc_time_base", "1/24000", "-c:v", "libx264", vfr.getFullPathName() }));
            auto gaps = juce::StringArray::fromLines (probe (vfr, "packet=pts_time"));
            gaps.removeEmptyStrings();
            juce::Array<double> source;

            for (auto& t : gaps)
                source.add (t.getDoubleValue());

            source.sort();
            expect (source.size() > 3 && std::abs (source[2] - source[1] - 0.0604) < 0.002, "the test clip isn't variable rate");
            auto vfrInfo = info (vfr);
            auto out = project.getChildFile ("vfr proxy.mp4");
            auto result = makeProxy (vfr, vfrInfo, out, {});
            expect (result.wasOk(), result.getErrorMessage());

            auto times = juce::StringArray::fromLines (probe (out, "packet=pts_time"));
            times.removeEmptyStrings();
            juce::Array<double> sorted;

            for (auto& t : times)
                sorted.add (t.getDoubleValue());

            sorted.sort();
            expect (std::abs (sorted.size() - vfrInfo.duration * vfrInfo.fps) <= 1.0, juce::String (sorted.size()) + " frames");

            for (int i = 1; i < sorted.size(); ++i)
                expectWithinAbsoluteError (sorted[i] - sorted[i - 1], 1.0 / vfrInfo.fps, 0.002);
        }

        beginTest ("a sideways phone clip with a rotation flag comes out portrait");
        {
            auto rotated = sources.getChildFile ("rotated.mp4");
            // -display_rotation is ffmpeg 6 on; 4.4 (Ubuntu 22.04) takes the old rotate tag, which newer ones ignore.
            expect (make ({ "-display_rotation", "90", "-i", count.getFullPathName(), "-c", "copy", "-y", rotated.getFullPathName() })
                    || make ({ "-i", count.getFullPathName(), "-c", "copy", "-metadata:s:v:0", "rotate=90", "-y", rotated.getFullPathName() }));
            expectEquals (info (rotated).width, 240);
            auto out = project.getChildFile ("rotated proxy.mp4");
            auto result = makeProxy (rotated, info (rotated), out, {});
            expect (result.wasOk(), result.getErrorMessage());
            expectEquals (probe (out, "stream=width,height"), juce::String ("240,320"));

            FrameSource frames (out, 240);
            auto still = frames.stillAt (0.5);
            expectEquals (still.getHeight(), 240);
            expectEquals (still.getWidth(), 180);
        }

        beginTest ("HLG footage is converted to an ordinary proxy");
        {
            // Signal level 0.5 grey: writeHlgCube makes it 0.561 (143 of 255); without the conversion it would stay 128.
            auto hlg = sources.getChildFile ("hlg.mp4");
            expect (make ({ "-f", "lavfi", "-i", "color=c=0x808080:s=320x240:r=30:d=1", "-vf", "setparams=color_trc=arib-std-b67:color_primaries=bt2020:colorspace=bt2020nc",
                            "-c:v", "libx264", "-pix_fmt", "yuv420p10le", hlg.getFullPathName() }));
            auto hlgInfo = info (hlg);
            expectEquals (hlgInfo.transfer, juce::String ("arib-std-b67"));
            auto out = project.getChildFile ("hlg proxy.mp4");
            auto result = makeProxy (hlg, hlgInfo, out, {});
            expect (result.wasOk(), result.getErrorMessage());
            expectEquals (probe (out, "stream=pix_fmt,color_transfer,color_primaries"), juce::String ("yuv420p,bt709,bt709"));

            auto grey = FrameSource (out, 240).stillAt (0.5).getPixelAt (160, 120);
            expect (std::abs (grey.getRed() - 143) <= 4 && std::abs (grey.getGreen() - 143) <= 4 && std::abs (grey.getBlue() - 143) <= 4,
                    grey.toDisplayString (false));
        }

        beginTest ("a cancelled proxy leaves nothing behind");
        {
            auto out = project.getChildFile ("cancelled.mp4");
            auto before = project.getNumberOfChildFiles (juce::File::findFilesAndDirectories);
            auto result = makeProxy (count, info (count), out, [] (float) { return false; });
            expect (result.failed());
            expectEquals (project.getNumberOfChildFiles (juce::File::findFilesAndDirectories), before);
        }

        beginTest ("a job that ended is never signalled, and a killed job didn't finish well");
        {
            {
                FfmpegJob job;
                expect (job.start ({ "-v", "error", "-f", "lavfi", "-i", "color=s=16x16:d=0.1", "-f", "null", "-" }, false));
                expect (job.finishedOk());   // reaps it
                job.kill();
                expect (! job.wasKilled());
            }   // the destructor doesn't signal it either (it would kill again otherwise)

            {
                FfmpegJob job;
                expect (job.start ({ "-v", "error", "-re", "-f", "lavfi", "-i", "color=s=16x16:d=60", "-f", "null", "-" }, false));
                juce::Thread::sleep (100);
                job.kill();
                expect (job.wasKilled());
                expect (! job.finishedOk());
                job.kill();   // already reaped: nothing more is sent
            }
        }

        beginTest ("a still is the exact frame at that time");
        {
            FrameSource frames (countProxy, 240);
            auto still = frames.stillAt (1.0);
            expectEquals (still.getWidth(), 320);
            expectEquals (still.getHeight(), 240);
            expectEquals (counter (still), 24);
            expectEquals (counter (frames.stillAt (0.0)), 0);
            expectEquals (counter (frames.stillAt (1.52)), 36);
            expectEquals (counter (frames.stillAt (2.99)), 71);
            expectEquals (counter (frames.stillAt (1.0)), 24);
            expect (! frames.stillAt (10.0).isValid());
        }

        beginTest ("playing streams frames, never one later than asked");
        {
            FrameSource frames (countProxy, 240);
            expect (! frames.frameAt (1.0).isValid());
            frames.playFrom (0.5);
            juce::Image frame;

            for (int i = 0; i < 500 && ! frame.isValid(); ++i, juce::Thread::sleep (10))
                frame = frames.frameAt (1.0);

            expect (frame.isValid());
            auto n = counter (frame);
            expect (n >= 12 && n <= 24, juce::String (n));
            expect (! frames.frameAt (0.4).isValid());
        }

        beginTest ("stop kills the decoder");
        {
            FrameSource frames (countProxy, 240);
            frames.playFrom (0.0);

            for (int i = 0; i < 500 && ! frames.frameAt (0.0).isValid(); ++i)
                juce::Thread::sleep (10);

            expect (frames.frameAt (0.0).isValid());
            expect (frames.isDecoding());   // waiting with a full ring, not finished
            frames.stop();
            expect (! frames.isDecoding());
            expect (frames.frameAt (0.0).isValid());   // the last frames stay to show
        }
    }
};

static FrameSourceTests frameSourceTests;
}
