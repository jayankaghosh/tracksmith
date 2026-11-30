#include "Jobs.h"
#include "karaoke/VocalSeparator.h"
#include "karaoke/VocalMatch.h"
#include "core/Loudness.h"
#include "effects/Registry.h"
#include <lame.h>
#include <fcntl.h>
#include <unistd.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>

namespace ts::mobile
{
Job::Job (const juce::String& name, Work w, Done d)
    : juce::Thread (name), work (std::move (w)), done (std::move (d))
{
    startThread (juce::Thread::Priority::normal);
}

Job::~Job()
{
    alive->store (false);
    stopThread (30000);
}

juce::String Job::status() const
{
    const juce::ScopedLock sl (statusLock);
    return statusText;
}

bool Job::report (float p, const juce::String& s)
{
    fraction.store (juce::jlimit (0.0f, 1.0f, p));

    if (s.isNotEmpty())
    {
        const juce::ScopedLock sl (statusLock);
        statusText = s;
    }

    return ! threadShouldExit();
}

void Job::run()
{
    juce::String error;

    try
    {
        error = work (*this);
    }
    catch (const std::bad_alloc&)
    {
        error = "The phone ran out of memory for this.";
    }
    catch (...)
    {
        error = "Something went wrong.";
    }

    if (threadShouldExit() && error.isEmpty())
        error = "Stopped.";

    juce::MessageManager::callAsync ([flag = alive, d = done, error]
    {
        if (flag->load() && d)
            d (error);
    });
}

//==============================================================================
namespace
{
    bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
    {
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (f.createOutputStream());
        juce::WavAudioFormat wav;
        auto writer = stream == nullptr ? nullptr
                    : wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate)
                                                       .withNumChannels (b.getNumChannels()).withBitsPerSample (24));
        return writer != nullptr && writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    /** A WAV read whole, at `rate` (resampled with a windowed sinc when it differs). Mono when asked. */
    std::optional<juce::AudioBuffer<float>> readWav (const juce::File& f, double rate, bool mono = false)
    {
        juce::WavAudioFormat wav;
        auto stream = f.createInputStream();
        std::unique_ptr<juce::AudioFormatReader> reader (stream != nullptr ? wav.createReaderFor (stream.release(), true) : nullptr);

        if (reader == nullptr)
            return {};

        auto length = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> in ((int) juce::jlimit (1u, 2u, reader->numChannels), length);
        reader->read (&in, 0, length, 0, true, true);

        if (mono && in.getNumChannels() > 1)
        {
            in.addFrom (0, 0, in, 1, 0, length);
            in.applyGain (0, 0, length, 0.5f);
            in.setSize (1, length, true);
        }

        if (std::abs (reader->sampleRate - rate) < 1.0)
            return in;

        auto ratio = reader->sampleRate / rate;
        auto outLength = (int) std::lround (length / ratio);
        juce::AudioBuffer<float> out (in.getNumChannels(), outLength);

        for (int ch = 0; ch < in.getNumChannels(); ++ch)
            juce::WindowedSincInterpolator().process (ratio, in.getReadPointer (ch), out.getWritePointer (ch), outLength, length, 0);

        return out;
    }

    /** A WAV brought to `rate`, written as `out` (renamed when it's already there). */
    bool convertWav (const juce::File& in, const juce::File& out, double rate)
    {
        auto b = readWav (in, rate);
        auto ok = b.has_value() && writeWav (out, *b, rate);
        in.deleteFile();
        return ok;
    }
}

