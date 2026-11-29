#pragma once

#include "AudioEngine.h"
#include "Jobs.h"
#include "Widgets.h"

namespace ts::mobile
{
/** What the screens ask of the app. */
struct Host
{
    virtual ~Host() = default;

    virtual AudioEngine& engine() = 0;
    virtual Song& song() = 0;
    /** Saves the song; with reload, the engine reads its audio and chains again (keeping the position). */
    virtual void songChanged (bool reload) = 0;

    /** Ends a running take and adds it to the song. Returns what to tell the singer, or empty if
        nothing was recording. */
    virtual juce::String finishTake() = 0;

    virtual void showHome() = 0;
    virtual void openSong (const juce::File& folder) = 0;
    virtual void newKaraoke() = 0;
    virtual void newStudio() = 0;

    /** Runs a job with the progress ring over the screen; done() gets its error (empty on success). */
    virtual void runJob (const juce::String& title, Job::Work, std::function<void (const juce::String&)> done) = 0;

    virtual void showSheet (const juce::String& title, std::unique_ptr<juce::Component>, float share = 0.78f) = 0;
    virtual void closeSheet() = 0;
    virtual void toast (const juce::String&) = 0;

    /** Asks for the microphone if needed and opens the audio device, then calls `then` if it's ready. */
    virtual void withMic (std::function<void()> then) = 0;
};

/** The first screen: Sing or Record, and every song on the phone. */
std::unique_ptr<juce::Component> makeHomeScreen (Host&);
/** The open song: lyrics or tracks, the transport and the record button. */
std::unique_ptr<juce::Component> makeSongScreen (Host&);

/** The mic, the music, the original singer and every take, with their levels and effects. */
std::unique_ptr<juce::Component> makeVoicesPanel (Host&);
/** A chain's effects (track -1 = the live voice), with presets and controls. */
std::unique_ptr<juce::Component> makeEffectsPanel (Host&, int track);
}
