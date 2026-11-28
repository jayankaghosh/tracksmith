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
            expectEquals (ProjectFolder::firstFreeName (tmp, "Untitled"), juce::String ("Untitled 2"));
            ProjectFolder::create (tmp, "Untitled 2", f);
            expectEquals (ProjectFolder::firstFreeName (tmp, "Untitled"), juce::String ("Untitled 3"));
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
