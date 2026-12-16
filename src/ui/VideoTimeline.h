#pragma once

#include "Theme.h"
#include "video/VideoController.h"

namespace ts
{
/** The Video window's timeline: the song's offset with Earlier, Later and Sync again; the video lane with
    pictures from the clip, trim edges and fade handles on its top corners; the song lane with its waveform;
    the playhead. Drag an edge to trim, a corner handle to fade, anywhere else to move the playhead. */
class VideoTimeline : public juce::Component
{
public:
    explicit VideoTimeline (VideoController&);
    ~VideoTimeline() override;

    /** The controller's project changed. */
    void refresh();
    void setPosition (double videoSeconds);

    /** The time of the next video-lane tile still without a picture, or -1 when all have one. */
    double missingThumbnail() const;
    /** The picture for the tile at `time` (from missingThumbnail); an empty one leaves the tile plain. */
    void setThumbnail (double time, const juce::Image&);

    std::function<void (double)> onSeek;
    std::function<void()> onChooseSong;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    enum class Grab { none, seek, trimStart, trimEnd, fadeIn, fadeOut };

    double duration() const { return controller.project().info.duration; }
    double trimEnd() const;
    float xOf (double t) const;
    double tileTime (size_t) const;
    double timeAt (float x) const;
    Grab grabAt (juce::Point<float>) const;
    te::WaveAudioClip* songClip() const;
    void nudge (int direction);

    VideoController& controller;
    juce::TextButton earlier { "Earlier" }, later { "Later" }, syncAgain { "Sync again" }, chooseSong { "Choose song" };
    juce::Rectangle<int> header, ruler, videoLane, songLane;
    double position = 0;
    Grab grab = Grab::none;

    std::vector<juce::Image> thumbs;   // one per tile across the video lane
    juce::File thumbsFor;              // the project they were made for
    std::unique_ptr<te::SmartThumbnail> wave;
    juce::File waveFile;
};
}