juce::String decodeToWav (const juce::File& in, const juce::File& outWav, const std::function<bool (float)>& progress)
{
    auto fd = ::open (in.getFullPathName().toRawUTF8(), O_RDONLY);

    if (fd < 0)
        return "That file couldn't be opened.";

    const juce::ScopeGuard closeFd { [fd] { ::close (fd); } };
    std::unique_ptr<AMediaExtractor, decltype (&AMediaExtractor_delete)> extractor (AMediaExtractor_new(), AMediaExtractor_delete);

    if (AMediaExtractor_setDataSourceFd (extractor.get(), fd, 0, in.getSize()) != AMEDIA_OK)
        return "That file isn't a song the phone can play.";

    int track = -1;
    const char* mime = nullptr;
    juce::int64 durationUs = 0;

    for (size_t i = 0; i < AMediaExtractor_getTrackCount (extractor.get()) && track < 0; ++i)
    {
        std::unique_ptr<AMediaFormat, decltype (&AMediaFormat_delete)> format (AMediaExtractor_getTrackFormat (extractor.get(), i), AMediaFormat_delete);

        if (AMediaFormat_getString (format.get(), AMEDIAFORMAT_KEY_MIME, &mime) && juce::String (mime).startsWith ("audio/"))
        {
            track = (int) i;
            int64_t d = 0;
            AMediaFormat_getInt64 (format.get(), AMEDIAFORMAT_KEY_DURATION, &d);
            durationUs = d;
        }
    }

    if (track < 0)
        return "That file has no sound in it.";

    std::unique_ptr<AMediaFormat, decltype (&AMediaFormat_delete)> format (AMediaExtractor_getTrackFormat (extractor.get(), (size_t) track), AMediaFormat_delete);
    AMediaFormat_getString (format.get(), AMEDIAFORMAT_KEY_MIME, &mime);
    AMediaExtractor_selectTrack (extractor.get(), (size_t) track);

    std::unique_ptr<AMediaCodec, decltype (&AMediaCodec_delete)> codec (AMediaCodec_createDecoderByType (mime), AMediaCodec_delete);

    if (codec == nullptr || AMediaCodec_configure (codec.get(), format.get(), nullptr, nullptr, 0) != AMEDIA_OK
        || AMediaCodec_start (codec.get()) != AMEDIA_OK)
        return "The phone can't decode this kind of file.";

    const juce::ScopeGuard stopCodec { [&] { AMediaCodec_stop (codec.get()); } };

    int32_t rate = 44100, channels = 2, encoding = 2;   // 2 = 16-bit PCM, 4 = float
    AMediaFormat_getInt32 (format.get(), AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate);
    AMediaFormat_getInt32 (format.get(), AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channels);

    outWav.deleteFile();
    std::unique_ptr<juce::AudioFormatWriter> writer;
    juce::AudioBuffer<float> block;
    bool inputDone = false, outputDone = false;
    int idle = 0;

    while (! outputDone)
    {
        if (! inputDone)
        {
            auto index = AMediaCodec_dequeueInputBuffer (codec.get(), 5000);

            if (index >= 0)
            {
                size_t capacity = 0;
                auto* buffer = AMediaCodec_getInputBuffer (codec.get(), (size_t) index, &capacity);
                auto size = AMediaExtractor_readSampleData (extractor.get(), buffer, capacity);

                if (size < 0)
                {
                    AMediaCodec_queueInputBuffer (codec.get(), (size_t) index, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
                    inputDone = true;
                }
                else
                {
                    auto time = AMediaExtractor_getSampleTime (extractor.get());
                    AMediaCodec_queueInputBuffer (codec.get(), (size_t) index, 0, (size_t) size, (uint64_t) juce::jmax ((int64_t) 0, time), 0);
                    AMediaExtractor_advance (extractor.get());

                    if (progress && durationUs > 0 && ! progress ((float) time / (float) durationUs))
                        return "Stopped.";
                }
            }
        }

        AMediaCodecBufferInfo info {};
        auto out = AMediaCodec_dequeueOutputBuffer (codec.get(), &info, 5000);

        if (out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED)
        {
            std::unique_ptr<AMediaFormat, decltype (&AMediaFormat_delete)> f (AMediaCodec_getOutputFormat (codec.get()), AMediaFormat_delete);
            AMediaFormat_getInt32 (f.get(), AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate);
            AMediaFormat_getInt32 (f.get(), AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channels);
            AMediaFormat_getInt32 (f.get(), "pcm-encoding", &encoding);
            continue;
        }

        if (out < 0)
        {
            // Nothing for a long while after the input ended: the decoder is finished.
            if (inputDone && ++idle > 400)
                break;

            continue;
        }

        idle = 0;
        size_t size = 0;
        auto* data = AMediaCodec_getOutputBuffer (codec.get(), (size_t) out, &size);
        auto bytesPerSample = encoding == 4 ? 4 : 2;
        auto frames = channels > 0 ? (int) (info.size / (bytesPerSample * channels)) : 0;

        if (data != nullptr && frames > 0)
        {
            if (writer == nullptr)
            {
                std::unique_ptr<juce::OutputStream> stream (outWav.createOutputStream());
                juce::WavAudioFormat wav;
                writer = stream == nullptr ? nullptr
                       : wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate)
                                                          .withNumChannels (juce::jmin (2, channels)).withBitsPerSample (24));
                if (writer == nullptr)
                    return "The decoded song couldn't be saved (is the phone's storage full?).";
            }

            block.setSize (juce::jmin (2, channels), frames, false, false, true);
            auto* bytes = data + info.offset;

            for (int ch = 0; ch < block.getNumChannels(); ++ch)
            {
                auto* dest = block.getWritePointer (ch);

                for (int i = 0; i < frames; ++i)
                    dest[i] = encoding == 4 ? reinterpret_cast<const float*> (bytes)[i * channels + ch]
                                            : reinterpret_cast<const int16_t*> (bytes)[i * channels + ch] / 32768.0f;
            }

            writer->writeFromAudioSampleBuffer (block, 0, frames);
        }

        AMediaCodec_releaseOutputBuffer (codec.get(), (size_t) out, false);

        if ((info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0)
            outputDone = true;
    }

    if (writer == nullptr)
        return "That file has no sound in it.";

    writer.reset();
    return {};
}

