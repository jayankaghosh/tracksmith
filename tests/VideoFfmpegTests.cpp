#include "TestHelpers.h"
#include "video/Ffmpeg.h"

namespace ts
{
struct VideoFfmpegTests : juce::UnitTest
{
    VideoFfmpegTests() : juce::UnitTest ("VideoFfmpeg", "Tracksmith") {}

    static juce::var json (const juce::String& text) { return juce::JSON::parse (text); }

    static juce::String probe (const juce::String& video, const juce::String& audio, const juce::String& format = R"({"duration":"10.0"})")
    {
        return R"({"streams":[)" + video + (audio.isEmpty() ? "" : "," + audio) + R"(],"format":)" + format + "}";
    }

    static constexpr const char* h264 = R"({"index":0,"codec_name":"h264","codec_type":"video","width":3840,"height":2160,
        "color_transfer":"bt709","r_frame_rate":"24/1","avg_frame_rate":"24/1","duration":"214.125000"})";
    static constexpr const char* aac = R"({"index":1,"codec_name":"aac","codec_type":"audio","sample_rate":"48000","channels":2})";

    void runTest() override
    {
        beginTest ("a 4K 24 fps H.264 export is read with its length, rate and sound");
        {
            auto info = parseProbe (json (probe (h264, aac, R"({"duration":"214.150000"})")));
            expectEquals (info.width, 3840);
            expectEquals (info.height, 2160);
            expectWithinAbsoluteError (info.fps, 24.0, 0.001);
            expectWithinAbsoluteError (info.duration, 214.125, 0.001);
            expect (info.hasAudio);
            expectEquals (info.transfer, juce::String ("bt709"));
        }

        beginTest ("an iPhone HEVC with a rotation flag is shown turned upright");
        {
            auto sideData = R"({"codec_type":"video","width":1920,"height":1080,"avg_frame_rate":"30/1",
                "side_data_list":[{"side_data_type":"Display Matrix","rotation":-90}]})";
            auto info = parseProbe (json (probe (sideData, aac)));
            expectEquals (info.width, 1080);
            expectEquals (info.height, 1920);

            auto tag = R"({"codec_type":"video","width":1920,"height":1080,"avg_frame_rate":"30/1","tags":{"rotate":"90"}})";
            info = parseProbe (json (probe (tag, aac)));
            expectEquals (info.width, 1080);
            expectEquals (info.height, 1920);

            auto upside = R"({"codec_type":"video","width":1920,"height":1080,"avg_frame_rate":"30/1",
                "side_data_list":[{"rotation":180}]})";
            info = parseProbe (json (probe (upside, aac)));
            expectEquals (info.width, 1920);
            expectEquals (info.height, 1080);
        }

        beginTest ("HLG footage says so");
        {
            auto hlg = R"({"codec_type":"video","width":1080,"height":1920,"avg_frame_rate":"30/1","color_transfer":"arib-std-b67"})";
            expectEquals (parseProbe (json (probe (hlg, aac))).transfer, juce::String ("arib-std-b67"));
        }

        beginTest ("a video without sound has none");
        expect (! parseProbe (json (probe (h264, {}))).hasAudio);

        beginTest ("a fractional frame rate is divided out, and a missing one falls back to the nominal rate");
        {
            auto ntsc = R"({"codec_type":"video","width":1280,"height":720,"avg_frame_rate":"30000/1001"})";
            expectWithinAbsoluteError (parseProbe (json (probe (ntsc, aac))).fps, 29.97, 0.001);

            auto vfr = R"({"codec_type":"video","width":1280,"height":720,"avg_frame_rate":"0/0","r_frame_rate":"25/1"})";
            expectWithinAbsoluteError (parseProbe (json (probe (vfr, aac))).fps, 25.0, 0.001);
        }

        beginTest ("a video with no usable frame rate reads as 0 fps, which probeVideo refuses");
        {
            auto none = R"({"codec_type":"video","width":1280,"height":720,"avg_frame_rate":"0/0","r_frame_rate":"0/0"})";
            expectEquals (parseProbe (json (probe (none, aac))).fps, 0.0);
            expectEquals (parseProbe (json (probe (R"({"codec_type":"video","width":1280,"height":720})", aac))).fps, 0.0);
        }

        beginTest ("the length falls back to the container's when the picture has none");
        {
            auto v = R"({"codec_type":"video","width":1280,"height":720,"avg_frame_rate":"25/1"})";
            expectWithinAbsoluteError (parseProbe (json (probe (v, aac, R"({"duration":"12.5"})"))).duration, 12.5, 0.001);
        }

        beginTest ("something with no picture reads as width 0");
        expectEquals (parseProbe (json (probe (aac, {}))).width, 0);

        beginTest ("progress lines give seconds, other lines nothing");
        {
            expectEquals (*FfmpegJob::progressSeconds ("out_time_us=2500000"), 2.5);
            expect (! FfmpegJob::progressSeconds ("frame=12").has_value());
            expect (! FfmpegJob::progressSeconds ("out_time=00:00:02.500000").has_value());
            expect (! FfmpegJob::progressSeconds ("out_time_us=N/A").has_value());
        }

        beginTest ("a path is escaped for a filtergraph");
        {
            expectEquals (filterPath (juce::File ("/tmp/Sweet child's [test], a;b/look.cube")),
                          juce::String (R"(/tmp/Sweet\ child\\\'s\ \[test\]\,\ a\;b/look.cube)"));
           #if JUCE_WINDOWS
            expectEquals (filterPath (juce::File ("C:\\Users\\x\\look.cube")), juce::String (R"(C\\:/Users/x/look.cube)"));
           #endif
        }

        auto ffmpeg = findFfmpeg();
        auto ffprobe = findFfprobe();

        if (! ffmpeg || ! ffprobe)
        {
            logMessage ("ffmpeg isn't installed: the live tests are skipped");
            return;
        }

        beginTest ("ffmpeg accepts an escaped path in a lut3d filter");
        {
            auto dir = test::tempDir().getChildFile ("Sweet child's [test], a;b");
            dir.createDirectory();
            auto cube = dir.getChildFile ("look.cube");
            cube.replaceWithText ("LUT_3D_SIZE 2\n0 0 0\n1 0 0\n0 1 0\n1 1 0\n0 0 1\n1 0 1\n0 1 1\n1 1 1\n");

            FfmpegJob job;
            expect (job.start ({ "-v", "error", "-f", "lavfi", "-i", "color=c=gray:s=64x64:d=0.1", "-vf",
                                 "lut3d=file=" + filterPath (cube), "-f", "null", "-" }, false));
            juce::String output;
            char buffer[512];

            while (auto n = job.readSome (buffer, sizeof (buffer) - 1))
            {
                if (n <= 0) break;
                output << juce::String::fromUTF8 (buffer, n);
            }

            expectEquals (output.trim(), juce::String());
        }

        beginTest ("a real clip is probed");
        {
            auto clip = test::tempDir().getChildFile ("clip.mp4");
            juce::ChildProcess make;
            expect (make.start (juce::StringArray { ffmpeg->getFullPathName(), "-v", "error", "-f", "lavfi", "-i", "testsrc2=size=640x360:rate=24",
                                                    "-f", "lavfi", "-i", "sine", "-t", "2", "-pix_fmt", "yuv420p", "-c:a", "aac", clip.getFullPathName() }));
            make.waitForProcessToFinish (60000);
            expect (clip.existsAsFile());

            juce::String error;
            auto info = probeVideo (clip, error);
            expect (info.has_value(), error);

            if (info)
            {
                expectEquals (info->width, 640);
                expectEquals (info->height, 360);
                expectWithinAbsoluteError (info->fps, 24.0, 0.01);
                expectWithinAbsoluteError (info->duration, 2.0, 0.1);
                expect (info->hasAudio);
            }

            expect (! probeVideo (test::tempDir().getChildFile ("none.mp4"), error).has_value());
            expect (error.isNotEmpty());
        }
    }
};

static VideoFfmpegTests videoFfmpegTests;
}
