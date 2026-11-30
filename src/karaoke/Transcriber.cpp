#include "Transcriber.h"
#include "SongDownload.h"

#if TS_HAVE_WHISPER
 #define TS_WHISPER 1
 #include <whisper.h>
#else
 #define TS_WHISPER 0
#endif

#if TS_WHISPER && defined (__linux__)
 #include <ggml-backend.h>   // Linux loads whisper.cpp's backends at run time
 #include <mutex>
#endif

namespace ts
{
bool Transcriber::isBuiltIn()
{
    return TS_WHISPER != 0;
}

juce::File Transcriber::installedModel()
{
   #if JUCE_IOS
    // The phone uses the 5-bit copy of the same model: a third of the memory, near the same accuracy.
    return toolsDir().getSiblingFile ("Models").getChildFile ("ggml-large-v3-turbo-q5_0.bin");
   #else
    return toolsDir().getSiblingFile ("Models").getChildFile ("ggml-large-v3-turbo.bin");
   #endif
}

juce::File Transcriber::modelFile()
{
    // Only the multilingual model: the small one used for tests invents lines over music.
    return installedModel();
}

std::optional<std::vector<LyricLine>> Transcriber::transcribe (const juce::AudioBuffer<float>& vocal, double rate, const juce::File& model,
                                                               const juce::String& language, const std::function<bool (float)>& progress,
                                                               juce::String& detected, juce::String& error)
{
   #if TS_WHISPER
    if (! model.existsAsFile())
    {
        error = "The lyrics-by-listening model isn't installed. Install it in Setup.";
        return std::nullopt;
    }

    // Whisper listens at 16 kHz, mono.
    constexpr double whisperRate = 16000.0;
    std::vector<float> samples ((size_t) (vocal.getNumSamples() * whisperRate / rate));
    juce::LagrangeInterpolator interp;
    interp.process (rate / whisperRate, vocal.getReadPointer (0), samples.data(), (int) samples.size());

   #if defined (__linux__)
    // The backends are libraries loaded at run time: the best CPU variant for this machine, and Vulkan
    // or CUDA when it has them. An AppImage has them beside the app; a development build in its build folder.
    static std::once_flag backendsLoaded;
    std::call_once (backendsLoaded, []
    {
        ggml_backend_load_all();
       #ifdef TS_GGML_BACKEND_DIR
        if (ggml_backend_dev_count() == 0)
            ggml_backend_load_all_from_path (TS_GGML_BACKEND_DIR);
       #endif
    });
   #endif

    auto contextParams = whisper_context_default_params();
    contextParams.use_gpu = true;
    std::unique_ptr<whisper_context, decltype (&whisper_free)> ctx (whisper_init_from_file_with_params (model.getFullPathName().toRawUTF8(), contextParams),
                                                                     &whisper_free);

    if (ctx == nullptr)
    {
        error = "The lyrics-by-listening model couldn't be loaded.";
        return std::nullopt;
    }

    struct State
    {
        const std::function<bool (float)>* progress;
        bool stopped = false;
    } state { &progress };

    auto languageCode = language.toStdString();
    // Beam search listens more carefully; no context stops one misheard line from leading the next astray.
    auto params = whisper_full_default_params (WHISPER_SAMPLING_BEAM_SEARCH);
    params.beam_search.beam_size = 5;
    params.no_context = true;
    params.language = languageCode.empty() ? "auto" : languageCode.c_str();
    params.translate = false;
    params.print_progress = params.print_realtime = params.print_timestamps = params.print_special = false;
    params.suppress_blank = true;
    params.no_speech_thold = 0.6f;
    params.n_threads = juce::jmax (1, juce::SystemStats::getNumPhysicalCpus() / 2);   // the audio engine keeps the rest
    params.progress_callback = [] (whisper_context*, whisper_state*, int percent, void* user)
    {
        auto* st = static_cast<State*> (user);
        if (! (*st->progress) (percent / 100.0f))
            st->stopped = true;
    };
    params.progress_callback_user_data = &state;
    params.abort_callback = [] (void* user) { return static_cast<State*> (user)->stopped; };
    params.abort_callback_user_data = &state;

    if (! progress (0.0f) || whisper_full (ctx.get(), params, samples.data(), (int) samples.size()) != 0 || state.stopped)
    {
        if (! state.stopped)
            error = "Whisper couldn't listen to this song.";
        return std::nullopt;
    }

    detected = whisper_lang_str (whisper_full_lang_id (ctx.get()));
    std::vector<LyricLine> lines;

    for (int i = 0; i < whisper_full_n_segments (ctx.get()); ++i)
    {
        auto text = juce::String::fromUTF8 (whisper_full_get_segment_text (ctx.get(), i)).trim();

        // Whisper writes non-speech as [Music], (singing), ♪ and the like.
        if (text.isEmpty() || text.startsWithChar ('[') || text.startsWithChar ('(') || text.containsOnly (juce::CharPointer_UTF8 ("\xe2\x99\xaa\xe2\x99\xab .")))
            continue;

        lines.push_back ({ whisper_full_get_segment_t0 (ctx.get(), i) / 100.0, text });   // centiseconds
    }

    // Whisper's lines start early (from the quiet before a phrase): start them where the voice does,
    // and leave out what it heard where nobody sings.
    snapToSinging (lines, vocal, rate);
    return keepSungLines (lines, vocal, rate);
   #else
    juce::ignoreUnused (vocal, rate, model, language, progress, detected);
    error = "This build doesn't include lyrics by listening.";
    return std::nullopt;
   #endif
}
}
