#pragma once

#include "Song.h"
#include "effects/Registry.h"

namespace ts::mobile
{
/** A voice's effects, live: the built-in processors with their controls in atomics, so a slider can
    move them while the audio thread runs. Built on the message thread, run on the audio thread. */
struct LiveChain
{
    struct Step
    {
        std::unique_ptr<Processor> processor;
        std::unique_ptr<std::atomic<float>[]> values;
        std::vector<float> block;     // this block's values (the processors read a plain array)
        int numValues = 0;
        bool bypassed = false;
        int latency = 0;
    };

    std::vector<Step> steps;
    int latency = 0;                  // samples, of the steps that aren't bypassed

    static std::unique_ptr<LiveChain> build (const Chain&, double rate, int maxBlock);
    /** liveOnly leaves out effects that would delay what the singer hears. */
    void process (juce::AudioBuffer<float>&, int numSamples, double rate, bool liveOnly) noexcept;
};

/** Plays a song and records over it with the lowest latency the phone allows: Oboe (AAudio, exclusive
    and low-latency where the phone offers it) at the smallest stable buffer. The singer hears their
    voice through its effects straight from the audio callback; the take goes to disk as it's sung. */
class AudioEngine : private juce::AudioIODeviceCallback,
                    private juce::Timer
{
public:
    AudioEngine();
    ~AudioEngine() override;

    /** Opens the audio device (after microphone permission). Returns an error, or empty. */
    juce::String open();
    void close();
    bool isOpen() const                 { return device != nullptr; }
    double sampleRate() const           { return rate.load(); }
    /** "48 kHz · 96 samples (2.0 ms) · round trip 22 ms" */
    juce::String describe() const;

    /** Where the sound goes and which mic records. name is JUCE's device name; empty = automatic
        (Android's own choice: earbuds or headphones when connected, else the speaker and the phone mic). */
    struct Choice { juce::String name, label; };
    std::vector<Choice> outputs()            { return choices (false); }
    std::vector<Choice> inputs()             { return choices (true); }
    juce::String outputChoice() const        { return wantedOutput; }
    juce::String inputChoice() const         { return wantedInput; }
    /** Reopens on these (after the take, if one is running). */
    void choose (const juce::String& output, const juce::String& input);
    /** Message thread: something was plugged in, paired or taken away, and the device reopened. */
    std::function<void()> onDevicesChanged;

    /** Message thread. Stops everything, then reads the song's audio and builds its chains. */
    void load (const Song&);
    void unload();

    void play();
    void pause();
    bool isPlaying() const              { return playing.load(); }
    double position() const             { return (double) playhead.load() / rate.load(); }
    void seek (double seconds);
    double length() const               { return (double) lengthSamples.load() / rate.load(); }

    void setMonitoring (bool on)        { monitoring.store (on); }
    bool isMonitoring() const           { return monitoring.load(); }
    /** Peak of the mic since the last call, 0..1. */
    float takeInputPeak()               { return inputPeak.exchange (0.0f); }

    /** Starts playing and records the mic into `file` (mono WAV). */
    bool startRecording (const juce::File& file, juce::String& error);
    struct Recorded { juce::File file; double start = 0.0; double seconds = 0.0; };
    /** Finishes the take on disk. Nothing if no take was running. */
    std::optional<Recorded> stopRecording();
    bool isRecording() const            { return recording.load(); }
    /** Called on the message thread when recording stops by itself (song ended, device lost, disk too slow). */
    std::function<void (const juce::String& reason)> onStoppedByItself;

    // Mix (message thread)
    void setMusicDb (float db)          { musicGain.store (gainOf (db)); }
    void setOriginalDb (float db)       { originalGain.store (db <= -59.0f ? 0.0f : gainOf (db)); }
    void setVoiceDb (float db)          { voiceGain.store (gainOf (db)); }
    void setVoiceChain (const Chain&);
    void setTrack (int index, bool on, float db);
    void setTrackChain (int index, const Chain&);
    /** One control of a chain step (track -1 = the live voice). */
    void setValue (int track, int step, int param, float value);
    void setClick (bool on, double bpm) { clickOn.store (on); clickBpm.store (bpm); }

private:
    struct Source
    {
        std::unique_ptr<juce::BufferingAudioReader> reader;
        juce::int64 start = 0;
        std::atomic<float> gain { 1.0f };
        std::atomic<bool> on { true };
        std::unique_ptr<LiveChain> chain;
    };

    static float gainOf (float db)      { return juce::Decibels::decibelsToGain (db, -100.0f); }
    std::unique_ptr<Source> makeSource (const juce::File&, double startSeconds);
    void swapChain (std::unique_ptr<LiveChain>& slot, std::unique_ptr<LiveChain> fresh);
    void stopByItself (const juce::String& reason);
    std::vector<Choice> choices (bool inputs);
    void rescan();
    void reopen();
    void checkConnections();

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceError (const juce::String&) override;
    void timerCallback() override;

    juce::AudioDeviceManager devices;
    juce::String wantedOutput, wantedInput, connections;
    bool reopenPending = false;
    int callDevice = 0;
    juce::AudioIODevice* device = nullptr;
    juce::TimeSliceThread readThread { "Song reader" }, writeThread { "Take writer" };

    juce::CriticalSection sourcesLock;      // the audio thread only ever try-locks these
    std::unique_ptr<Source> music, original;
    std::vector<std::unique_ptr<Source>> tracks;
    std::unique_ptr<LiveChain> voiceChain;

    juce::CriticalSection writerLock;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
    juce::File takeFile;
    std::atomic<juce::int64> recordStart { -1 };
    std::atomic<juce::int64> recordedSamples { 0 };
    std::atomic<bool> recording { false }, armPending { false }, writeFailed { false };
    int latencyCompensation = 0;

    std::atomic<double> rate { 48000.0 };
    std::atomic<juce::int64> playhead { 0 }, lengthSamples { 0 };
    std::atomic<bool> playing { false }, monitoring { true }, endReached { false };
    std::atomic<float> musicGain { 1.0f }, originalGain { 0.0f }, voiceGain { 1.0f }, inputPeak { 0.0f };
    std::atomic<bool> clickOn { false };
    std::atomic<double> clickBpm { 100.0 };
    double clickPhase = 0.0;
    int lastXruns = 0;

    juce::AudioBuffer<float> scratch, voice;
    int maxBlock = 0;
};
}
