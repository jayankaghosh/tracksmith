#include "TestHelpers.h"
#include "video/VideoProject.h"

namespace ts
{
struct VideoProjectTests : juce::UnitTest
{
    VideoProjectTests() : juce::UnitTest ("VideoProject", "Tracksmith") {}

    static VideoProject sample (const juce::File& folder)
    {
        VideoProject p;
        p.folder = folder;
        p.video = folder.getSiblingFile ("clip.mov");
        p.song = folder.getSiblingFile ("song.wav");
        p.info = { 1080, 1920, 29.97, 61.5, true, "arib-std-b67" };
        p.songOffset = -2.48;
        p.trimStart = 3.0;
        p.trimEnd = 40.0;
        p.fadeIn = 0.5;
        p.fadeOut = 1.5;
        p.orientation = Orientation::portrait;
        p.format = "instagram";
        p.framing = 0.8f;
        p.face = { 12.5, 540.0f, 700.0f };
        p.look = { "Custom", 0.1f, -0.2f, 0.3f, -0.4f, 0.5f, -0.6f, 0.7f, -0.8f };
        return p;
    }

    void expectSame (const VideoProject& a, const VideoProject& b)
    {
        expect (a.video == b.video);
        expect (a.song == b.song);
        expectEquals (a.info.width, b.info.width);
        expectEquals (a.info.height, b.info.height);
        expectEquals (a.info.fps, b.info.fps);
        expectEquals (a.info.duration, b.info.duration);
        expect (a.info.hasAudio == b.info.hasAudio);
        expectEquals (a.info.transfer, b.info.transfer);
        expectEquals (a.songOffset, b.songOffset);
        expectEquals (a.trimStart, b.trimStart);
        expectEquals (a.trimEnd, b.trimEnd);
        expectEquals (a.fadeIn, b.fadeIn);
        expectEquals (a.fadeOut, b.fadeOut);
        expect (a.orientation == b.orientation);
        expectEquals (a.format, b.format);
        expectEquals (a.framing, b.framing);
        expectEquals (a.face.time, b.face.time);
        expectEquals (a.face.x, b.face.x);
        expectEquals (a.face.y, b.face.y);
        expectEquals (a.look.preset, b.look.preset);
        expectEquals (a.look.brightness, b.look.brightness);
        expectEquals (a.look.contrast, b.look.contrast);
        expectEquals (a.look.highlights, b.look.highlights);
        expectEquals (a.look.shadows, b.look.shadows);
        expectEquals (a.look.saturation, b.look.saturation);
        expectEquals (a.look.warmth, b.look.warmth);
        expectEquals (a.look.vignette, b.look.vignette);
        expectEquals (a.look.tint, b.look.tint);
    }

