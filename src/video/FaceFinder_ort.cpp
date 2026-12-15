#include "FaceFinder.h"

#if TS_HAVE_ONNXRUNTIME
 #include <onnxruntime_cxx_api.h>
#endif

// Windows and Linux: YuNet (OpenCV Zoo, MIT licence) on the ONNX Runtime the vocal remover ships.
namespace ts
{
#if TS_HAVE_ONNXRUNTIME
namespace
{
constexpr int side = 640;   // the model takes a fixed 640x640 picture; smaller ones are padded with black

/** Each place the model can be, looked at on its own: shipped with the app, installed by Setup, or
    fetched for development into third_party/models (tools/fetch-karaoke.ps1, fetch-karaoke-linux.sh). */
juce::File yunetModel()
{
    auto setup = installedFaceModel();
    auto name = setup.getFileName();
    auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);

    for (auto& f : { exe.getParentDirectory().getSiblingFile ("share").getChildFile ("tracksmith/Models").getChildFile (name),   // AppImage
                     exe.getSiblingFile ("Models").getChildFile (name),                                                     // Windows
                     setup,
                     juce::File (TS_KARAOKE_MODEL_PATH).getSiblingFile (name) })
        if (f.existsAsFile())
            return f;

    return setup;
}
}

struct FaceFinder::Impl
{
    int width = 0, height = 0;
    float scale = 1;   // picture pixels per model pixel: above 1 only for pictures bigger than 640
    std::unique_ptr<Ort::Session> session;
    Ort::MemoryInfo memory = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
    std::vector<float> input = std::vector<float> ((size_t) 3 * side * side);
};

bool FaceFinder::available() { return yunetModel().existsAsFile(); }

FaceFinder::FaceFinder (int width, int height) : impl (std::make_unique<Impl>())
{
    impl->width = width;
    impl->height = height;
    impl->scale = std::max (1.0f, (float) std::max (width, height) / (float) side);

    try
    {
        static Ort::Env env { ORT_LOGGING_LEVEL_WARNING, "tracksmith" };
        Ort::SessionOptions options;
        // A small model: a couple of threads, no busy-waiting, so playback and the UI keep theirs.
        options.SetIntraOpNumThreads (juce::jlimit (1, 4, juce::SystemStats::getNumPhysicalCpus() / 2));
        options.SetInterOpNumThreads (1);
        options.AddConfigEntry ("session.intra_op.allow_spinning", "0");
        options.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
        auto file = yunetModel();
       #if defined (_WIN32)
        impl->session = std::make_unique<Ort::Session> (env, file.getFullPathName().toWideCharPointer(), options);
       #else
        impl->session = std::make_unique<Ort::Session> (env, file.getFullPathName().toRawUTF8(), options);
       #endif
    }
    catch (...)
    {
        impl->session = nullptr;   // find() then finds nothing
    }
}

FaceFinder::~FaceFinder() = default;

std::vector<Face> FaceFinder::find (const uint8_t* bgr, int stride)
{
    if (impl->session == nullptr)
        return {};

    // Planar BGR floats 0..255 (what OpenCV's blobFromImage gives YuNet), black beyond the picture.
    auto& in = impl->input;
    std::fill (in.begin(), in.end(), 0.0f);
    constexpr size_t plane = (size_t) side * side;
    auto s = impl->scale;

    for (int y = 0; y < side && (float) y * s < (float) impl->height; ++y)
    {
        auto* row = bgr + (size_t) ((float) y * s) * (size_t) stride;

        for (int x = 0; x < side && (float) x * s < (float) impl->width; ++x)
        {
            auto* p = row + (size_t) ((float) x * s) * 3;
            auto i = (size_t) y * side + (size_t) x;
            in[i] = p[0];
            in[plane + i] = p[1];
            in[2 * plane + i] = p[2];
        }
    }

    try
    {
        const int64_t shape[] { 1, 3, side, side };
        auto tensor = Ort::Value::CreateTensor<float> (impl->memory, in.data(), in.size(), shape, 4);
        const char* inNames[] { "input" };
        const char* outNames[] { "cls_8", "cls_16", "cls_32", "obj_8", "obj_16", "obj_32", "bbox_8", "bbox_16", "bbox_32" };
        auto out = impl->session->Run (Ort::RunOptions { nullptr }, inNames, &tensor, 1, outNames, 9);

        const float* cls[3];
        const float* obj[3];
        const float* bbox[3];

        for (int i = 0; i < 3; ++i)
        {
            auto cells = (size_t) (side >> (3 + i)) * (size_t) (side >> (3 + i));

            if (out[(size_t) i].GetTensorTypeAndShapeInfo().GetElementCount() != cells
                || out[(size_t) (3 + i)].GetTensorTypeAndShapeInfo().GetElementCount() != cells
                || out[(size_t) (6 + i)].GetTensorTypeAndShapeInfo().GetElementCount() != cells * 4)
                return {};

            cls[i] = out[(size_t) i].GetTensorData<float>();
            obj[i] = out[(size_t) (3 + i)].GetTensorData<float>();
            bbox[i] = out[(size_t) (6 + i)].GetTensorData<float>();
        }

        auto faces = decodeYunet (cls, obj, bbox, side, side);

        for (auto& f : faces)
        {
            f.cx *= s;
            f.cy *= s;
            f.size *= s;
        }

        return faces;
    }
    catch (...)
    {
        return {};
    }
}

#else

struct FaceFinder::Impl {};
bool FaceFinder::available() { return false; }
FaceFinder::FaceFinder (int, int) {}
FaceFinder::~FaceFinder() = default;
std::vector<Face> FaceFinder::find (const uint8_t*, int) { return {}; }

#endif
}
