#pragma once

#include "ProjectFolder.h"

namespace ts
{
namespace te = tracktion;

/** One open song. The UI goes through this for every change to the song. */
class Session : private juce::ValueTree::Listener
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
    te::AudioTrack* addTrack (const juce::String& name);

    /** Removes the track (its recordings stay in the Audio folder). Out-of-range indexes are ignored. */
    void deleteTrack (int index);

    /** Places an audio file on a track. Files from outside the song are copied into its Audio folder first. */
    te::WaveAudioClip* importAudio (int trackIndex, const juce::File&, te::TimePosition start);

    //==============================================================================
    void play();
    void stop();
    void togglePlay();
    bool isPlaying() const;
    te::TimePosition position() const;
    void setPosition (te::TimePosition);

    /** End of the last clip in the song. */
    te::TimeDuration length() const;

    /** Mixes the whole song to a 24-bit WAV. Returns false (and writes nothing) if the song is empty. */
    bool renderTo (const juce::File& wavFile, double sampleRate);

    //==============================================================================
    /** Names of the enabled audio inputs (from the current audio interface). */
    juce::StringArray availableInputs() const;

    /** Routes an input to a track; an empty name disconnects the track's input. */
    void setTrackInput (int trackIndex, const juce::String& inputName);
    juce::String trackInput (int trackIndex) const;

    void setArmed (int trackIndex, bool);
    bool isArmed (int trackIndex) const;

    /** Sets when the track's input is heard live (applies to the input feeding that track). */
    void setMonitoring (int trackIndex, te::InputDevice::MonitorMode);
    te::InputDevice::MonitorMode monitoring (int trackIndex) const;

    /** Starts recording on the armed tracks, or stops and keeps the take. Does nothing if no track is armed. */
    void toggleRecord();
    bool isRecording() const;

    /** Called after a take has finished and its clips are on the timeline. */
    std::function<void()> onRecordingStopped;

    //==============================================================================
    bool save();
    bool hasUnsavedChanges() const;

private:
    Session (const ProjectFolder&, std::unique_ptr<te::Edit>);

    te::InputDeviceInstance* inputFeeding (int trackIndex) const;
    te::InputDeviceInstance* inputNamed (const juce::String&) const;
    bool anyTrackArmed() const;
    void stopTransport();

    /** The playhead and the input-device bookkeeping live in the edit too, but Tracktion changes them on its
        own (e.g. when an interface is missing), so they don't count as unsaved changes. Input choices are still
        saved by the next save; the app always saves when a song is closed. */
    static bool isSongContent (const juce::ValueTree&);

    void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier&) override { dirty = dirty || isSongContent (v); }
    void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree&) override              { dirty = dirty || isSongContent (p); }
    void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree&, int) override       { dirty = dirty || isSongContent (p); }
    void valueTreeChildOrderChanged (juce::ValueTree& p, int, int) override               { dirty = dirty || isSongContent (p); }

    ProjectFolder projectFolder;
    std::unique_ptr<te::Edit> editPtr;
    juce::ValueTree watchedState;
    bool dirty = false;

    JUCE_DECLARE_NON_COPYABLE (Session)
};
}
