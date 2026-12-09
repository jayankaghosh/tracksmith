#include "TestHelpers.h"
#include "core/ActiveSong.h"
#include "core/Session.h"
#include <tracktion_engine/testing/tracktion_EnginePlayer.h>

namespace te = tracktion;

namespace ts
{
/** Several songs can be open in their own windows, but only one uses the audio interface at a time. */
struct ActiveSongTests : juce::UnitTest
{
    ActiveSongTests() : juce::UnitTest ("ActiveSong", "Tracksmith") {}

    static std::unique_ptr<Session> song (const juce::String& name)
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), name, f);
        return Session::open (test::engine(), f);
    }

    static void pump (int ms = 100) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    void runTest() override
    {
        auto& engine = test::engine();
        te::test_utilities::EnginePlayer player (engine, { .sampleRate = 48000.0, .blockSize = 256,
                                                           .inputChannels = 2, .outputChannels = 2,
                                                           .inputNames = {}, .outputNames = {} });

        beginTest ("the song in front is the live one; a song in the background lets go of the interface");
        {
            auto a = song ("A"), b = song ("B");
            ActiveSong active;
            active.focus (*a);
            expect (active.current() == a.get());
            expect (a->isLive());

            active.focus (*b);
            expect (active.current() == b.get());
            expect (b->isLive() && ! a->isLive());
            expect (a->edit().getCurrentPlaybackContext() == nullptr, "the background song isn't processing audio");
        }

        beginTest ("pressing play in another song stops the one playing");
        {
            auto a = song ("A"), b = song ("B");
            ActiveSong active;
            a->canStart = [&] { return active.requestStart (*a); };
            b->canStart = [&] { return active.requestStart (*b); };

            active.focus (*a);
            a->play();
            expect (a->isPlaying());

            // Looking at B while A plays leaves A playing.
            active.focus (*b);
            expect (a->isPlaying() && active.current() == a.get());
            expect (! b->isLive());

            b->play();
            expect (b->isPlaying());
            expect (! a->isPlaying(), "only one song plays at a time");
            expect (active.current() == b.get());
            b->stop();
        }

        beginTest ("while one song records, no other song can start");
        {
            auto a = song ("A"), b = song ("B");
            ActiveSong active;
            a->canStart = [&] { return active.requestStart (*a); };
            b->canStart = [&] { return active.requestStart (*b); };

            active.focus (*a);
            a->addTrack ("Vocal");
            a->setTrackInput (0, a->availableInputs()[0]);
            a->setArmed (0, true);
            a->toggleRecord();
            expect (a->isRecording());

            active.focus (*b);
            b->play();
            expect (! b->isPlaying(), "B waits");
            expect (a->isRecording(), "the take goes on");

            a->toggleRecord();
            for (int i = 0; i < 20 && a->isRecording(); ++i)
                pump (20);
        }

        beginTest ("when the background song stops, the song in front takes over");
        {
            auto a = song ("A"), b = song ("B");
            ActiveSong active;
            active.focus (*a);
            a->play();
            active.focus (*b);
            expect (active.current() == a.get());

            a->stop();
            active.update();
            expect (active.current() == b.get());
            expect (b->isLive() && ! a->isLive());
        }

        beginTest ("handing the interface between songs doesn't count as changing them");
        {
            auto a = song ("A"), b = song ("B");
            ActiveSong active;
            a->setLiveMonitoring (true);
            active.focus (*a);
            active.focus (*b);
            active.focus (*a);
            pump();
            expect (! a->hasUnsavedChanges() && ! b->hasUnsavedChanges());

            // The window reads the master meter of a brand-new song as soon as it shows it.
            a->masterMeter();
            expect (! a->hasUnsavedChanges(), "showing the master meter isn't a change");
        }

        beginTest ("opening another song, or the interface changing, never switches off the live song's Hear yourself");
        {
            auto monitoring = [&]
            {
                juce::StringArray modes;
                for (auto* d : engine.getDeviceManager().getWaveInputDevices())
                    modes.add (d->getMonitorMode() == te::InputDevice::MonitorMode::off ? "off" : "on");
                return modes.joinIntoString (",");
            };

            auto karaoke = song ("Karaoke");
            ActiveSong active;
            active.focus (*karaoke);
            karaoke->setLiveMonitoring (true);
            auto heard = monitoring();
            expect (heard.contains ("on") && ! heard.contains ("off"));

            // Another song opens (Studio, or the next karaoke song) without being in front yet.
            auto other = song ("Other");
            pump();
            expectEquals (monitoring(), heard, "a new song leaves the live song's monitoring alone");

            other->setLive (false);
            engine.getDeviceManager().sendSynchronousChangeMessage();   // the interface changed
            pump();
            expectEquals (monitoring(), heard, "a song in the background doesn't reset monitoring when the interface changes");
            expect (karaoke->liveMonitoring());
        }

        beginTest ("closing a song forgets it");
        {
            auto a = song ("A"), b = song ("B");
            ActiveSong active;
            active.focus (*a);
            active.focus (*b);
            active.forget (*b);
            expect (active.current() == nullptr);
            b = nullptr;
            active.update();   // nothing dangling
            active.focus (*a);
            expect (a->isLive());
        }
    }
};

static ActiveSongTests activeSongTests;
}
