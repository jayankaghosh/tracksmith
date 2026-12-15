#pragma once

#include "Ffmpeg.h"
#include <optional>

namespace ts
{
/** Look sliders, each -1..+1 around the chosen preset (0 = the preset as it is). */
struct LookSettings
{
    juce::String preset = "Studio";
    float brightness = 0, contrast = 0, highlights = 0, shadows = 0, saturation = 0, warmth = 0, vignette = 0;
    float tint = 0;   // green (-1) .. magenta (+1)
};

/** Whose face to follow: a spot in the source picture (as displayed) at `time` seconds. time < 0 = not marked. */
struct FaceMark
{
    double time = -1;
    float x = 0, y = 0;
};

enum class Shape { landscape, vertical };

struct VideoProject
{
    juce::File folder, video, song;          // song may be empty: camera sound is used
    VideoInfo info;
    double songOffset = 0;                   // seconds: song time 0 plays at this video time (may be negative)
    double trimStart = 0, trimEnd = -1;      // video seconds; trimEnd < 0 = end of video
    double fadeIn = 1.0, fadeOut = 2.0;
    Shape shape = Shape::vertical;
    float framing = 0.5f;                    // 0 wide .. 1 close; 0.5 = face fraction 0.20
    FaceMark face;
    LookSettings look;

    double trimmedLength() const;

    /** The fades picture and sound actually use: never negative, each at most half the trimmed length
        (the rule of Session::setClipFades). */
    std::pair<double, double> effectiveFades() const;

    juce::var toVar() const;
    static std::optional<VideoProject> fromVar (const juce::var&, const juce::File& folder);
};

/** ~/Music/Tracksmith/Video */
juce::File videoLibraryDir();

/** folder/video.json, written whole or not at all. */
juce::Result saveProject (const VideoProject&);
std::optional<VideoProject> loadProject (const juce::File& folder);

/** A folder name in `library` that doesn't exist yet: "Name", "Name 2", "Name 3"... (not created). */
juce::File newProjectFolder (const juce::String& name, const juce::File& library = videoLibraryDir());

/** Project folders in `library` (those with a video.json), most recently saved first. */
juce::Array<juce::File> recentProjects (int max, const juce::File& library = videoLibraryDir());
}