    void runTest() override
    {
        auto library = test::tempDir().getChildFile ("VideoLibrary");
        library.createDirectory();

        beginTest ("every field survives toVar and fromVar");
        {
            auto p = sample (library.getChildFile ("A"));
            auto back = VideoProject::fromVar (p.toVar(), p.folder);
            expect (back.has_value());
            if (back) expectSame (p, *back);
        }

        beginTest ("saved to video.json and loaded back");
        {
            auto p = sample (library.getChildFile ("Saved"));
            expect (saveProject (p).wasOk());
            expect (p.folder.getChildFile ("video.json").existsAsFile());
            auto back = loadProject (p.folder);
            expect (back.has_value());
            if (back) expectSame (p, *back);
        }

        beginTest ("a project without the newer fields gets the defaults");
        {
            auto v = juce::JSON::parse (R"({"video":"/a/b.mov","trimStart":1.5})");
            auto p = VideoProject::fromVar (v, library);
            expect (p.has_value());
            if (p)
            {
                expectEquals (p->trimStart, 1.5);
                expectEquals (p->trimEnd, -1.0);
                expectEquals (p->fadeIn, 1.0);
                expectEquals (p->fadeOut, 2.0);
                expect (p->orientation == Orientation::landscape);
                expectEquals (p->format, juce::String ("youtube"));
                expectEquals (p->framing, 0.0f);
                expectEquals (p->face.time, -1.0);
                expectEquals (p->look.preset, juce::String ("Studio"));
                expectEquals (p->look.vignette, 0.0f);
                expectEquals (p->look.tint, 0.0f);
            }
        }

        beginTest ("older projects: vertical is Portrait Reels 9:16, landscape is Landscape YouTube 16:9, none goes by the source");
        {
            auto load = [&] (const char* json) { return *VideoProject::fromVar (juce::JSON::parse (json), library); };
            auto v = load (R"({"shape":"vertical","info":{"width":1920,"height":1080}})");
            expect (v.orientation == Orientation::portrait);
            expectEquals (v.outputFormat().name, juce::String ("Reels / Shorts / TikTok 9:16"));
            auto l = load (R"({"shape":"landscape","info":{"width":1080,"height":1920}})");
            expect (l.orientation == Orientation::landscape);
            expectEquals (l.outputFormat().name, juce::String ("YouTube 16:9"));
            auto portrait = load (R"({"info":{"width":1080,"height":1920}})");
            expect (portrait.orientation == Orientation::portrait);
            expectEquals (portrait.format, juce::String ("reels"));
            auto landscape = load (R"({"info":{"width":1920,"height":1080}})");
            expect (landscape.orientation == Orientation::landscape);
            expectEquals (landscape.format, juce::String ("youtube"));
        }

        beginTest ("each orientation's formats, the default first; YouTube 4K only when a 16:9 crop of the source is 2160 tall");
        {
            auto names = [] (Orientation o, int height)
            {
                juce::StringArray s;
                VideoInfo info;
                info.width = height * 16 / 9;
                info.height = height;
                for (auto& f : formatsFor (o, info))
                    s.add (f.name + " " + juce::String (f.width) + "x" + juce::String (f.height));
                return s.joinIntoString (", ");
            };
            expectEquals (names (Orientation::landscape, 1080),
                          juce::String ("YouTube 16:9 1920x1080, Cinematic 2.39:1 1920x804, Square 1:1 1080x1080"));
            expectEquals (names (Orientation::landscape, 2160),
                          juce::String ("YouTube 16:9 1920x1080, YouTube 4K 16:9 3840x2160, Cinematic 2.39:1 1920x804, Square 1:1 1080x1080"));
            expectEquals (names (Orientation::portrait, 2160),
                          juce::String ("Reels / Shorts / TikTok 9:16 1080x1920, Instagram post 4:5 1080x1350, Square 1:1 1080x1080"));

            VideoProject p;
            p.info = { 1920, 1080, 25, 10, false, {} };
            p.format = "youtube4k";
            expectEquals (p.outputFormat().id, juce::String ("youtube"), "4K isn't offered for a 1080p source");
            p.info.width = 3840; p.info.height = 2160;
            expectEquals (p.outputFormat().width, 3840);
            p.info.width = 2160; p.info.height = 3840;   // a portrait 4K phone video: its 16:9 crop is 1215 tall
            expectEquals (p.outputFormat().id, juce::String ("youtube"), "4K only when the 16:9 crop is 4K tall");
        }

        beginTest ("corrupt or missing JSON gives nothing");
        {
            auto folder = library.getChildFile ("Corrupt");
            folder.createDirectory();
            expect (! loadProject (folder).has_value());
            folder.getChildFile ("video.json").replaceWithText ("{ not json");
            expect (! loadProject (folder).has_value());
            folder.getChildFile ("video.json").replaceWithText ("[1,2]");
            expect (! loadProject (folder).has_value());
        }

        beginTest ("trimmed length runs to the end of the video unless the end is set");
        {
            VideoProject p;
            p.info.duration = 60.0;
            p.trimStart = 10.0;
            expectEquals (p.trimmedLength(), 50.0);
            p.trimEnd = 25.0;
            expectEquals (p.trimmedLength(), 15.0);
            p.trimEnd = 5.0;
            expectEquals (p.trimmedLength(), 0.0);
        }

        beginTest ("fades are stored as set and applied at no more than half the clip each");
        {
            VideoProject p;
            p.info.duration = 10.0;
            p.fadeIn = 4.0;
            p.fadeOut = 9.0;
            auto back = VideoProject::fromVar (p.toVar(), p.folder);
            expectEquals (back->fadeIn, 4.0);
            expectEquals (back->fadeOut, 9.0);
            auto f = p.effectiveFades();
            expectEquals (f.first, 4.0);
            expectEquals (f.second, 5.0);
            p.fadeIn = -1.0;
            expectEquals (p.effectiveFades().first, 0.0);
        }

        beginTest ("a new project folder never reuses a name");
        {
            auto a = newProjectFolder ("Reel", library);
            a.createDirectory();
            auto b = newProjectFolder ("Reel", library);
            b.createDirectory();
            expectEquals (a.getFileName(), juce::String ("Reel"));
            expectEquals (b.getFileName(), juce::String ("Reel 2"));
            expectEquals (newProjectFolder ("Reel", library).getFileName(), juce::String ("Reel 3"));
        }

        beginTest ("recent projects are the folders with a video.json, newest first");
        {
            auto root = test::tempDir().getChildFile ("Recent");
            auto make = [&] (const juce::String& name, int hoursAgo)
            {
                auto f = root.getChildFile (name);
                f.createDirectory();
                auto json = f.getChildFile ("video.json");
                json.replaceWithText ("{}");
                json.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::hours (hoursAgo));
            };
            make ("Old", 30);
            make ("New", 1);
            root.getChildFile ("Empty").createDirectory();
            make ("Mid", 5);

            auto list = recentProjects (2, root);
            expectEquals (list.size(), 2);
            expectEquals (list[0].getFileName(), juce::String ("New"));
            expectEquals (list[1].getFileName(), juce::String ("Mid"));
            expectEquals (recentProjects (10, root).size(), 3);
        }
    }
};

static VideoProjectTests videoProjectTests;
}
