#pragma once

#include "AudioSync.h"
#include "FaceTrack.h"
#include "core/ActiveSong.h"
#include "core/Session.h"
#include <thread>

namespace ts
{
/** One video project as the Video window works on it, without the window: the project and its autosave,
    the song (or the camera's own sound) as one clip in its own Session, play and seek, and the background
    jobs (preview copy then face pass, one after the other; lining up the song alongside). Everything is
    called on the message thread; changes are announced with a change message. */
class VideoController : public juce::ChangeBroadcaster,
                        private juce::Timer
{
public:
    explicit VideoController (te::Engine&, ActiveSong&, const juce::File& library = videoLibraryDir());
    ~VideoController() override;   // stops every job (no ffmpeg left running) and saves

    /** A new project in the library for `video`, with `song` (or none: the camera's sound plays). */
    juce::Result importVideo (const juce::File& video, const juce::File& song = {});
    /** A project folder made before. */
    juce::Result open (const juce::File& folder);
    void close();

    bool isOpen() const { return session != nullptr; }
    const VideoProject& project() const { return proj; }
    Session* songSession() const { return session.get(); }

    /** The song to use instead (empty: the camera's sound); it is lined up again. */
    void setSong (const juce::File&);
    /** Stops a sync still running, so this value is kept. */
    void setSongOffset (double seconds);
    void syncAgain();
    void setTrim (double start, double end);
    void setFades (double in, double out);
    /** Landscape or Portrait, with that orientation's default format. */
    void setOrientation (Orientation);
    /** A VideoFormat id from formatsFor (project().orientation, project().info). Each format starts at its
        own zoom: 1.0x (no crop) when it has the source's aspect, 1.5x otherwise. */
    void setFormat (const juce::String& id);
    void setFraming (float);
    /** Whose face to follow: a point in the source picture at `time`. Follows again from the faces found. */
    void markFace (double time, float x, float y);
    void setLook (const LookSettings&);

    void play();
    void pause();
    void seek (double videoSeconds);
    bool isPlaying() const;
    double position() const;
    /** The window came to the front: the song gets the audio interface. */
    void windowActivated();

    /** The followed face (centred until the face pass has run). */
    const FacePath& facePath() const { return path; }
    bool facesFound() const { return std::any_of (faces.begin(), faces.end(), [] (auto& f) { return ! f.empty(); }); }
    /** The part of the source shown at `videoSeconds`, as export will cut it. */
    CropRect cropAt (double videoSeconds) const;
    /** The zoom the Zoom readout shows ("1.4x"). */
    float zoom() const { return zoomOf (proj, path); }

    /** The preview copy (exists once it is made). */
    juce::File proxyFile() const { return proj.folder.getChildFile ("proxy.mp4"); }
    juce::File facesFile() const { return proj.folder.getChildFile ("faces.bin"); }

    /** What the jobs are doing ("Finding your face... 40%"), or the last thing they had to say. */
    juce::String status() const;
    bool busy() const { return heavy != nullptr || light != nullptr; }

private:
    struct Job
    {
        std::thread thread;
        std::atomic<bool> stop { false }, done { false };
        std::atomic<float> progress { 0 };
        std::atomic<int> stage { 0 };
        juce::Result result = juce::Result::ok();
        std::optional<std::vector<std::vector<Face>>> faces;
        std::optional<SyncResult> sync;
    };

    void timerCallback() override;
    juce::Result start();
    static std::unique_ptr<Job> run (int stage, std::function<void (Job&)>);
    static void finish (std::unique_ptr<Job>&);
    void startHeavyJob();
    /** The song's clip, lined up in the background; or the camera's sound, read from the video first. */
    void addSound();
    void heavyDone (Job&);
    void lightDone (Job&);
    te::WaveAudioClip* songClip() const;
    void placeSong();
    void refollow();
    void changed();
    void resetFraming();
    void save();
    double trimEnd() const { return proj.trimEnd < 0 ? proj.info.duration : proj.trimEnd; }
    juce::File cameraWav() const;

    te::Engine& engine;
    ActiveSong& activeSong;
    juce::File library;
    VideoProject proj;
    std::unique_ptr<Session> session;
    std::vector<std::vector<Face>> faces;
    FacePath path;
    std::unique_ptr<Job> heavy, light;   // heavy: preview copy, then faces; light: the song lined up or the camera's sound
    juce::String note;
    double saveAt = 0;                   // when to autosave (ms counter); 0 = nothing to save
};
}
