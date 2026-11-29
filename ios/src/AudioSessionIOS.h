#pragma once

#include <JuceHeader.h>

namespace ts::ios
{
/** What the phone's audio is going through right now. */
struct Route
{
    juce::String outputName, inputName;
    bool bluetooth = false;        // output on Bluetooth (A2DP/LE): fine for listening, too late to sing in time to
    bool headphones = false;       // wired, USB or Bluetooth: the speaker won't leak into the mic
    bool builtInSpeaker = false;
    double outputLatencyMs = 0.0, inputLatencyMs = 0.0, bufferMs = 0.0;
    double sampleRate = 0.0;
};

/** The phone's audio session, set up for recording with the least delay: play-and-record, a short IO
    buffer, the built-in or headset mic (never the Bluetooth hands-free mic, which is 16 kHz telephone sound),
    and word of every route change and interruption (a call, Siri, an alarm). JUCE opens the audio unit;
    this keeps the session the way a recording app needs it. */
class AudioSession
{
public:
    AudioSession();
    ~AudioSession();

    /** Call once the audio device is open (JUCE sets the category as it opens). */
    void applyRecordingSettings();

    Route currentRoute() const;

    /** A call or another app took the audio (began = true), or gave it back. Message thread. */
    std::function<void (bool began)> onInterruption;
    /** Headphones went in or out, Bluetooth connected... Message thread, after the session settled. */
    std::function<void (const Route&)> onRouteChanged;
    /** The audio services restarted (rare): everything must be opened again. Message thread. */
    std::function<void()> onMediaServicesReset;

    struct Impl;

private:
    std::unique_ptr<Impl> impl;
};
}