juce::String copyFromUrl (const juce::URL& url, const juce::File& out)
{
    auto in = url.isLocalFile() ? url.getLocalFile().createInputStream()
                                : url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress));

    if (in == nullptr)
        return "That file couldn't be opened.";

    out.deleteFile();
    juce::FileOutputStream os (out);

    if (! os.openedOk() || os.writeFromInputStream (*in, -1) <= 0 || (os.flush(), ! os.getStatus().wasOk()))
        return "That file couldn't be copied (is the phone's storage full?).";

    return {};
}

juce::String displayNameOf (const juce::URL& url)
{
    if (url.isLocalFile())
        return url.getLocalFile().getFileName();

    auto name = juce::AndroidDocument::fromDocument (url).getInfo().getName();
    return name.isNotEmpty() ? name : juce::URL::removeEscapeChars (url.getFileName());
}

//==============================================================================
namespace
{
    const char* const modelUrl = "https://huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx/resolve/main/htdemucs_ft_vocals_fp16weights.onnx";
    const char* const modelSha = "0cbe651f535415c9d26a7bb614f7d322dd5a080fa0298f2e50f478030a994dce";
    const juce::int64 modelBytes = 165612636;
}

bool vocalModelInstalled()
{
    return VocalSeparator::modelFile().existsAsFile();
}

juce::String downloadVocalModel (Job& job, float from, float to)
{
    auto target = VocalSeparator::modelFile();
    auto partial = target.getSiblingFile (target.getFileName() + ".part");
    target.getParentDirectory().createDirectory();

    auto in = juce::URL (modelUrl).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                          .withConnectionTimeoutMs (20000).withNumRedirectsToFollow (8));

    if (in == nullptr)
        return "The vocal remover couldn't be downloaded. Check the internet connection and try again.";

    // Not getTotalLength(): on Android it gives the redirect's size, not the file's.
    const auto total = modelBytes;
    partial.deleteFile();

    {
        juce::FileOutputStream out (partial);

        if (! out.openedOk())
            return "The vocal remover couldn't be saved (is the phone's storage full?).";

        juce::HeapBlock<char> buffer (1 << 16);
        juce::int64 got = 0;

        while (! in->isExhausted())
        {
            auto n = in->read (buffer, 1 << 16);

            if (n <= 0)
                break;

            if (! out.write (buffer, (size_t) n))
                return "The vocal remover couldn't be saved (is the phone's storage full?).";

            got += n;
            auto mb = juce::String (got / (1024 * 1024)) + " of " + juce::String (total / (1024 * 1024)) + " MB";

            if (! job.report (from + (to - from) * (float) got / (float) total,
                              "Getting the vocal remover, once (" + mb + ")"))
            {
                out.flush();
                partial.deleteFile();
                return "Stopped.";
            }
        }
    }

    job.report (to, "Checking the download");

    if (juce::SHA256 (partial).toHexString() != modelSha)
    {
        partial.deleteFile();
        return "The vocal remover didn't download completely. Try again.";
    }

    return partial.moveFileTo (target) ? juce::String() : juce::String ("The vocal remover couldn't be saved.");
}

