#pragma once

#include "Ffmpeg.h"
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace ts
{
/** One face in a picture: its centre and box height in source pixels, and how sure the finder is. */
struct Face
{
    float cx, cy, size;
    float score;
};

/** Finds faces in bgr24 pictures of one size: Vision on the Mac, YuNet on ONNX Runtime on Windows and
    Linux (box sizes match between the two). One per job; not shared between threads. */
class FaceFinder
{
public:
    /** False where this build or this machine can't find faces (no ONNX Runtime or no model). */
    static bool available();

    explicit FaceFinder (int width, int height);
    ~FaceFinder();

    /** Every face scoring at least 0.6, overlapping ones merged. */
    std::vector<Face> find (const uint8_t* bgr, int stride);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

/** YuNet's raw output for one padW x padH input, per stride 8, 16 and 32: `cls` and `obj` (one value
    per grid cell, row by row) and `bbox` (four per cell). Faces scoring at least `threshold`
    (sqrt (cls * obj)), after non-maximum suppression at `nms` overlap, in input pixels. */
std::vector<Face> decodeYunet (const float* const cls[3], const float* const obj[3], const float* const bbox[3],
                               int padW, int padH, float threshold = 0.6f, float nms = 0.3f);

/** Finds the faces on every frame of `video`, decoded by ffmpeg at 480 px and streamed (only the face
    lists are kept). `keepGoing` gets 0..1 and returns false to stop. Nothing when stopped, when ffmpeg
    can't read the file or when faces can't be found here. */
std::optional<std::vector<std::vector<Face>>> findFacesInVideo (const juce::File& video, const VideoInfo&,
                                                                std::function<bool (float progress)> keepGoing);

/** The face lists as a small binary file, written whole or not at all. */
juce::Result saveFaces (const juce::File&, const std::vector<std::vector<Face>>&);
std::optional<std::vector<std::vector<Face>>> loadFaces (const juce::File&);
}
