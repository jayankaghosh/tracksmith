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

/** The part of the source shown on `frame` for an outW x outH picture: the largest crop of that aspect
    that fits the source, zoomed in by 1 + framing (1.0x .. 2.0x), the face 0.30 from its top, always
    inside the source. Same-aspect output shows the whole frame at framing 0. */
CropRect cropAt (const FacePath&, int frame, int srcW, int srcH, int outW, int outH, float framing);

/** The exported picture's size: the chosen format's. */
juce::Point<int> outputSize (const VideoProject&);

/** False when the output has the source's aspect and the zoom is 1.0x: the whole picture, no crop and no
    face follow. True means the crop moves with the face (and Pick face is offered). */
bool cropsFrame (const VideoProject&);

/** The crop preview and export both use on `frame`, scaled to outputSize: the whole source when !cropsFrame. */
CropRect projectCrop (const VideoProject&, const FacePath&, int frame);

/** The Zoom readout ("1.4x"): 1 + framing, relative to the largest crop of the output's aspect that fits the source. */
float zoomOf (const VideoProject&, const FacePath&);
}
