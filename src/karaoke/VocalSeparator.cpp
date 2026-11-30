#include "VocalSeparator.h"
#include "SongDownload.h"

#define TS_KARAOKE_ML TS_HAVE_ONNXRUNTIME

#if TS_KARAOKE_ML
 #include <onnxruntime_cxx_api.h>
#endif

#if JUCE_ANDROID
 #include <sys/system_properties.h>
#endif

namespace ts
{
bool VocalSeparator::separate (const juce::AudioBuffer<float>& mix, juce::AudioBuffer<float>& vocals, const Model& model,
                               std::function<bool (float)> progress)
{
    auto total = mix.getNumSamples();
    vocals.setSize (2, total);
    vocals.clear();

    if (total == 0 || ! model)
        return model != nullptr;

    constexpr int overlap = segmentLength / 4, stride = segmentLength - overlap;
    auto chunks = juce::jmax (1, (total + stride - 1) / stride);

    // Linear fades over the overlap; never quite zero, so every sample has some weight.
    std::vector<float> window ((size_t) segmentLength, 1.0f);
    for (int i = 0; i < overlap; ++i)
    {
        auto w = (float) (i + 1) / (float) (overlap + 1);
        window[(size_t) i] = w;
        window[(size_t) (segmentLength - 1 - i)] = w;
    }

    std::vector<float> weight ((size_t) total, 0.0f);
    std::vector<float> inL ((size_t) segmentLength), inR ((size_t) segmentLength), outL ((size_t) segmentLength), outR ((size_t) segmentLength);
    auto* srcR = mix.getReadPointer (mix.getNumChannels() > 1 ? 1 : 0);

    for (int c = 0; c < chunks; ++c)
    {
        if (progress && ! progress ((float) c / (float) chunks))
            return false;

        auto start = c * stride;
        auto length = juce::jmin (segmentLength, total - start);

        std::fill (inL.begin(), inL.end(), 0.0f);
        std::fill (inR.begin(), inR.end(), 0.0f);
        // The model takes the audio as it is (-1..1), as its reference code feeds it.
        std::copy (mix.getReadPointer (0) + start, mix.getReadPointer (0) + start + length, inL.begin());
        std::copy (srcR + start, srcR + start + length, inR.begin());

        if (! model (inL.data(), inR.data(), segmentLength, outL.data(), outR.data()))
            return false;

        for (int i = 0; i < length; ++i)
        {
            auto w = window[(size_t) i];
            vocals.addSample (0, start + i, outL[(size_t) i] * w);
            vocals.addSample (1, start + i, outR[(size_t) i] * w);
            weight[(size_t) (start + i)] += w;
        }
    }

    for (int i = 0; i < total; ++i)
    {
        auto w = juce::jmax (1.0e-8f, weight[(size_t) i]);
        vocals.setSample (0, i, vocals.getSample (0, i) / w);
        vocals.setSample (1, i, vocals.getSample (1, i) / w);
    }

    if (progress)
        progress (1.0f);

    return true;
}

// The iPhone app has its own (ios/src/VocalSeparatorIOS.cpp): its model sits in the app bundle and
// runs on the Neural Engine through Core ML.
#if ! JUCE_IOS
juce::File VocalSeparator::modelFile()
{
    auto name = juce::File (TS_KARAOKE_MODEL_PATH).getFileName();

   #if JUCE_ANDROID
    // Too big for the APK: the phone app downloads it into its own storage the first time.
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Models").getChildFile (name);
   #else
   #if JUCE_LINUX
    // An AppImage keeps it in usr/share/tracksmith/Models, beside usr/bin where the app is.
    auto inApp = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory()
                     .getSiblingFile ("share").getChildFile ("tracksmith/Models").getChildFile (name);
   #else
    auto inApp = juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                     .getChildFile ("Contents/Resources/Models").getChildFile (name);
   #endif

    if (inApp.existsAsFile())
        return inApp;

    // Windows: in Models next to the exe.
    if (auto besideExe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile ("Models").getChildFile (name);
        besideExe.existsAsFile())
        return besideExe;

    // Installed by Setup when this copy of the app came without it.
    if (auto installed = toolsDir().getSiblingFile ("Models").getChildFile (name); installed.existsAsFile())
        return installed;

    return juce::File (TS_KARAOKE_MODEL_PATH);
   #endif
}

bool VocalSeparator::isAvailable()
{
   #if TS_KARAOKE_ML
    return modelFile().existsAsFile();
   #else
    return false;
   #endif
}

VocalSeparator::Model VocalSeparator::loadModel (const juce::File& file, juce::String& error)
{
   #if TS_KARAOKE_ML
    try
    {
        // One runtime environment for the whole app, as ONNX Runtime recommends.
        static Ort::Env env { ORT_LOGGING_LEVEL_WARNING, "tracksmith" };

        struct Runner
        {
            std::unique_ptr<Ort::Session> session;
            Ort::MemoryInfo memory = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
            std::vector<float> input, output;
        };

        auto runner = std::make_shared<Runner>();
        Ort::SessionOptions options;
        // Half the cores and no busy-waiting: the audio engine keeps the rest, so playback never stutters.
        options.SetIntraOpNumThreads (juce::jmax (1, juce::SystemStats::getNumPhysicalCpus() / 2));
        options.SetInterOpNumThreads (1);
        options.AddConfigEntry ("session.intra_op.allow_spinning", "0");
       #if JUCE_ANDROID
        // Measured preparing a 3-minute song (emulator, 3 GB):
        //   graph optimized:                  killed for memory (3.5 GB peak on the Mac)
        //   not optimized:                    2.1 GB peak, 130 s
        //   not optimized, no memory pattern: 1.4 GB peak, 168 s
        //   ...and no memory arena:           1.2 GB peak, 248 s
        options.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_DISABLE_ALL);
        options.DisableMemPattern();

        // The emulator on an M4 Mac lists the CPU's SME, which ONNX Runtime's KleidiAI kernels then use, but can't run it.
        if (char qemu[PROP_VALUE_MAX] {}; __system_property_get ("ro.boot.qemu", qemu) > 0 && qemu[0] == '1')
            options.AddConfigEntry ("mlas.disable_kleidiai", "1");
       #else
        options.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
       #endif
       #if JUCE_LINUX
        // An NVIDIA card does this many times faster. Without one, or without CUDA and cuDNN installed,
        // the CUDA provider can't load and the CPU does it.
        try
        {
            auto gpu = options.Clone();
            gpu.AppendExecutionProvider_CUDA (OrtCUDAProviderOptions {});
            runner->session = std::make_unique<Ort::Session> (env, file.getFullPathName().toRawUTF8(), gpu);
        }
        catch (...) {}

        if (runner->session == nullptr)
       #endif
       #if defined (_WIN32)
        // ONNX Runtime takes wide paths on Windows (ORTCHAR_T is wchar_t).
        runner->session = std::make_unique<Ort::Session> (env, file.getFullPathName().toWideCharPointer(), options);
       #else
        runner->session = std::make_unique<Ort::Session> (env, file.getFullPathName().toRawUTF8(), options);
       #endif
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
    error = "This build doesn't include the vocal model (run tools/fetch-karaoke.sh and build again).";
    return {};
   #endif
}

#endif

namespace
{
    SeparationResult separateSongFileUnguarded (const juce::File& song, const juce::File& backingOut, const juce::File& vocalsOut,
                                                const VocalSeparator::Model& model, std::function<bool (float)> progress)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (song));

