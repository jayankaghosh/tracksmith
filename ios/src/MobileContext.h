#pragma once

#include "AudioSessionIOS.h"
#include "core/EngineSetup.h"
#include "core/Session.h"
#include "karaoke/Lyrics.h"
#include "karaoke/VocalMatch.h"

namespace ts::ios
{
/** What both screens share: the engine, the phone's audio session, settings, and a line of news at the
    bottom of the screen. */
struct MobileContext
{
    te::Engine& engine;
    AudioSession& audio;
    juce::ApplicationProperties& properties;

    /** Shows a short message over the screen for a few seconds. */
    std::function<void (const juce::String&)> toast;
    /** Shows a full-screen sheet over everything (effects, lists); null closes it. */
    std::function<void (std::unique_ptr<juce::Component>)> showSheet;

    /** Everything the app keeps lives in its Documents folder, which the Files app shows ("On My iPhone >
        Tracksmith"), so songs and exports can be copied off the phone. */
    static juce::File documents()   { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory); }
    static juce::File karaokeDir()  { return documents().getChildFile ("Karaoke"); }
    static juce::File songsDir()    { return documents().getChildFile ("Songs"); }
    static juce::File exportsDir()  { return documents().getChildFile ("Exports"); }
};

/** Work off the message thread (the vocal remover, lyrics, matching, export) with progress and a way to stop it. */
struct Job
{
    std::atomic<float> progress { 0.0f };
    std::atomic<bool> cancelled { false }, done { false };
    juce::String error, note;
    std::vector<LyricLine> lines;   // lyrics found or heard
    VocalSettings match;            // Sound like the record

    /** Runs `work` on its own thread below the audio engine, then `then` on the message thread. */
    static std::shared_ptr<Job> run (std::function<void (Job&)> work, std::function<void (Job&)> then);
};

/** "Microphone" for a screen's menu: Automatic, the iPhone or headset mic, the Bluetooth headphones' mic.
    Choosing one tells the user what it means (Bluetooth mics are telephone quality). */
juce::PopupMenu microphoneMenu (MobileContext&, bool recording);

/** Gives every armed track the phone's current mic when the one it had is gone (a route change renames it). */
void followMicrophone (Session&);

/** The song a screen has open: only one at a time uses the audio, so leaving a screen hands it over. */
void handOver (Session* leaving, Session* arriving);
}
