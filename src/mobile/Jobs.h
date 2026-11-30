#pragma once

#include "Song.h"

namespace ts::mobile
{
/** Work that takes seconds to minutes (downloading, separating, matching, exporting), on its own
    thread, with progress for a ring and a line of status. done() runs on the message thread. */
class Job : private juce::Thread
{
public:
    using Work = std::function<juce::String (Job&)>;      // returns an error, or empty
    using Done = std::function<void (const juce::String& error)>;

    Job (const juce::String& name, Work, Done);
    ~Job() override;

    float progress() const              { return fraction.load(); }
    juce::String status() const;
    void cancel()                       { signalThreadShouldExit(); }

    /** From the work: returns false once cancelled. */
    bool report (float progress, const juce::String& status = {});
    bool cancelled() const              { return threadShouldExit(); }

private:
    void run() override;

    Work work;
    Done done;
    std::atomic<float> fraction { 0.0f };
    juce::CriticalSection statusLock;
    juce::String statusText;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};

/** Any audio file the phone can play (MP3, AAC/M4A, FLAC, Ogg, Opus, WAV...) decoded by Android's own
    MediaCodec into a WAV at the file's rate. */
juce::String decodeToWav (const juce::File& in, const juce::File& outWav, const std::function<bool (float)>& progress);

/** Copies a picked document (a content:// URL from the file picker) into a file. */
juce::String copyFromUrl (const juce::URL&, const juce::File& out);
/** The picked document's name as the phone shows it ("Artist - Song.mp3"). */
juce::String displayNameOf (const juce::URL&);

/** True when the vocal model is on the phone. */
bool vocalModelInstalled();
/** Downloads the vocal model (165 MB, checked against its SHA-256). */
juce::String downloadVocalModel (Job&, float from, float to);

/** A karaoke song from a picked file: model (once), vocals out, music and singer at the device's
    rate, lyrics from LRCLIB lined up with the singing. */
juce::String prepareKaraoke (Job&, Song&, const juce::File& picked, const juce::String& displayName);
/** A studio song's music from a picked file, at the device's rate. */
juce::String importBacking (Job&, Song&, const juce::File& picked);
/** Looks for lyrics again with other words. */
juce::String findLyrics (Job&, Song&, const juce::String& search);

/** The effects and level that make a take sound like the record's singer. */
juce::String matchTake (Job&, const Song&, int track, Chain& chainOut, float& volumeOut);

/** The whole song (music, original singer, takes through their effects) at -14 LUFS, as an MP3. */
juce::String exportMp3 (Job&, const Song&, const juce::File& out);
/** Where exports are written before sharing. */
juce::File exportsFolder();
}
