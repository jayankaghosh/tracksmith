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

enum class Orientation { landscape, portrait };

/** An output picture to choose from: its aspect is the crop's. */
struct VideoFormat
{
    juce::String id, name;
    int width = 0, height = 0;
};

/** The formats offered for `orientation`, the default first. YouTube 4K only when a 16:9 crop of the source is at least 2160 tall. */
std::vector<VideoFormat> formatsFor (Orientation, const VideoInfo& source);

struct VideoProject
{
    juce::File folder, video, song;          // song may be empty: camera sound is used
    VideoInfo info;
    double songOffset = 0;                   // seconds: song time 0 plays at this video time (may be negative)
    double trimStart = 0, trimEnd = -1;      // video seconds; trimEnd < 0 = end of video
    double fadeIn = 1.0, fadeOut = 2.0;
    Orientation orientation = Orientation::landscape;
    juce::String format = "youtube";         // a VideoFormat id from formatsFor (orientation)
    float framing = 0;                       // zoom 1 + framing: 0 = 1.0x .. 1 = 2.0x
    FaceMark face;
    LookSettings look;

    double trimmedLength() const;

    /** The chosen format; the orientation's default when `format` isn't offered for it (e.g. 4K of a small source). */
    VideoFormat outputFormat() const;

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
