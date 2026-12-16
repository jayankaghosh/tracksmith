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

/** Windows and Linux: where Setup puts the YuNet face model (the Models folder beside Tracksmith's tools),
    for a copy of the app that came without it. Its download is pinned by `faceModelUrl` and `faceModelSha256`. */
juce::File installedFaceModel();
inline constexpr const char* faceModelUrl = "https://github.com/opencv/opencv_zoo/raw/f12e12798e8314f7c074a6656816c048dcc95b7a/models/face_detection_yunet/face_detection_yunet_2023mar.onnx";
inline constexpr const char* faceModelSha256 = "8f2383e4dd3cfbb4553ea8718107fc0423210dc964f9f4280604804ed2552fa4";

/** YuNet's raw output for one padW x padH input, per stride 8, 16 and 32: `cls` and `obj` (one value
    per grid cell, row by row) and `bbox` (four per cell). Faces scoring at least `threshold`
    (sqrt (cls * obj)), after non-maximum suppression at `nms` overlap, in input pixels. */
std::vector<Face> decodeYunet (const float* const cls[3], const float* const obj[3], const float* const bbox[3],
                               int padW, int padH, float threshold = 0.6f, float nms = 0.3f);

/** Finds the faces on every frame of `video`, decoded by ffmpeg at 480 px and streamed (only the face
    lists are kept). `keepGoing` gets 0..1 and returns false to stop. Nothing when stopped, when ffmpeg
    can't read the file (or stops before 90 % of its frames) or when faces can't be found here. */
std::optional<std::vector<std::vector<Face>>> findFacesInVideo (const juce::File& video, const VideoInfo&,
                                                                std::function<bool (float progress)> keepGoing);

/** The face lists as a small binary file, written whole or not at all. */
juce::Result saveFaces (const juce::File&, const std::vector<std::vector<Face>>&);
std::optional<std::vector<std::vector<Face>>> loadFaces (const juce::File&);
}
