#pragma once

#include "ProjectFolder.h"

namespace ts
{
namespace te = tracktion;

/** One open song. The UI goes through this for every change to the song. */
class Session
{
public:
    /** Opens the song in the folder, creating an empty one if it has no edit file yet. */
    static std::unique_ptr<Session> open (te::Engine&, const ProjectFolder&);

    ~Session();

    te::Edit& edit()                        { return *editPtr; }
    const ProjectFolder& folder() const     { return projectFolder; }
    te::Engine& engine()                    { return editPtr->engine; }

    //==============================================================================
    int numTracks() const;
    te::AudioTrack* track (int index) const;
    te::AudioTrack* addTrack (const juce::String& name);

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
    bool save();
    bool hasUnsavedChanges() const;

private:
    Session (const ProjectFolder&, std::unique_ptr<te::Edit>);

    ProjectFolder projectFolder;
    std::unique_ptr<te::Edit> editPtr;

    JUCE_DECLARE_NON_COPYABLE (Session)
};
}