//==============================================================================
namespace
{
    juce::String lookUpLyrics (Job& job, Song& song, const juce::String& search)
    {
        if (! job.report (job.progress(), "Looking for the lyrics"))
            return "Stopped.";

        auto results = searchLyricsOnline (search);
        auto vocal = readWav (song.vocalsFile(), song.sampleRate, true);

        if (vocal.has_value())
        {
            if (auto chosen = chooseLyrics (results, song.lengthSeconds, *vocal, song.sampleRate))
            {
                song.lyrics = chosen->lines;
                song.lyricsTitle = chosen->title;
                song.lyricsArtist = chosen->artist;
                return {};
            }
        }

        // Nothing fits the singing: the closest synced match by length, as it is.
        if (auto* best = bestMatch (results, song.lengthSeconds); best != nullptr && best->synced.isNotEmpty())
        {
            song.lyrics = parseLrc (best->synced);
            song.lyricsTitle = best->title;
            song.lyricsArtist = best->artist;
        }

        return {};
    }
}

namespace
{
    // The vocal model peaks at about 3.5 GB; Android kills a foreground app well before that on a phone with less.
    // shortcut: a fixed RAM line, move to measuring free memory if mid-size phones get killed.
    bool phoneCanRunVocalModel()    { return juce::SystemStats::getMemorySizeInMegabytes() >= 7000; }

    /** The quick way, for phones the model doesn't fit: the centre (where the voice sits) is cut above the bass,
        so the bass and kick stay. The cut-out centre is kept as the original singer. */
    bool quickVocalCut (const juce::File& decoded, const juce::File& backingOut, const juce::File& vocalsOut, double rate)
    {
        auto mix = readWav (decoded, rate);

        if (! mix || mix->getNumChannels() < 2)
            return false;   // a mono song has no centre to cut

        auto n = mix->getNumSamples();
        juce::AudioBuffer<float> backing (2, n), vocals (2, n);
        juce::IIRFilter lowMid;
        lowMid.setCoefficients (juce::IIRCoefficients::makeLowPass (rate, 160.0));

        for (int i = 0; i < n; ++i)
        {
            auto l = mix->getSample (0, i), r = mix->getSample (1, i);
            auto mid = 0.5f * (l + r), side = 0.5f * (l - r);
            auto low = lowMid.processSingleSampleRaw (mid);
            backing.setSample (0, i, low + side);
            backing.setSample (1, i, low - side);
            vocals.setSample (0, i, mid - low);
            vocals.setSample (1, i, mid - low);
        }

        return writeWav (backingOut, backing, rate) && writeWav (vocalsOut, vocals, rate);
    }
}

