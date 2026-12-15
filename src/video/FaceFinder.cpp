#include "FaceFinder.h"
#include "karaoke/SongDownload.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ts
{
juce::File installedFaceModel()
{
    return toolsDir().getSiblingFile ("Models").getChildFile ("face_detection_yunet_2023mar.onnx");
}

std::vector<Face> decodeYunet (const float* const cls[3], const float* const obj[3], const float* const bbox[3],
                               int padW, int padH, float threshold, float nms)
{
    struct Box { float x, y, w, h, score; };
    std::vector<Box> boxes;
    constexpr int strides[] { 8, 16, 32 };

    // What OpenCV's FaceDetectorYN does with the 2023 model's output.
    for (int s = 0; s < 3; ++s)
    {
        auto stride = strides[s], cols = padW / stride, rows = padH / stride;

        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c)
            {
                auto i = (size_t) (r * cols + c);
                auto score = std::sqrt (juce::jlimit (0.0f, 1.0f, cls[s][i]) * juce::jlimit (0.0f, 1.0f, obj[s][i]));

                if (score < threshold)
                    continue;

                auto* b = bbox[s] + i * 4;
                auto w = std::exp (b[2]) * (float) stride, h = std::exp (b[3]) * (float) stride;
                boxes.push_back ({ ((float) c + b[0]) * (float) stride - w / 2, ((float) r + b[1]) * (float) stride - h / 2, w, h, score });
            }
    }

    std::stable_sort (boxes.begin(), boxes.end(), [] (auto& a, auto& b) { return a.score > b.score; });
    std::vector<Face> faces;
    std::vector<Box> keptBoxes;

    for (auto& b : boxes)
    {
        auto overlaps = std::any_of (keptBoxes.begin(), keptBoxes.end(), [&] (const Box& k)
        {
            auto iw = std::min (b.x + b.w, k.x + k.w) - std::max (b.x, k.x);
            auto ih = std::min (b.y + b.h, k.y + k.h) - std::max (b.y, k.y);
            auto inter = std::max (0.0f, iw) * std::max (0.0f, ih);
            return inter > nms * (b.w * b.h + k.w * k.h - inter);
        });

        if (! overlaps)
        {
            keptBoxes.push_back (b);
            faces.push_back ({ b.x + b.w / 2, b.y + b.h / 2, b.h, b.score });
        }
    }

    return faces;
}

namespace
{
juce::StringArray hardwareDecoding()
{
   #if JUCE_MAC
    return { "-hwaccel", "videotoolbox" };
   #elif JUCE_WINDOWS
    return { "-hwaccel", "d3d11va" };
   #else
    return { "-hwaccel", "auto" };   // VAAPI or CUDA when the machine has one; ffmpeg falls back to software
   #endif
}

constexpr char magic[] = "TSFACES1";
}

std::optional<std::vector<std::vector<Face>>> findFacesInVideo (const juce::File& video, const VideoInfo& info,
                                                                std::function<bool (float)> keepGoing)
{
    if (! FaceFinder::available() || info.width <= 0 || info.height <= 0 || info.fps <= 0)
        return std::nullopt;

    // A copy at most 480 px on its long side, even sizes (the script's even_fit).
    auto k = std::min (1.0, 480.0 / std::max (info.width, info.height));
    auto w = (int) (info.width * k) / 2 * 2, h = (int) (info.height * k) / 2 * 2;

    auto args = hardwareDecoding();
    args.addArray ({ "-v", "error", "-nostats", "-i", video.getFullPathName(), "-an", "-sn",
                     "-vf", "fps=" + juce::String (info.fps, 6) + ",scale=" + juce::String (w) + ":" + juce::String (h) + ":flags=area",
                     "-f", "rawvideo", "-pix_fmt", "bgr24", "pipe:1" });

    FfmpegJob job;

    if (! job.start (args, true))
        return std::nullopt;

    FaceFinder finder (w, h);
    std::vector<uint8_t> frame ((size_t) w * (size_t) h * 3);
    std::vector<std::vector<Face>> faces;
    auto expected = std::max (1.0, info.duration * info.fps);
    auto toSourceX = (float) info.width / (float) w, toSourceY = (float) info.height / (float) h;

    for (;;)
    {
        size_t held = 0;

        while (held < frame.size())
        {
            auto n = job.readSome (frame.data() + held, (int) (frame.size() - held));

            if (n <= 0)
                break;

            held += (size_t) n;
        }

        if (held < frame.size())
            break;

        auto& found = faces.emplace_back (finder.find (frame.data(), w * 3));

        for (auto& f : found)
        {
            f.cx *= toSourceX;
            f.cy *= toSourceY;
            f.size *= toSourceY;
        }

        if (keepGoing && ! keepGoing ((float) std::min (0.99, (double) faces.size() / expected)))
        {
            job.kill();
            return std::nullopt;
        }
    }

    // ffmpeg gave up part way (a damaged file): a short list would misplace the crop for the rest.
    if (faces.empty() || (double) faces.size() < 0.9 * expected)
        return std::nullopt;

    if (keepGoing)
        keepGoing (1.0f);

    return faces;
}

juce::Result saveFaces (const juce::File& file, const std::vector<std::vector<Face>>& faces)
{
    juce::TemporaryFile temp (file);

    {
        juce::FileOutputStream out (temp.getFile());

        if (! out.openedOk())
            return juce::Result::fail ("Couldn't save the faces");

        out.write (magic, 8);
        out.writeInt ((int) faces.size());

        for (auto& frame : faces)
        {
            out.writeInt ((int) frame.size());

            for (auto& f : frame)
                for (auto v : { f.cx, f.cy, f.size, f.score })
                    out.writeFloat (v);
        }

        out.flush();

        if (out.getStatus().failed())
            return juce::Result::fail ("Couldn't save the faces");
    }

    return temp.overwriteTargetFileWithTemporary() ? juce::Result::ok() : juce::Result::fail ("Couldn't save the faces");
}

std::optional<std::vector<std::vector<Face>>> loadFaces (const juce::File& file)
{
    juce::MemoryBlock data;

    if (! file.loadFileAsData (data) || data.getSize() < 12 || std::memcmp (data.getData(), magic, 8) != 0)
        return std::nullopt;

    juce::MemoryInputStream in (data, false);
    in.skipNextBytes (8);
    auto frames = in.readInt();

    if (frames < 0 || (juce::int64) frames * 4 > in.getNumBytesRemaining())
        return std::nullopt;

    std::vector<std::vector<Face>> faces ((size_t) frames);

    for (auto& frame : faces)
    {
        auto count = in.getNumBytesRemaining() >= 4 ? in.readInt() : -1;

        if (count < 0 || (juce::int64) count * 16 > in.getNumBytesRemaining())
            return std::nullopt;

        frame.resize ((size_t) count);

        for (auto& f : frame)
        {
            f.cx = in.readFloat();
            f.cy = in.readFloat();
            f.size = in.readFloat();
            f.score = in.readFloat();
        }
    }

    if (! in.isExhausted())
        return std::nullopt;

    return faces;
}
}
