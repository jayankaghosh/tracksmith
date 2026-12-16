#pragma once

#include "Ffmpeg.h"
#include <functional>

namespace ts
{
/** The small copy the preview plays, made once at import into `proxy` (the project folder): H.264 with
    its short side 960 px (smaller sources keep their size), a keyframe every 12 frames so seeks are cheap,
    a constant `fps`, CRF 20, no sound, turned upright. HLG footage is converted to ordinary (SDR) colour.
    `progress` gets 0..1 and returns false to cancel. Nothing is left under `proxy` unless it succeeds. */
juce::Result makeProxy (const juce::File& video, const VideoInfo&, const juce::File& proxy, std::function<bool (float)> progress);
}