juce::String prepareKaraoke (Job& job, Song& song, const juce::File& picked, const juce::String& displayName)
{
    const juce::ScopeGuard removePicked { [&] { picked.deleteFile(); } };

    if (! phoneCanRunVocalModel())
    {
        auto decoded = song.folder.getChildFile ("decoded.wav");
        const juce::ScopeGuard removeDecoded { [&] { decoded.deleteFile(); } };

        if (auto error = decodeToWav (picked, decoded, [&] (float p) { return job.report (0.6f * p, "Reading the song"); });
            error.isNotEmpty())
            return error;

        job.report (0.65f, "Taking the voice out, the quick way (this phone's memory is too small for the full vocal remover)");

        if (! quickVocalCut (decoded, song.backingFile(), song.vocalsFile(), song.sampleRate))
            return "This song is mono, so the voice can't be taken out on this phone.";

        song.lengthSeconds = audioFileSeconds (song.backingFile());
        job.report (0.9f);
        lookUpLyrics (job, song, searchTextFor (juce::File::createFileWithoutCheckingPath (displayName).getFileNameWithoutExtension()));
        song.save();
        job.report (1.0f, "Ready");
        return {};
    }

    if (! vocalModelInstalled())
        if (auto error = downloadVocalModel (job, 0.0f, 0.25f); error.isNotEmpty())
            return error;

    auto decoded = song.folder.getChildFile ("decoded.wav");
    const juce::ScopeGuard removeDecoded { [&] { decoded.deleteFile(); } };
    auto base = job.progress();

    if (auto error = decodeToWav (picked, decoded, [&] (float p) { return job.report (base + 0.04f * p, "Reading the song"); });
        error.isNotEmpty())
        return error;

    if (! job.report (base + 0.05f, "Loading the vocal remover"))
        return "Stopped.";

    juce::String error;
    auto model = VocalSeparator::loadModel (VocalSeparator::modelFile(), error);

    if (! model)
        return error.isNotEmpty() ? error : juce::String ("The vocal remover couldn't start.");

    auto backing44 = song.folder.getChildFile ("backing-44k.wav"), vocals44 = song.folder.getChildFile ("vocals-44k.wav");
    auto start = base + 0.06f, span = 0.88f - start;
    auto result = separateSongFile (decoded, backing44, vocals44, model,
                                    [&] (float p) { return job.report (start + span * p, "Taking the vocals out"); });
    model = {};

    if (! result.ok)
        return result.error;

    job.report (0.9f, "Getting the music ready");

    if (! convertWav (backing44, song.backingFile(), song.sampleRate) || ! convertWav (vocals44, song.vocalsFile(), song.sampleRate))
        return "The separated song couldn't be saved (is the phone's storage full?).";

    song.lengthSeconds = audioFileSeconds (song.backingFile());
    job.report (0.94f);
    lookUpLyrics (job, song, searchTextFor (juce::File::createFileWithoutCheckingPath (displayName).getFileNameWithoutExtension()));
    song.save();
    job.report (1.0f, "Ready");
    return {};
}

juce::String importBacking (Job& job, Song& song, const juce::File& picked)
{
    const juce::ScopeGuard removePicked { [&] { picked.deleteFile(); } };
    auto decoded = song.folder.getChildFile ("decoded.wav");

    if (auto error = decodeToWav (picked, decoded, [&] (float p) { return job.report (0.8f * p, "Reading the music"); });
        error.isNotEmpty())
        return error;

    job.report (0.85f, "Getting the music ready");

    if (! convertWav (decoded, song.backingFile(), song.sampleRate))
        return "The music couldn't be saved (is the phone's storage full?).";

    song.lengthSeconds = audioFileSeconds (song.backingFile());
    song.save();
    job.report (1.0f, "Ready");
    return {};
}

juce::String findLyrics (Job& job, Song& song, const juce::String& search)
{
    auto before = song.lyrics.size();
    song.lyrics.clear();
    lookUpLyrics (job, song, search);

    if (song.lyrics.empty())
        return before > 0 ? "No synced lyrics found for that; the old ones were kept." : "No synced lyrics found for that.";

    song.save();
    return {};
}

