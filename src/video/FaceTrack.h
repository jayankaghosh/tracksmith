#pragma once

#include "FaceFinder.h"
#include "VideoProject.h"

namespace ts
{
/** The followed face's centre on every frame (smoothed, gaps filled) and one face size for the clip. */
struct FacePath
{
    std::vector<float> cx, cy;
    float size = 0;
};

/** Follows one face through `faces` (one list per frame, source pixels). It starts from the marked
    face (the one nearest the mark on the marked frame) or, with no mark, the largest face in the first
    10 % of frames. Detections are linked into tracklets, tracklets into people; the marked person is
    followed, and anyone ever seen in the same frame as them is never taken. Frames without them are
    filled by easing between the frames either side; then the path is smoothed with a Gaussian of
    `smoothSeconds`. */
FacePath followFace (const std::vector<std::vector<Face>>& faces, const FaceMark& mark, double fps,
                     int width, int height, double smoothSeconds = 0.6);

struct CropRect
{
    float x, y, w, h;
};

/** The part of the source shown on `frame` for an outW x outH picture: the face fills
    0.12 + 0.16 * framing of its height, 0.30 from the top, never zoomed past 2x, always inside the
    source. Same-shape output (landscape) shows the whole frame at framing 0. */
CropRect cropAt (const FacePath&, int frame, int srcW, int srcH, int outW, int outH, float framing);

/** The exported picture's size: Vertical 1080x1920; Keep original the source's shape, at most 1920 on
    its long side, even sizes. */
juce::Point<int> outputSize (const VideoProject&);

/** False in Keep original at zoom 1.0x (framing 0): the whole picture, no crop and no face follow. */
bool cropsFrame (const VideoProject&);

/** The crop preview and export both use on `frame` (the whole source when !cropsFrame). */
CropRect projectCrop (const VideoProject&, const FacePath&, int frame);

/** How far the crop zooms in, for the Zoom readout: the tallest crop of the output's shape over the crop's height. */
float zoomOf (const VideoProject&, const FacePath&);
}
