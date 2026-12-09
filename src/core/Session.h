#pragma once

#include "DirectMonitor.h"
#include "InputPeaks.h"
#include "LoudnessMeter.h"

#include "ProjectFolder.h"
#include "Snap.h"
#include "drums/DrumPattern.h"

namespace ts
{
class DrumKitPlugin;
namespace te = tracktion;

/** One open song. The UI goes through this for every change to the song. */
class Session : private juce::ValueTree::Listener,
                private te::TransportControl::Listener,
                private juce::AsyncUpdater,
                private juce::Timer,
                private juce::ChangeListener
{
public:
    /** Opens the song in the folder, creating an empty one if it has no edit file yet. */
    static std::unique_ptr<Session> open (te::Engine&, const ProjectFolder&);

    ~Session() override;

    te::Edit& edit()                        { return *editPtr; }
    const ProjectFolder& folder() const     { return projectFolder; }
    te::Engine& engine()                    { return editPtr->engine; }

    //==============================================================================
    int numTracks() const;
    te::AudioTrack* track (int index) const;
    /** Adds a track; path separators in the name are replaced so recordings land in Audio/.
        With connectInput, the track gets the first input no other track uses (or the first input). */
    te::AudioTrack* addTrack (const juce::String& name, bool connectInput = false);

    //==============================================================================
    // Drums
    /** Adds a track with the drum kit instrument on it (no input: it plays pattern clips). */
    te::AudioTrack* addDrumTrack (const juce::String& name = "Drums");
    bool isDrumTrack (int trackIndex) const;
    /** Index of the track holding a clip, or -1. */
    int trackIndexOf (const te::Clip&) const;
    static bool isDrumTrack (const te::AudioTrack*);
    DrumKitPlugin* drumKit (int trackIndex) const;
    /** "classic", "electronic", "studio" or "folder:<path>". Undoable. */
    bool setDrumKit (int trackIndex, const juce::String& kitId);

    /** Adds a pattern clip as long as the pattern. Null if the track is not a drum track. */
    te::Clip* addDrumClip (int trackIndex, const DrumPattern&, te::TimePosition start, const juce::String& name);
    /** Adds a phrase of a style (groove, groove, variation, fill...) fitted to the time signature. */
    te::Clip* addDrumStyle (int trackIndex, const juce::String& styleId, te::TimePosition start, int bars);
    /** The same, on a new drum track, as one undo step. */
    te::Clip* addDrumStyleOnNewTrack (const juce::String& styleId, te::TimePosition start, int bars);
    /** Where a new pattern should go on a track: the bar at or before `near`, moved past any
        pattern already covering it to the first bar line at or after that pattern's end. */
    te::TimePosition nextFreeBar (int trackIndex, te::TimePosition near) const;
    std::optional<DrumPattern> drumPattern (const te::Clip&) const;
    /** Quick check, without reading the pattern. */
    static bool isDrumClip (const te::Clip&);
    /** Replaces a clip's pattern (undoable); the notes are written again to fill the clip. */
    bool setDrumPattern (te::Clip&, const DrumPattern&);

    /** Removes one clip from its track (the audio file stays in Audio/). False if it can't. */
    bool deleteClip (te::Clip*);
    /** Ignored while recording (the name is used for the take's file). */
    void renameTrack (int index, const juce::String& name);
    static juce::String cleanTrackName (const juce::String&);

    //==============================================================================
    // Send buses: bus 0 "Reverb", bus 1 "Delay". Their return tracks are hidden from the track list.

    /** Creates the two return tracks (once per song). */
    void ensureSendBuses();
    void ensureLoudnessMeter();
    LoudnessMeterPlugin* loudnessMeter() const;
    /** Send level in dB (-100 = off); creates the buses on first use. Refused while recording. */
    bool setSendLevel (int trackIndex, int bus, float db);
    float sendLevel (int trackIndex, int bus) const;
    /** The hidden return track for a bus, or nullptr. */
    te::AudioTrack* returnTrack (int bus) const;

    /** Removes the track (its recordings stay in the Audio folder). Out-of-range indexes and
        calls while recording are ignored. */
    void deleteTrack (int index);

    /** Places an audio file on a track. Files from outside the song are copied into its Audio folder first. */
    te::WaveAudioClip* importAudio (int trackIndex, const juce::File&, te::TimePosition start);

    //==============================================================================
    // Editing. Each call is one undo step and does nothing (returns false/nullptr) while recording.

    /** Moves a clip to a new start (never before 0), optionally onto another track. */
    bool moveClip (te::Clip&, te::TimePosition newStart, int toTrackIndex);
    /** Moves the clip's left edge; the audio stays where it is. */
    bool trimClipStart (te::Clip&, te::TimePosition newStart);
    /** Moves the clip's right edge, never past the end of its audio. */
    bool trimClipEnd (te::Clip&, te::TimePosition newEnd);
    /** Splits at a time strictly inside the clip; returns the right half. */
    te::Clip* splitClip (te::Clip&, te::TimePosition at);
    /** Makes a part of a track silent: recordings are cut at its edges and what's inside goes.
        One undo step (or part of the caller's gesture). False when there was nothing to silence. */
    bool silence (int trackIndex, te::TimeRange);
    /** Copies the clip to just after itself on the same track. */
    te::Clip* duplicateClip (te::Clip&);
    /** Clip gain, clamped to -48..+12 dB. */
    bool setClipGainDb (te::Clip&, float db);
    /** Fade lengths, each clamped to half the clip. */
    bool setClipFades (te::Clip&, te::TimeDuration fadeIn, te::TimeDuration fadeOut);

    /** Groups every edit until endGesture() into one undo step (e.g. a mouse drag). */
    void beginGesture (const juce::String& name);
    void endGesture();
    /** Reverts everything done since beginGesture(). */
    void cancelGesture();
    bool inGesture() const { return gestureOpen; }

    /** Song tempo, clamped to 30..300 BPM. Recordings keep their time positions. */
    bool setTempo (double bpm);
    /** Numerator 1..16, denominator 2, 4, 8 or 16. */
    bool setTimeSignature (int numerator, int denominator);

    /** Metronome (never included in renders) and count-in before recording. */
    void setMetronome (bool on);
    bool metronome() const;
    void setMetronomeVolume (float gain01);
    float metronomeVolume() const;
    void setCountIn (te::Edit::CountIn);
    te::Edit::CountIn countIn() const;

    /** Loop region; with looping on, playback repeats it and recording keeps every pass as a take. */
    void setLoopRange (te::TimeRange);
    te::TimeRange loopRange() const;
    void setLooping (bool);
    bool looping() const;
    /** Punch: record only inside the loop range. Turning punch on turns looping off, and vice versa. */
    void setPunch (bool);
    bool punch() const;

    /** Takes on a recording (1 when it has none). */
    int numTakes (te::Clip&) const;
    int currentTake (te::Clip&) const;
    bool setCurrentTake (te::Clip&, int index);

    /** Stores a measured round trip (in samples) for an interface and corrects recordings by the part
        Tracktion doesn't already compensate (the device's reported input + output latency). */
    void applyMeasuredLatency (const juce::String& deviceName, int roundTripSamples);
    std::optional<int> measuredLatency (const juce::String& deviceName) const;

    /** A take file the engine finished writing, with where it belongs. */
    struct RecordedFile { juce::File file; int trackIndex; te::TimePosition start; };

    /** Puts any of these files that the song doesn't use yet (as a clip or a take) onto its track.
        Safety net for when Tracktion can't turn a recording into clips (e.g. no room to split loop takes).
        Returns how many were added. */
    int keepUnreferencedRecordings (const std::vector<RecordedFile>&);

    /** Removes audio clips that are exact copies of another clip at the same place on the same track
        (same position and identical audio): stacked, they only play the same sound louder.
        With deleteFiles, a removed copy's file goes too once nothing else uses it.
        Returns how many clips were removed. */
    int removeStackedDuplicates (bool deleteFiles);

    /** Extra correction applied to every new recording, in ms (positive = earlier), on top of the
        delay the interface reports. Set by typing it or by measuring; clamped to -500..500 and remembered. */
    void setRecordingOffsetMs (double ms);
    double recordingOffsetMs() const;

    /** Recordings made in Tracksmith (not imported files). */
    int recordedTakeCount() const;
    /** Moves every recorded take by delta (negative = earlier), in one undo step. */
    bool shiftRecordedTakes (te::TimeDuration delta);

    /** Markers, sorted by time. */
    bool addMarker (te::TimePosition, const juce::String& name);
    bool renameMarker (int index, const juce::String& name);
    bool deleteMarker (int index);
    juce::Array<std::pair<te::TimePosition, juce::String>> markers() const;

    void undo();
    void redo();
    bool canUndo() const;
    bool canRedo() const;

    /** Snap grid used by the editing UI. */
    GridSize grid = GridSize::off;
    te::TimePosition snap (te::TimePosition) const;
    te::TimeDuration gridStepNow() const;
    /** Arrow-key nudge: one grid step (10 ms with snap off); fine is always 1 ms. */
    te::TimeDuration nudgeStep (bool fine) const;
    /** Moves a clip by an exact amount (one undo step), never before 0. */
    bool moveClipBy (te::Clip&, te::TimeDuration delta);

    //==============================================================================
    /** Where an effect chain lives: a track (its index), the master (-1), or one section of a
        recording (a clip, which then carries its own effects). */
    struct ChainRef
    {
        ChainRef (int trackIndex) : track (trackIndex) {}
        static ChainRef section (te::EditItemID clip) { ChainRef r (-1); r.clip = clip; return r; }
        bool isSection() const { return clip.isValid(); }

        int track;
        te::EditItemID clip;
    };

    /** Splits `range` of a recording out into its own clip (no sliver is left at an end) and runs
        `add` on that clip's effect chain, all as one undo step. If `add` fails nothing changes.
        Returns the section, or nullptr. */
    te::Clip* addToSection (te::Clip&, te::TimeRange, const std::function<bool (ChainRef)>& add);

    // Effect chains. trackIndex -1 means the master. Each change is one undo step and is
    // refused while recording (changing the audio graph mid-take must not end it).

    /** Adds an effect (at position, or at the end of the chain); returns nullptr if it can't. */
    te::Plugin* addEffect (ChainRef, const juce::String& effectId, int position = -1);
    bool removeEffect (te::Plugin&);
    /** Gives track `to` copies of track `from`'s effects (in place of its own) and its volume, as one
        undo step. Refused while recording. */
    bool copyEffects (int from, int to);
    /** True when a chain has no room for another effect. */
    bool isChainFull (ChainRef) const;
    /** Why an effect could not be added, in words for the user. */
    juce::String whyCantAddEffect (ChainRef) const;

    /** Adds a third-party plugin (VST3 or AU) where an effect would go. Undoable. */
    te::Plugin* addPlugin (ChainRef, const juce::PluginDescription&, int position = -1);
    /** A third-party plugin in the song that isn't installed (it passes audio through and keeps its settings). */
    static bool isPluginMissing (te::Plugin&);
    /** Why a third-party plugin isn't running, in words for the user; empty when it is. */
    static juce::String pluginProblem (te::Plugin&);
    bool moveEffect (te::Plugin&, int newPosition);
    bool setEffectBypassed (te::Plugin&, bool bypassed);
    bool isEffectBypassed (te::Plugin&) const;
    bool applyPreset (te::Plugin&, const juce::String& presetName);
    /** Appends a ready-made chain (e.g. "Vocal") as one undo step. */
    bool applyChain (ChainRef, const juce::String& chainName);

    /** Karaoke: puts a separated song into this one (the backing, the original vocal muted as a
        guide, and a "Your vocal" track listening to an input, armed, with the Vocal chain), turns
        on Hear yourself and turns off the click. One undo step. Returns the new vocal track's
        index, or -1. The files are copied into the song's Audio folder as "<name> (backing)" and
        "<name> (vocals)". */
    int setUpKaraoke (const juce::File& backing, const juce::File& vocals, const juce::String& songName);
    /** "Sound like the record": puts matched settings on a track's vocal chain (reusing the chain's own
        compressor, EQ, reverb and echo, adding any it lacks) and sets the track's volume. One undo step. */
    bool applyVocalSettings (int trackIndex, const struct VocalSettings&);

    /** The sound goes to the computer's own speakers (no headphones). */
    bool outputIsBuiltInSpeaker() const;
    /** The user's effects on a track (or the master), in order. */
    juce::Array<te::Plugin*> effectsOn (ChainRef) const;

    /** The level meter on the song's master output (added once, then saved with the song). */
    te::LevelMeterPlugin* masterMeter();

    /** What the master sounds like right now, in LUFS (minus infinity when silent). */
    LiveLoudness loudness();
    /** Starts the integrated reading again. */
    void resetLoudness();

    //==============================================================================
    void play();
    void stop();
    void togglePlay();
    bool isPlaying() const;
    te::TimePosition position() const;
    void setPosition (te::TimePosition);

    /** End of the last clip in the song. */
    te::TimeDuration length() const;

    /** Mixes the whole song to a 24-bit WAV, plus `tail` after the last clip for reverb and echo
        to ring out. Returns false (and writes nothing) if the song is empty. */
    bool renderTo (const juce::File& wavFile, double sampleRate, te::TimeDuration tail = {});

    /** Renders a stretch of the song into memory (stereo, 32-bit float). `tracks` limits it to those
        tracks (for stems; include the return tracks to keep their sends); `masterPlugins` false skips
        the master chain. Returns false if nothing could be rendered. */
    bool renderRange (te::TimeRange, double sampleRate, juce::AudioBuffer<float>& out,
                      const juce::Array<te::Track*>* tracks = nullptr, bool masterPlugins = true);

    //==============================================================================
    /** Names of the enabled audio inputs (from the current audio interface). */
    juce::StringArray availableInputs() const;

    /** What an input is called in Tracksmith: its socket number on the interface, plus the
        interface's own name for it when that adds something (some name every channel "Input 1"). */
    static juce::String inputLabel (const juce::String& deviceName, int channelIndex);

    /** Routes an input to a track; an empty name disconnects the track's input. Ignored while recording. */
    void setTrackInput (int trackIndex, const juce::String& inputName);
    juce::String trackInput (int trackIndex) const;

    /** The interface channel (0-based) an input reads from, or -1. */
    int deviceChannelFor (const juce::String& inputName) const;

    /** The loudest raw sample on this track's input (before any effect) since the last call; 0 with no input. */
    float takeInputPeak (int trackIndex);
    InputPeaks& inputLevels() { return inputPeaks; }

    /** Arming a track disarms any other track on the same input (one take per input). */
    void setArmed (int trackIndex, bool);
    bool isArmed (int trackIndex) const;

    /** "Hear yourself": when on, every input is heard live (armed tracks through their effects, the rest
        straight from the interface, even with no tracks); when off, never. */
    void setLiveMonitoring (bool on);
    bool liveMonitoring() const { return liveMonitoringOn; }

    /** Whether this song is the one using the audio interface (see ActiveSong). A song that isn't
        live stays stopped, hears no inputs and lets go of the engine's playback for it. */
    void setLive (bool);
    bool isLive() const { return live; }

    /** Asked before play or record starts; returning false refuses (another song is recording). */
    std::function<bool()> canStart;

    /** Inputs heard straight from the interface right now: with "Hear yourself" on, every input
        that no armed track is listening to (armed tracks are heard through their own effects). */
    juce::BigInteger directlyHeardInputs() const;

    /** Low-latency monitoring (on by default): while recording, effects that add delay (lookahead)
        on armed tracks and on the master are paused, so what you hear is only the interface's delay. */
    void setLowLatencyMonitoring (bool on) { lowLatencyOn = on; }
    bool lowLatencyMonitoring() const { return lowLatencyOn; }
    /** Names of the effects paused for the current take (for the UI). */
    juce::StringArray pausedEffectNames() const;

    /** Why recording can't start right now (empty when it can), e.g. no armed track or a loop under 2 s. */
    juce::String recordProblem() const;

    /** Starts recording on the armed tracks, or stops and keeps the take. Does nothing if recordProblem() isn't empty. */
    void toggleRecord();
    bool isRecording() const;

    /** Called when recording had to stop because something went wrong (interface gone, an armed
        input disappeared, disk nearly full, the take couldn't be written). The reason is a sentence
        for the user. Everything recorded up to that moment is kept. */
    std::function<void (const juce::String& reason)> onRecordingInterrupted;
    /** Called after a take whose audio hit full scale (it will sound like crackling), with advice to show. */
    std::function<void (const juce::String& advice)> onTakeClipped;

    /** Recording stops when free space on the song's disk falls below this. */
    juce::int64 minimumFreeDiskBytes = 500 * 1024 * 1024;

    /** Called (asynchronously, on the message thread) after a take has finished, however it ended:
        the record button, a seek, or the audio device going away. */
    std::function<void()> onRecordingStopped;

    //==============================================================================
    bool save();
    bool hasUnsavedChanges() const;

private:
    Session (const ProjectFolder&, std::unique_ptr<te::Edit>);

    te::InputDeviceInstance* inputFeeding (int trackIndex) const;
    te::InputDeviceInstance* inputNamed (const juce::String&) const;
    bool anyTrackArmed() const;
    bool beginEdit (const juce::String& name);
    te::Plugin* insertUserPlugin (ChainRef, int position, const juce::String& undoName, std::function<te::Plugin::Ptr()> create);
    void setBypassedPluginsOutOfGraph (bool);
    void writeDrumNotes (te::Clip&);
    juce::Array<te::EditItemID> drumsToRewrite;   // pattern clips trimmed during an open gesture
    int indexOf (const te::Track*) const;
    juce::ReferenceCountedArray<te::MarkerClip> sortedMarkers() const;
    juce::Array<te::AudioTrack*> userTracks() const;
    static const juce::Identifier returnBusId;
    te::PluginList* chainFor (ChainRef) const;
    int chainLimit (ChainRef) const;
    static bool isUserEffect (te::Plugin*);
    void updateEffectTempo();
    void stopTransport();
    void stopRecordingBecause (const juce::String& reason);
    void checkRecordingHealth();

    struct FileProgress { juce::int64 size = 0; double lastGrowth = 0.0; };
    std::map<juce::String, FileProgress> recordingFiles;
    std::vector<RecordedFile> filesThisTake;
    void noteRecordingFiles();
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    bool stopRequested = false;
    juce::String pendingInterruption;
    juce::String diagnoseInterruption() const;
    int healthCountdown = 0;

    /** The playhead and the input-device bookkeeping live in the edit too, but Tracktion changes them on its
        own (e.g. when an interface is missing), so they don't count as unsaved changes. Input choices are still
        saved by the next save; the app always saves when a song is closed. */
    static bool isSongContent (const juce::ValueTree&);

    void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override
    {
        // The engine stamps the song whenever it tidies itself; that stamp alone isn't a change.
        dirty = dirty || (id != te::IDs::lastSignificantChange && isSongContent (v));
    }
    void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree&) override              { dirty = dirty || isSongContent (p); }
    void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree&, int) override       { dirty = dirty || isSongContent (p); }
    void valueTreeChildOrderChanged (juce::ValueTree& p, int, int) override;
    /** The order of the song's tracks, as text. */
    static juce::String contentOrder (const juce::ValueTree&);
    juce::String editContentOrder;

    // te::TransportControl::Listener
    void recordingStopped (te::SyncPoint, bool discardRecordings) override;
    void handleAsyncUpdate() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    /** Pauses playback once it passes the end of the last recording (not while recording or looping,
        and not on an empty song with the metronome on, so you can practise to the click). */
    void timerCallback() override;

    /** Ends a running take the moment the audio device stops (unplugged, or settings changed),
        before Tracktion's own device teardown, which would discard it. */
    struct DeviceStopGuard : juce::AudioIODeviceCallback
    {
        explicit DeviceStopGuard (Session& s) : session (s) {}
        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            for (int i = 0; i < numOut; ++i)
                if (out[i] != nullptr)
                    juce::FloatVectorOperations::clear (out[i], n);
        }
        void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
        void audioDeviceStopped() override;
        Session& session;
    };

    DeviceStopGuard deviceStopGuard { *this };
    DirectMonitor directMonitor;
    void updateDirectMonitor();

    ProjectFolder projectFolder;
    std::unique_ptr<te::Edit> editPtr;
    juce::ValueTree watchedState;
    bool dirty = false;
    bool liveMonitoringOn = false;
    bool live = true;
    bool gestureOpen = false;
    bool lowLatencyOn = true;
    juce::Array<te::EditItemID> clipsBeforeTake;   // what was already there, to tell the new takes apart
    juce::Array<te::Plugin::Ptr> pausedForRecording;
    void afterUndoOrRedo();
    void pauseLatentEffects();
    void restorePausedEffects();

    JUCE_DECLARE_NON_COPYABLE (Session)

    // Last, so the song (editPtr) exists when it is made.
    InputPeaks inputPeaks { editPtr->engine.getDeviceManager().deviceManager };   // raw input levels, for the input lights
};
}