//==============================================================================
juce::String matchTake (Job& job, const Song& song, int index, Chain& chainOut, float& volumeOut)
{
    if (! juce::isPositiveAndBelow (index, (int) song.tracks.size()))
        return "That take is gone.";

    auto& track = song.tracks[(size_t) index];
    job.report (0.02f, "Listening to the record and your take");

    auto take = readWav (song.fileOf (track), song.sampleRate, true);
    auto reference = readWav (song.vocalsFile(), song.sampleRate, true);
    auto music = readWav (song.backingFile(), song.sampleRate, true);

    if (! take || ! reference || ! music)
        return "The take or the song couldn't be read.";

    // The take placed where it sits in the song, the same length as the record.
    juce::AudioBuffer<float> placed (1, reference->getNumSamples());
    placed.clear();
    auto offset = (int) std::lround (track.start * song.sampleRate);

    for (int i = juce::jmax (0, -offset); i < take->getNumSamples() && i + offset < placed.getNumSamples(); ++i)
        placed.setSample (0, i + offset, take->getSample (0, i));

    auto settings = matchVocal (placed, *reference, *music, song.sampleRate,
                                [&] (float p) { return job.report (0.05f + 0.95f * p, "Shaping your voice like the record"); });

    if (! settings)
        return job.cancelled() ? "Stopped." : "There's no singing in this take to match.";

    chainOut = fromSettings (*settings);
    volumeOut = settings->volumeDb;
    return {};
}

//==============================================================================
namespace
{
    // The export's limiter and MP3 writer follow the desktop exporter's (src/core/Exporter.cpp),
    // which is tied to the desktop's song engine and so isn't built here.
    void limit (juce::AudioBuffer<float>& buffer, double sampleRate, double ceilingDb)
    {
        auto* info = effects::find ("limiter");

        if (info == nullptr)
            return;

        auto limiter = info->create();
        const int block = 512;
        limiter->prepare (sampleRate, block, 2);

        std::vector<float> params;
        for (auto& p : info->params)
            params.push_back (p.id == "ceiling" ? (float) ceilingDb : p.id == "gain" ? 0.0f : p.def);

        auto latency = (int) std::lround (limiter->latencySeconds() * sampleRate);
        auto n = buffer.getNumSamples();
        juce::AudioBuffer<float> padded (2, n + latency);
        padded.clear();

        for (int ch = 0; ch < 2; ++ch)
            padded.copyFrom (ch, 0, buffer, juce::jmin (ch, buffer.getNumChannels() - 1), 0, n);

        for (int start = 0; start < padded.getNumSamples(); start += block)
            limiter->process (padded, start, juce::jmin (block, padded.getNumSamples() - start), params.data(), { sampleRate, 120.0 });

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            buffer.copyFrom (ch, 0, padded, juce::jmin (ch, 1), latency, n);
    }

    /** Gain to the target loudness, a limiter for the peaks, then a last trim so the ceiling holds. */
    void normalise (juce::AudioBuffer<float>& mix, double rate, double targetLufs, double ceilingDbtp)
    {
        auto measured = measureLoudness (mix, rate);

        if (! std::isfinite (measured.integratedLufs))
            return;

        mix.applyGain ((float) juce::Decibels::decibelsToGain (targetLufs - measured.integratedLufs));

        if (mix.getMagnitude (0, mix.getNumSamples()) > juce::Decibels::decibelsToGain (ceilingDbtp - 0.3))
            limit (mix, rate, ceilingDbtp - 0.3);

        auto after = measureLoudness (mix, rate);

        if (std::isfinite (after.truePeakDb) && after.truePeakDb > ceilingDbtp)
            mix.applyGain ((float) juce::Decibels::decibelsToGain (ceilingDbtp - after.truePeakDb - 0.05));
    }

