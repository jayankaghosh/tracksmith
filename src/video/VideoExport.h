#pragma once

#include "VideoLook.h"
#include "core/Exporter.h"

namespace ts
{
/** One export: ffmpeg's arguments and the work files they read. The work files sit in a folder
    Tracksmith made, with fixed ASCII names; ffmpeg writes `partial`, renamed to `destination` at the end. */
struct ExportPlan
{
    juce::StringArray args;
    juce::File cube, hlgCube, mask, cropCommands, vignetteCommands, songWav, partial, destination;
    /** crop.cmd (picture crop; empty when the whole frame is used) and vignette.cmd: one line per output frame. */
    juce::String cropText, vignetteText;
    /** The project's export name ("Clip"), from which another free name is picked if the destination is taken at the end. */
    juce::String name;
    LookParams look;
    int width = 0, height = 0;
    double length = 0;
    bool hlg = false;
};

/** Pure: the plan for `project` (the crop follows `path`; null = centred), work files in `workDir`. */
ExportPlan planExport (const VideoProject&, const FacePath*, const juce::File& workDir, const juce::File& destination);

/** dir/<video name>.mp4, or "<video name> 2.mp4" and so on: never a file that exists. */
juce::File exportDestination (const VideoProject&, const juce::File& dir = defaultExportsDir());

/** The trimmed song (with its fades) as plan.songWav, 48 kHz; silence where there is nothing. Message thread. */
juce::Result renderSong (Session&, const VideoProject&, const juce::File& wav);

/** Writes the work files and runs ffmpeg (blocks: call it on a background thread). `progress` gets 0..1 (1 just before
    the file is saved); returning false cancels. Cancelled or failed, nothing is left under either name. On success
    plan.destination is the file made (another free name if one appeared there meanwhile). */
juce::Result exportVideo (ExportPlan&, std::function<bool (float)> progress);
}
