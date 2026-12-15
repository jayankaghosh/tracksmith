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
    10 % of frames, and keeps to it frame by frame: the nearest face of a similar size close enough to
    where it was. Frames without it are filled by easing between the frames either side; then the path
    is smoothed with a Gaussian of `smoothSeconds`. */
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
}
