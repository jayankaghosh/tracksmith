#include "TestHelpers.h"
#include "video/VideoController.h"

namespace te = tracktion;

namespace ts
{
/** What the Video window's controller does, without a window. */
struct VideoViewTests : juce::UnitTest
{
    VideoViewTests() : juce::UnitTest ("VideoView", "Tracksmith") {}

    juce::File ffmpeg;

    bool make (juce::StringArray args)
    {
        args.insert (0, ffmpeg.getFullPathName());
        args.insert (1, "-v");
        args.insert (2, "error");
        juce::ChildProcess p;
        return p.start (args) && p.waitForProcessToFinish (60000) && p.getExitCode() == 0;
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

    static te::WaveAudioClip* clipOf (const VideoController& c)
    {
        auto* s = c.songSession();
        auto* t = s != nullptr && s->numTracks() > 0 ? s->track (0) : nullptr;
        return t != nullptr && ! t->getClips().isEmpty() ? dynamic_cast<te::WaveAudioClip*> (t->getClips()[0]) : nullptr;
    }

    void expectClip (const VideoController& c, double start, double end, double offset, const juce::String& what)
    {
        auto* clip = clipOf (c);
        expect (clip != nullptr, what + ": no clip");

        if (clip == nullptr)
            return;

        auto pos = clip->getPosition();
        expectWithinAbsoluteError (pos.getStart().inSeconds(), start, 0.001, what + ": start");
        expectWithinAbsoluteError (pos.getEnd().inSeconds(), end, 0.001, what + ": end");
        expectWithinAbsoluteError (pos.getOffset().inSeconds(), offset, 0.001, what + ": offset");
    }

    /** ffmpeg processes this test program started that are still running. */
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

    void runTest() override
    {
        auto found = findFfmpeg();

        if (! found || ! findFfprobe())
        {
            logMessage ("ffmpeg isn't installed: the Video controller tests are skipped");
            return;
        }

        ffmpeg = *found;
        auto& engine = test::engine();
        ActiveSong active;
        auto dir = test::tempDir();
        auto library = dir.getChildFile ("Video library");
        auto photo = juce::File (TS_TEST_DATA_DIR).getChildFile ("face.jpg");

        auto bars = dir.getChildFile ("bars.mp4"), face = dir.getChildFile ("face clip.mp4"), longFace = dir.getChildFile ("long face.mp4");
        auto song = test::writeSineWav (dir.getChildFile ("song.wav"), 3.0, 330.0, 48000.0);
        beginTest ("test clips");
        expect (make ({ "-f", "lavfi", "-i", "testsrc2=size=640x360:rate=24", "-f", "lavfi", "-i", "sine=frequency=440",
                        "-t", "2", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", bars.getFullPathName() }));

        // The photo (its face at 394.7, 175.4) in a larger frame, so the face is small enough to zoom in on.
        for (auto [file, seconds] : { std::pair { face, "2" }, { longFace, "20" } })
            expect (make ({ "-loop", "1", "-i", photo.getFullPathName(), "-f", "lavfi", "-i", "sine=frequency=440",
                            "-t", seconds, "-r", "24", "-vf", "pad=1280:720:320:180", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", file.getFullPathName() }));

        {
            VideoController c (engine, active, library);

            beginTest ("importing a video and a song reads the video, starts lining up and the face pass, and saves the project");
            {
                expect (c.importVideo (bars, song).wasOk());
                expect (c.isOpen());
                expectEquals (c.project().info.width, 640);
                expectEquals (c.project().info.height, 360);
                expectWithinAbsoluteError (c.project().info.fps, 24.0, 0.01);
                expect (c.project().folder.isAChildOf (library));
                expect (c.project().song == song);
                expect (loadProject (c.project().folder).has_value(), "saved at once");
                expect (c.busy());
                expectEquals (c.status(), juce::String ("Lining up your song..."));
                expect (clipOf (c) != nullptr && clipOf (c)->getOriginalFile().isAChildOf (c.project().folder), "the song is copied into the project");

                expect (waitFor ([&] { return ! c.busy(); }, 120000), "the jobs finish");
                expect (c.proxyFile().existsAsFile(), "preview copy made");
                expect (! FaceFinder::available() || c.facesFile().existsAsFile(), "faces looked for");
            }

            beginTest ("changing the trim moves the song's clip, and the project saves a second later");
            {
                c.setSongOffset (0);
                c.setTrim (0.5, 1.5);
                expectClip (c, 0.5, 1.5, 0.5, "trimmed");
                expect (waitFor ([&] { auto p = loadProject (c.project().folder); return p && p->trimStart == 0.5 && p->trimEnd == 1.5; }, 3000));
            }

            beginTest ("fades longer than half the clip are clamped as setClipFades does");
            {
                c.setFades (5, 5);
                auto* clip = clipOf (c);
                expect (clip != nullptr);

                if (clip != nullptr)
                {
                    expectWithinAbsoluteError (clip->getFadeIn().inSeconds(), 0.5, 0.001);
                    expectWithinAbsoluteError (clip->getFadeOut().inSeconds(), 0.5, 0.001);
                    expectWithinAbsoluteError (c.project().effectiveFades().first, 0.5, 0.001);
                }

                c.setFades (0.2, 0.3);
                expectWithinAbsoluteError (clipOf (c)->getFadeIn().inSeconds(), 0.2, 0.001);
                expectWithinAbsoluteError (clipOf (c)->getFadeOut().inSeconds(), 0.3, 0.001);
            }

            beginTest ("song time 0 plays at the offset; a negative offset starts the clip at 0 with the song's start cut");
            {
                c.setTrim (0, -1);
                c.setSongOffset (-0.75);
                expectClip (c, 0, 2.0, 0.75, "negative offset");
                c.setSongOffset (0.5);
                expectClip (c, 0.5, 2.0, 0, "positive offset");
                expectEquals (c.project().songOffset, 0.5);
            }

            beginTest ("seeking moves the song to the same time");
            {
                c.seek (1.25);
                expectWithinAbsoluteError (c.position(), 1.25, 0.001);
            }
        }

        beginTest ("a project without a song plays the camera's sound, also when opened again");
        {
            VideoController c (engine, active, library);
            expect (c.importVideo (bars).wasOk());
            expect (waitFor ([&] { return ! c.busy(); }, 120000));
            expect (clipOf (c) != nullptr && clipOf (c)->getOriginalFile().getFileName() == "camera.wav");
            expectClip (c, 0, 2.0, 0, "camera sound");

            auto folder = c.project().folder;
            c.close();
            expect (! c.isOpen());
            expect (c.open (folder).wasOk());
            expect (clipOf (c) != nullptr && clipOf (c)->getOriginalFile().getFileName() == "camera.wav");
            expect (waitFor ([&] { return ! c.busy(); }, 120000));
        }

        {
            VideoController c (engine, active, library);
            expect (c.importVideo (face).wasOk());

            beginTest ("Vertical with no faces found yet centres the crop");
            {
                c.setShape (Shape::vertical);
                expect (! c.facesFound());
                auto r = c.cropAt (0.5);
                expectWithinAbsoluteError (r.x + r.w / 2, 640.0f, 0.5f);
                expectWithinAbsoluteError (r.w / r.h, 1080.0f / 1920.0f, 0.001f);
            }

            beginTest ("Keep original starts at 1.0x (the whole picture); Vertical at the default zoom");
            {
                c.setShape (Shape::landscape);
                expectEquals (c.project().framing, 0.0f);
                expectWithinAbsoluteError (c.zoom(), 1.0f, 0.001f);
                auto r = c.cropAt (0.5);
                expect (r.x == 0 && r.y == 0 && r.w == 1280 && r.h == 720);
                c.setShape (Shape::vertical);
                expectEquals (c.project().framing, 0.5f);
            }

            if (FaceFinder::available())
            {
                beginTest ("marking a face follows it again from the faces found, without another face pass");
                {
                    expect (waitFor ([&] { return ! c.busy(); }, 120000));
                    expect (c.facesFound());
                    expectWithinAbsoluteError (c.facePath().cx.front(), 714.7f, 32.0f);
                    auto cached = c.facesFile().getLastModificationTime();

                    c.markFace (1.0, 600, 330);
                    expect (! c.busy(), "no face pass");
                    expectEquals (c.project().face.time, 1.0);
                    expectWithinAbsoluteError (c.facePath().cx.front(), 714.7f, 32.0f);   // the only face, nearest the mark
                    expect (c.facesFile().getLastModificationTime() == cached);

                    auto before = c.zoom();
                    c.setFraming (1);
                    expect (c.zoom() > before, "closer");
                    expect (c.zoom() <= 2.001f);
                }
            }
        }

        if (FaceFinder::available())
        {
            beginTest ("closing during the face pass stops it: no ffmpeg is left running");
            {
                auto c = std::make_unique<VideoController> (engine, active, library);
                expect (c->importVideo (longFace).wasOk());
                expect (waitFor ([&] { return c->status().startsWith ("Finding your face"); }, 120000), c->status());
                expect (ffmpegChildren().isNotEmpty(), "the face pass runs ffmpeg");

                auto started = juce::Time::getMillisecondCounter();
                c = nullptr;
                expect (juce::Time::getMillisecondCounter() - started < 5000, "closes promptly");
                expectEquals (ffmpegChildren(), juce::String());
            }
        }
    }
};

static VideoViewTests videoViewTests;
}
