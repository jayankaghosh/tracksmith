#include "TestHelpers.h"
#include "core/ProjectFolder.h"

namespace ts
{
struct ProjectFolderTests : juce::UnitTest
{
    ProjectFolderTests() : juce::UnitTest ("ProjectFolder", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("create makes folder layout");
        {
            auto tmp = test::tempDir();
            ProjectFolder f;
            expect (ProjectFolder::create (tmp, "My Song", f).wasOk());
            expectEquals (f.root.getFileName(), juce::String ("My Song.tracksmith"));
            expect (f.audioDir().isDirectory());
            expectEquals (f.editFile().getFileName(), juce::String ("Song.tracksmithedit"));
        }

        beginTest ("create refuses existing");
        {
            auto tmp = test::tempDir();
            ProjectFolder f, g;
            expect (ProjectFolder::create (tmp, "My Song", f).wasOk());
            expect (ProjectFolder::create (tmp, "My Song", g).failed());
        }

        beginTest ("unicode names survive");
        {
            auto tmp = test::tempDir();
            ProjectFolder f, g;
            auto name = juce::String (juce::CharPointer_UTF8 ("Ma\xc3\xb1" "ana \xf0\x9f\x8e\xb8"));
            expect (ProjectFolder::create (tmp, name, f).wasOk());
            expect (ProjectFolder::open (f.root, g).wasOk());
            expectEquals (g.root.getFileName(), name + ".tracksmith");
        }

        beginTest ("sanitiseName strips path chars");
        expectEquals (ProjectFolder::sanitiseName ("a/b:c"), juce::String ("a-b-c"));
        expectEquals (ProjectFolder::sanitiseName ("  "), juce::String ("Untitled"));
        expectEquals (ProjectFolder::sanitiseName ("  Riff 1 "), juce::String ("Riff 1"));

        beginTest ("firstFreeName adds a number when taken");
        {
            auto tmp = test::tempDir();
            expectEquals (ProjectFolder::firstFreeName (tmp, "Untitled"), juce::String ("Untitled"));
            ProjectFolder f;
            ProjectFolder::create (tmp, "Untitled", f);
            expectEquals (ProjectFolder::firstFreeName (tmp, "Untitled"), juce::String ("Untitled 1"));
            ProjectFolder::create (tmp, "Untitled 1", f);
            expectEquals (ProjectFolder::firstFreeName (tmp, "Untitled"), juce::String ("Untitled 2"));
        }

        beginTest ("a song opens from the file inside it too");
        {
            auto tmp = test::tempDir();
            ProjectFolder f, g;
            expect (ProjectFolder::create (tmp, "Inside", f).wasOk());
            f.editFile().replaceWithText ("x");
            expect (ProjectFolder::open (f.editFile(), g).wasOk());
            expect (g.root == f.root);
            expect (ProjectFolder::open (f.audioDir(), g).failed(), "the Audio folder alone isn't a song");
        }

        beginTest ("song paths are found in what macOS passes when a song is double-clicked");
        {
            auto tmp = test::tempDir();
            ProjectFolder f;
            expect (ProjectFolder::create (tmp, "Two Words", f).wasOk());
            auto found = ProjectFolder::songsIn ("\"" + f.root.getFullPathName() + "\" \"/nowhere/else.txt\"");
            expectEquals (found.size(), 1);
            expect (found.getFirst() == f.root);
            expect (ProjectFolder::songsIn ({}).isEmpty());
        }

        beginTest ("new songs are untitled until they get a name");
        {
            auto tmp = test::tempDir();
            ProjectFolder f;
            for (auto name : { "Untitled", "Untitled 1", "Untitled 12" })
            {
                expect (ProjectFolder::create (tmp, name, f).wasOk());
                expect (f.isUntitled(), name);
            }

            for (auto name : { "Untitled Love", "My Untitled", "Still Loving You" })
            {
                expect (ProjectFolder::create (tmp, name, f).wasOk());
                expect (! f.isUntitled(), name);
            }
        }

        beginTest ("rename keeps everything in the song and refuses a name that's taken");
        {
            auto tmp = test::tempDir();
            ProjectFolder f, other, renamed;
            expect (ProjectFolder::create (tmp, "Untitled", f).wasOk());
            f.editFile().replaceWithText ("song");
            f.audioDir().getChildFile ("take.wav").replaceWithText ("audio");
            expect (ProjectFolder::create (tmp, "Taken", other).wasOk());

            expect (ProjectFolder::rename (f, "Taken", renamed).failed());
            expect (ProjectFolder::rename (f, "  ", renamed).failed());
            expect (f.root.isDirectory(), "a refused rename leaves the song alone");

            expect (ProjectFolder::rename (f, "Still: Loving You", renamed).wasOk());
            expectEquals (renamed.name(), juce::String ("Still- Loving You"));
            expect (! f.root.exists());
            expectEquals (renamed.editFile().loadFileAsString(), juce::String ("song"));
            expectEquals (renamed.audioDir().getChildFile ("take.wav").loadFileAsString(), juce::String ("audio"));

            ProjectFolder recased;
            expect (ProjectFolder::rename (renamed, "still- loving you", recased).wasOk(), "changing only capitals works");
            juce::StringArray onDisk;
            for (auto& d : recased.root.getParentDirectory().findChildFiles (juce::File::findDirectories, false, "*.tracksmith"))
                onDisk.add (d.getFileName());
            expect (onDisk.contains ("still- loving you.tracksmith", false), onDisk.joinIntoString (", "));
            expect (ProjectFolder::rename (recased, "Still- Loving You", renamed).wasOk());

            ProjectFolder same;
            expect (ProjectFolder::rename (renamed, "Still- Loving You", same).wasOk(), "the same name is fine");
            expect (same.root == renamed.root);
        }

        beginTest ("save as copies the whole song, or moves it, to a new place");
        {
            auto tmp = test::tempDir();
            ProjectFolder f, copy, moved;
            expect (ProjectFolder::create (tmp, "Song A", f).wasOk());
            f.editFile().replaceWithText ("song");
            f.audioDir().getChildFile ("take.wav").replaceWithText ("audio");

            auto elsewhere = tmp.getChildFile ("Elsewhere");
            elsewhere.createDirectory();

            // The extension is added when the name doesn't have it.
            expect (ProjectFolder::copyTo (f, elsewhere.getChildFile ("Song B"), copy).wasOk());
            expectEquals (copy.root.getFileName(), juce::String ("Song B.tracksmith"));
            expect (f.editFile().existsAsFile(), "copying leaves the original");
            expectEquals (copy.audioDir().getChildFile ("take.wav").loadFileAsString(), juce::String ("audio"));
            expect (ProjectFolder::copyTo (f, copy.root, copy).failed(), "never over an existing song");

            expect (ProjectFolder::moveTo (f, elsewhere.getChildFile ("Song C.tracksmith"), moved).wasOk());
            expect (! f.root.exists());
            expectEquals (moved.editFile().loadFileAsString(), juce::String ("song"));
        }

        beginTest ("open rejects non-project");
        {
            auto tmp = test::tempDir();
            ProjectFolder g;
            expect (ProjectFolder::open (tmp.getChildFile ("nope"), g).failed());
            expect (ProjectFolder::open (tmp, g).failed());
        }
    }
};

static ProjectFolderTests projectFolderTests;
}