    juce::String writeMp3 (const juce::AudioBuffer<float>& buffer, double sampleRate, int kbps, const juce::File& file)
    {
        std::unique_ptr<lame_global_flags, int (*) (lame_global_flags*)> lame (lame_init(), lame_close);

        if (lame == nullptr)
            return "The MP3 encoder couldn't start.";

        lame_set_in_samplerate (lame.get(), (int) sampleRate);
        lame_set_out_samplerate (lame.get(), (int) sampleRate);
        lame_set_num_channels (lame.get(), 2);
        lame_set_mode (lame.get(), JOINT_STEREO);
        lame_set_VBR (lame.get(), vbr_off);
        lame_set_brate (lame.get(), kbps);
        lame_set_quality (lame.get(), 2);
        lame_set_bWriteVbrTag (lame.get(), 1);

        if (lame_init_params (lame.get()) < 0)
            return "The MP3 encoder doesn't support this sample rate.";

        file.deleteFile();
        juce::FileOutputStream out (file);

        if (! out.openedOk())
            return "The MP3 couldn't be written (is the phone's storage full?).";

        const int chunk = 4096;
        std::vector<unsigned char> mp3 ((size_t) (chunk * 5 / 4 + 7200));
        auto* right = buffer.getReadPointer (juce::jmin (1, buffer.getNumChannels() - 1));

        for (int start = 0; start < buffer.getNumSamples(); start += chunk)
        {
            auto n = juce::jmin (chunk, buffer.getNumSamples() - start);
            auto bytes = lame_encode_buffer_ieee_float (lame.get(), buffer.getReadPointer (0, start), right + start, n, mp3.data(), (int) mp3.size());

            if (bytes < 0)
                return "The MP3 encoder failed.";

            out.write (mp3.data(), (size_t) bytes);
        }

        if (auto bytes = lame_encode_flush (lame.get(), mp3.data(), (int) mp3.size()); bytes > 0)
            out.write (mp3.data(), (size_t) bytes);

        if (auto tag = lame_get_lametag_frame (lame.get(), mp3.data(), mp3.size()); tag > 0 && tag <= mp3.size())
        {
            out.setPosition (0);
            out.write (mp3.data(), tag);
        }

        out.flush();
        return out.getStatus().wasOk() ? juce::String() : juce::String ("The MP3 couldn't be written (is the phone's storage full?).");
    }
}

juce::File exportsFolder()
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Exports");
    f.createDirectory();
    return f;
}

juce::String exportMp3 (Job& job, const Song& song, const juce::File& out)
{
    auto rate = song.sampleRate;
    auto length = (int) std::ceil (song.duration() * rate);

    if (length <= 0)
        return "There's nothing to export yet.";

    juce::AudioBuffer<float> mix (2, length);
    mix.clear();

    auto add = [&] (const juce::File& f, float db, double start)
    {
        if (db <= -59.0f || ! f.existsAsFile())
            return;

        if (auto b = readWav (f, rate))
        {
            auto offset = (int) std::lround (start * rate);
            auto gain = juce::Decibels::decibelsToGain (db);

            for (int ch = 0; ch < 2; ++ch)
            {
                auto from = juce::jmax (0, -offset), n = juce::jmin (b->getNumSamples(), length - offset) - from;

                if (n > 0)
                    mix.addFrom (ch, offset + from, *b, juce::jmin (ch, b->getNumChannels() - 1), from, n, gain);
            }
        }
    };

    job.report (0.05f, "Mixing the music");
    add (song.backingFile(), song.musicDb, 0.0);
    add (song.vocalsFile(), song.originalDb, 0.0);

    for (size_t i = 0; i < song.tracks.size(); ++i)
    {
        auto& tr = song.tracks[i];

        if (! job.report (0.1f + 0.6f * (float) i / (float) song.tracks.size(), "Mixing " + tr.name))
            return "Stopped.";

        if (! tr.on)
            continue;

        if (auto take = readWav (song.fileOf (tr), rate, true))
        {
            auto shaped = processWith (toSettings (tr.chain, tr.volumeDb), *take, rate);
            auto offset = (int) std::lround (tr.start * rate);
            auto from = juce::jmax (0, -offset), n = juce::jmin (shaped.getNumSamples(), length - offset) - from;

            for (int ch = 0; ch < 2 && n > 0; ++ch)
                mix.addFrom (ch, offset + from, shaped, 0, from, n);
        }
    }

    if (! job.report (0.75f, "Making it loud and clean"))
        return "Stopped.";

    normalise (mix, rate, -14.0, -1.0);

    job.report (0.85f, "Writing the MP3");
    auto error = writeMp3 (mix, rate, 192, out);
    job.report (1.0f, "Done");
    return error;
}
}