        if (reader == nullptr || reader->lengthInSamples <= 0)
            return { false, "That file couldn't be read as audio." };

        if (reader->lengthInSamples > (juce::int64) (reader->sampleRate * 60.0 * 20.0))
            return { false, "That song is over 20 minutes long." };

        // Read, make it stereo and bring it to the model's 44.1 kHz; the original is let go straight after.
        juce::AudioBuffer<float> mix;
        {
            auto length = (int) reader->lengthInSamples;
            juce::AudioBuffer<float> original ((int) juce::jlimit (1u, 2u, reader->numChannels), length);
            reader->read (&original, 0, length, 0, true, original.getNumChannels() > 1);

            auto ratio = reader->sampleRate / VocalSeparator::modelRate;
            auto outLength = (int) std::lround (length / ratio);
            mix.setSize (2, outLength);

            for (int ch = 0; ch < 2; ++ch)
            {
                auto* src = original.getReadPointer (juce::jmin (ch, original.getNumChannels() - 1));

                if (std::abs (ratio - 1.0) < 1.0e-9)
                    mix.copyFrom (ch, 0, src, juce::jmin (length, outLength));
                else
                    juce::WindowedSincInterpolator().process (ratio, src, mix.getWritePointer (ch), outLength, length, 0);   // filtered: no aliasing
            }
        }

        reader = nullptr;
        juce::AudioBuffer<float> vocals;

        if (! VocalSeparator::separate (mix, vocals, model, progress))
            return { false, progress ? "Stopped." : "The vocal model couldn't process this song." };

        // The backing is what is left: worked out in place, so no third full-length copy.
        for (int ch = 0; ch < 2; ++ch)
            mix.addFrom (ch, 0, vocals, ch, 0, mix.getNumSamples(), -1.0f);

        auto write = [] (const juce::File& f, const juce::AudioBuffer<float>& b)
        {
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> stream (f.createOutputStream());
            auto writer = stream == nullptr ? nullptr
                        : wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (VocalSeparator::modelRate)
                                                                                      .withNumChannels (2).withBitsPerSample (24));
            return writer != nullptr && writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        };

        if (! write (backingOut, mix) || ! write (vocalsOut, vocals))
            return { false, "The separated tracks couldn't be saved (is the disk full?)." };

        return { true, {} };
    }
}

SeparationResult separateSongFile (const juce::File& song, const juce::File& backingOut, const juce::File& vocalsOut,
                                   const VocalSeparator::Model& model, std::function<bool (float)> progress)
{
    try
    {
        return separateSongFileUnguarded (song, backingOut, vocalsOut, model, std::move (progress));
    }
    catch (const std::bad_alloc&)
    {
        return { false, "Not enough memory for a song this long." };
    }
    catch (...)
    {
        return { false, "Something went wrong while separating the song." };
    }
}
}
