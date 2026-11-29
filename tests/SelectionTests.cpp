#include "TestHelpers.h"
#include "core/Selection.h"

namespace te = tracktion;

namespace ts
{
struct SelectionTests : juce::UnitTest
{
    SelectionTests() : juce::UnitTest ("Selection", "Tracksmith") {}

    struct Counter : juce::ChangeListener
    {
        int count = 0;
        void changeListenerCallback (juce::ChangeBroadcaster*) override { ++count; }
    };

    void runTest() override
    {
        auto clipId = te::EditItemID::fromRawID (42);

        beginTest ("selecting a clip selects its track");
        {
            Selection s;
            s.selectClip (clipId, 2);
            expectEquals (s.selectedTrack(), 2);
            expect (s.hasClip());
            expect (s.selectedClip() == clipId);
        }

        beginTest ("selecting a track clears the clip");
        {
            Selection s;
            s.selectClip (clipId, 2);
            s.selectTrack (1);
            expect (! s.hasClip());
            expectEquals (s.selectedTrack(), 1);
        }

        beginTest ("clear empties both");
        {
            Selection s;
            s.selectClip (clipId, 2);
            s.clear();
            expect (! s.hasClip());
            expect (! s.hasTrack());
            expectEquals (s.selectedTrack(), -1);
        }

        beginTest ("tracksChanged drops a track past the end");
        {
            Selection s;
            s.selectClip (clipId, 3);
            s.tracksChanged (2);
            expectEquals (s.selectedTrack(), -1);
            expect (! s.hasClip());

            s.selectTrack (1);
            s.tracksChanged (2);
            expectEquals (s.selectedTrack(), 1);
        }

        beginTest ("dragging across a recording selects part of it, until something else is selected");
        {
            Selection s;
            te::TimeRange part { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (2.0) };
            s.selectRange (clipId, 2, part);
            expect (s.hasRange() && s.selectedRange() == part);
            expect (s.selectedClip() == clipId && s.selectedTrack() == 2);

            s.selectClip (clipId, 2);
            expect (! s.hasRange(), "a plain click on the recording drops the part");

            s.selectRange (clipId, 2, part);
            s.selectTrack (1);
            expect (! s.hasRange());

            s.selectRange (clipId, 2, {});
            expect (! s.hasRange(), "an empty drag selects no part");
        }

        beginTest ("change messages are sent only for real changes");
        {
            Selection s;
            Counter c;
            s.addChangeListener (&c);
            s.selectTrack (1);
            s.dispatchPendingMessages();
            s.selectTrack (1);
            s.dispatchPendingMessages();
            s.selectClip (clipId, 1);
            s.dispatchPendingMessages();
            expectEquals (c.count, 2);
            s.removeChangeListener (&c);
        }
    }
};

static SelectionTests selectionTests;
}
