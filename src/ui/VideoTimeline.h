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

    /** A picture of the video at a time (empty while there is none yet). */
    std::function<juce::Image (double)> stillAt;
    /** Fetches one missing picture for the video lane; false when all are there. */
    bool fillThumbnail();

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
