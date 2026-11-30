// The vocal remover on iPhone: the same model as on the Mac, read from the app bundle, run by ONNX Runtime
// for iOS on the CPU.
//
// Measured with this model (one 7.8 s chunk, 2 threads):
//   graph optimizations on:   4.8 GB peak (most of it at load), 1.1 s
//   graph optimizations off:  1.5 GB peak, 1.7 s
//   Core ML (Neural Engine):  4.8 GB peak, 54 s
// An iPhone gives one app about half its memory (3 GB on a 6 GB phone) and ends it without a word
// beyond that, so the phone runs the model as it is: a little slower, a third of the memory.
#include "karaoke/VocalSeparator.h"

#if TS_HAVE_ONNXRUNTIME
 #include <onnxruntime_cxx_api.h>
#endif

namespace ts
{
juce::File VocalSeparator::modelFile()
{
    // iOS app bundles are flat: resources sit beside the executable.
    return juce::File::getSpecialLocation (juce::File::currentApplicationFile)
               .getChildFile (juce::File (TS_KARAOKE_MODEL_PATH).getFileName());
}

bool VocalSeparator::isAvailable()
{
   #if TS_HAVE_ONNXRUNTIME
    return modelFile().existsAsFile();
   #else
    return false;
   #endif
}

VocalSeparator::Model VocalSeparator::loadModel (const juce::File& file, juce::String& error)
{
   #if TS_HAVE_ONNXRUNTIME
    try
    {
        static Ort::Env env { ORT_LOGGING_LEVEL_WARNING, "tracksmith" };

        struct Runner
        {
            std::unique_ptr<Ort::Session> session;
            Ort::MemoryInfo memory = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
            std::vector<float> input, output;
        };

        auto runner = std::make_shared<Runner>();
        Ort::SessionOptions options;
        // Two threads, no busy-waiting: the audio engine and the UI keep the rest of the phone.
        options.SetIntraOpNumThreads (2);
        options.SetInterOpNumThreads (1);
        options.AddConfigEntry ("session.intra_op.allow_spinning", "0");
        options.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_DISABLE_ALL);
        runner->session = std::make_unique<Ort::Session> (env, file.getFullPathName().toRawUTF8(), options);
        runner->input.resize ((size_t) 2 * segmentLength);
        runner->output.resize ((size_t) 4 * 2 * segmentLength);

        return [runner] (const float* l, const float* r, int n, float* vl, float* vr)
        {
            if (n != segmentLength)
                return false;

            std::copy (l, l + n, runner->input.begin());
            std::copy (r, r + n, runner->input.begin() + n);

            try
            {
                const int64_t inShape[] { 1, 2, segmentLength };
                const int64_t outShape[] { 1, 4, 2, segmentLength };
                auto in = Ort::Value::CreateTensor<float> (runner->memory, runner->input.data(), runner->input.size(), inShape, 3);
                auto out = Ort::Value::CreateTensor<float> (runner->memory, runner->output.data(), runner->output.size(), outShape, 4);
                const char* inNames[] { "mix" };
                const char* outNames[] { "stems" };
                runner->session->Run (Ort::RunOptions { nullptr }, inNames, &in, 1, outNames, &out, 1);
            }
            catch (...)
            {
                return false;
            }

            // Stems are drums, bass, other, vocals; only vocals is this model's real output.
            auto* vocals = runner->output.data() + (size_t) 3 * 2 * segmentLength;
            std::copy (vocals, vocals + n, vl);
            std::copy (vocals + n, vocals + 2 * n, vr);
            return true;
        };
    }
    catch (const std::exception& e)
    {
        error = e.what();
        return {};
    }
    catch (...)
    {
        error = "The vocal model couldn't be loaded.";
        return {};
    }
   #else
    juce::ignoreUnused (file);
    error = "This build doesn't include the vocal model (run tools/fetch-ios.sh and build again).";
    return {};
   #endif
}
}
