#pragma once

#include <JuceHeader.h>

namespace ts::ios
{
/** What the phone's audio is going through right now. */
struct Route
{
    juce::String outputName, inputName;
    bool bluetooth = false;        // output on Bluetooth (A2DP/LE): fine for listening, too late to sing in time to
    bool bluetoothMic = false;     // input on the Bluetooth hands-free mic: telephone quality
    bool headphones = false;       // wired, USB or Bluetooth: the speaker won't leak into the mic
    bool builtInSpeaker = false;
    double outputLatencyMs = 0.0, inputLatencyMs = 0.0, bufferMs = 0.0;
    double sampleRate = 0.0;
};

/** A microphone the phone can record from. */
struct MicChoice
{
    juce::String id;     // empty = automatic
    juce::String name;
    bool bluetooth = false;
};

/** The phone's audio session, set up for recording with the least delay: play-and-record, a short IO
    buffer, music to AirPods and other Bluetooth headphones at full quality (A2DP), the iPhone or headset
    mic unless the Bluetooth mic is chosen (it is telephone quality), and word of every route change and
    interruption (a call, Siri, an alarm). JUCE opens the audio unit and sets its own category when it does;
    this puts the session back the way a recording app needs it each time. */
class AudioSession
{
public:
    AudioSession();
    ~AudioSession();

    /** Call once the audio device is open; called again after every route change. Does nothing while
        isRecording says a take is running (changing the session then would end it). */
    void applyRecordingSettings();

    Route currentRoute() const;

    /** The microphones to choose from right now, "Automatic" first. */
    std::vector<MicChoice> microphones() const;
    /** The chosen one's id (empty = automatic), remembered between launches. */
    juce::String chosenMicrophone() const;
    void chooseMicrophone (const juce::String& id);

    /** A call or another app took the audio (began = true), or gave it back. Message thread. */
    std::function<void (bool began)> onInterruption;
    /** Headphones went in or out, Bluetooth connected... Message thread, after the session settled. */
    std::function<void (const Route&)> onRouteChanged;
    /** The audio services restarted (rare): everything must be opened again. Message thread. */
    std::function<void()> onMediaServicesReset;
    /** True while a take is recording. */
    std::function<bool()> isRecording;

    struct Impl;

private:
    std::unique_ptr<Impl> impl;
};
}
