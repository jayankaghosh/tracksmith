#include "Exporter.h"
#include "effects/Registry.h"
#include <lame.h>

namespace ts
{
juce::String ExportSettings::extensionFor (Format f)
{
    return f == Format::mp3 ? ".mp3" : f == Format::flac ? ".flac" : ".wav";
}

const std::vector<ExportPreset>& exportPresets()
{
    static const std::vector<ExportPreset> presets = []
    {
        auto make = [] (ExportSettings::Format f, int bits, int kbps, bool normalise)
        {
            ExportSettings s;
            s.format = f; s.bitDepth = bits; s.mp3Kbps = kbps; s.normalise = normalise; s.sampleRate = 48000.0;
            return s;
        };

        return std::vector<ExportPreset> {
            { "For video and Instagram", "WAV, 48 kHz, 24-bit, at -14 LUFS: drop it into your video editor",
              make (ExportSettings::Format::wav, 24, 320, true) },
            { "To send to people", "MP3, 320 kbps, at -14 LUFS: small enough for messages and email",
              make (ExportSettings::Format::mp3, 24, 320, true) },
            { "Master", "WAV, 48 kHz, 24-bit, exactly as you mixed it (no loudness change)",
              make (ExportSettings::Format::wav, 24, 320, false) },
            { "Lossless", "FLAC, 48 kHz, 24-bit, at -14 LUFS: full quality in a smaller file",
              make (ExportSettings::Format::flac, 24, 320, true) },
        };
    }();

    return presets;
}

ExportSettings defaultExportSettings (const Session& session)
{
    auto s = exportPresets().front().settings;
    s.destination = session.folder().root.getChildFile ("Exports")
                        .getChildFile (safeFileName (session.folder().name()) + ExportSettings::extensionFor (s.format));
    return s;
}

juce::String safeFileName (const juce::String& name)
{
    auto s = name;

    for (auto c : juce::String ("/\\:*?\"<>|"))
        s = s.replaceCharacter (c, '-');

    s = s.trim();

    while (s.startsWithChar ('.'))
        s = s.substring (1);

    s = s.trim();
    return s.isEmpty() ? juce::String ("Untitled") : s;
}

//==============================================================================
namespace
{
    constexpr double silenceGain = 3.1623e-5;   // -90 dBFS
    constexpr double tailSeconds = 4.0;         // room for reverb and echoes after the last clip

    /** Runs the built-in limiter over a whole buffer, compensating its lookahead so nothing moves. */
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

    int lastAudibleSample (const juce::AudioBuffer<float>& b)
    {
        for (int i = b.getNumSamples() - 1; i >= 0; --i)
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                if (std::abs (b.getSample (ch, i)) > silenceGain)
                    return i;

        return -1;
    }

    void trimTo (juce::AudioBuffer<float>& b, int length)
    {
        length = juce::jlimit (1, b.getNumSamples(), length);
        b.setSize (b.getNumChannels(), length, true, true);
    }

    bool writeMp3 (const juce::AudioBuffer<float>& buffer, double sampleRate, int kbps, const juce::File& file, juce::String& error)
    {
        std::unique_ptr<lame_global_flags, int (*) (lame_global_flags*)> lame (lame_init(), lame_close);

        if (lame == nullptr)
        {
            error = "The MP3 encoder couldn't start.";
            return false;
        }

        lame_set_in_samplerate (lame.get(), (int) sampleRate);
        lame_set_out_samplerate (lame.get(), (int) sampleRate);
        lame_set_num_channels (lame.get(), 2);
        lame_set_mode (lame.get(), JOINT_STEREO);
        lame_set_VBR (lame.get(), vbr_off);
        lame_set_brate (lame.get(), kbps);
        lame_set_quality (lame.get(), 2);
        lame_set_bWriteVbrTag (lame.get(), 1);   // lets players show the exact length and play gaplessly

        if (lame_init_params (lame.get()) < 0)
        {
            error = "The MP3 encoder doesn't support these settings.";
            return false;
        }

        juce::FileOutputStream out (file);

        if (! out.openedOk())
        {
            error = "Couldn't write " + file.getFullPathName();
            return false;
        }

        out.setPosition (0);
        out.truncate();

        const int chunk = 4096;
        std::vector<unsigned char> mp3 ((size_t) (chunk * 5 / 4 + 7200));
        auto* right = buffer.getReadPointer (juce::jmin (1, buffer.getNumChannels() - 1));

        for (int start = 0; start < buffer.getNumSamples(); start += chunk)
        {
            auto n = juce::jmin (chunk, buffer.getNumSamples() - start);
            auto bytes = lame_encode_buffer_ieee_float (lame.get(), buffer.getReadPointer (0, start), right + start, n,
                                                        mp3.data(), (int) mp3.size());
            if (bytes < 0)
            {
                error = "The MP3 encoder failed.";
                return false;
            }

            out.write (mp3.data(), (size_t) bytes);
        }

        auto bytes = lame_encode_flush (lame.get(), mp3.data(), (int) mp3.size());
        if (bytes > 0)
            out.write (mp3.data(), (size_t) bytes);

        // The first frame was a placeholder for the length tag; fill it in now the length is known.
        auto tag = lame_get_lametag_frame (lame.get(), mp3.data(), mp3.size());
        if (tag > 0 && tag <= mp3.size())
        {
            out.setPosition (0);
            out.write (mp3.data(), tag);
        }

        out.flush();
        return out.getStatus().wasOk();
    }
}

juce::AudioBuffer<float> normaliseLoudness (juce::AudioBuffer<float> input, double sampleRate, double targetLufs, double ceilingDbtp)
{
    auto measured = measureLoudness (input, sampleRate);

    if (! std::isfinite (measured.integratedLufs))
        return input;   // silence (or too short to measure): nothing to aim for

    auto gainDb = targetLufs - measured.integratedLufs;
    auto limiterCeiling = ceilingDbtp - 0.3;   // inter-sample peaks land a little above sample peaks
    juce::AudioBuffer<float> out;

    for (int pass = 0; pass < 6; ++pass)
    {
        out.makeCopyOf (input);
        out.applyGain ((float) juce::Decibels::decibelsToGain (gainDb));

        if (out.getMagnitude (0, out.getNumSamples()) > juce::Decibels::decibelsToGain (limiterCeiling))
            limit (out, sampleRate, limiterCeiling);

        auto result = measureLoudness (out, sampleRate);

        if (result.truePeakDb > ceilingDbtp)
        {
            limiterCeiling -= (result.truePeakDb - ceilingDbtp) + 0.1;
            continue;
        }

        auto miss = targetLufs - result.integratedLufs;

        if (std::abs (miss) <= 0.2)
            break;

        gainDb += miss;   // limiting takes some loudness away; ask for a little more
    }

    return out;
}

bool writeAudioFile (const juce::AudioBuffer<float>& source, double sampleRate, const ExportSettings& st, const juce::File& file, juce::String& error)
{
    if (! file.getParentDirectory().createDirectory())
    {
        error = "Couldn't create the folder " + file.getParentDirectory().getFullPathName();
        return false;
    }

    // Written next to the destination first, so a failure never leaves half a file under the real name.
    auto partial = file.getSiblingFile (file.getFileName() + ".part");
    partial.deleteFile();
    auto ok = false;

    if (st.format == ExportSettings::Format::mp3)
    {
        ok = writeMp3 (source, sampleRate, st.mp3Kbps, partial, error);
    }
    else
    {
        auto bits = st.format == ExportSettings::Format::flac ? juce::jlimit (16, 24, st.bitDepth) : st.bitDepth;
        juce::AudioBuffer<float> buffer;
        buffer.makeCopyOf (source);

        if (bits == 16)
        {
            // TPDF dither: a whisper of noise that keeps quiet fades smooth at 16 bits.
            juce::Random rng (7);
            const float lsb = 1.0f / 32768.0f;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    buffer.setSample (ch, i, buffer.getSample (ch, i) + lsb * (rng.nextFloat() - rng.nextFloat()));
        }

        std::unique_ptr<juce::AudioFormat> format;
        if (st.format == ExportSettings::Format::flac) format = std::make_unique<juce::FlacAudioFormat>();
        else                                            format = std::make_unique<juce::WavAudioFormat>();

        std::unique_ptr<juce::OutputStream> stream (new juce::FileOutputStream (partial));
        auto options = juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                                       .withNumChannels (buffer.getNumChannels())
                                                       .withBitsPerSample (bits);
        if (auto writer = format->createWriterFor (stream, options))
            ok = writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());

        if (! ok && error.isEmpty())
            error = "Couldn't write " + file.getFileName() + " in that format.";
    }

    if (! ok)
    {
        partial.deleteFile();
        return false;
    }

    file.deleteFile();

    if (! partial.moveFileTo (file))
    {
        error = "Couldn't save " + file.getFullPathName();
        return false;
    }

    return true;
}

ExportResult exportSong (Session& session, const ExportSettings& st, std::function<void (float)> onProgress)
{
    ExportResult result;
    auto progress = [&] (float p) { if (onProgress) onProgress (p); };

    if (session.isRecording())
    {
        result.error = "Stop recording before exporting.";
        return result;
    }

    if (session.isPlaying())
        session.stop();

    if (session.length() <= te::TimeDuration())
    {
        result.error = "There's nothing to export yet. Record or import something first.";
        return result;
    }

    te::TimeRange range;

    if (st.loopRegionOnly)
    {
        range = session.loopRange();

        if (range.getLength() <= te::TimeDuration::fromSeconds (0.01))
        {
            result.error = "Set a loop region first (drag along the strip under the ruler).";
            return result;
        }
    }
    else
    {
        range = { te::TimePosition(), te::TimePosition() + session.length() + te::TimeDuration::fromSeconds (tailSeconds) };
    }

    auto rate = st.sampleRate;
    juce::AudioBuffer<float> mix;
    progress (0.05f);

    if (! session.renderRange (range, rate, mix))
    {
        result.error = "The song couldn't be rendered.";
        return result;
    }

    progress (0.4f);

    if (st.loopRegionOnly)
    {
        // A short fade so the cut at the end of the loop doesn't click.
        auto fade = juce::jmin (mix.getNumSamples(), (int) (0.01 * rate));
        mix.applyGainRamp (mix.getNumSamples() - fade, fade, 1.0f, 0.0f);
    }
    else
    {
        // Keep everything up to the last clip, plus the tail until it falls silent.
        auto songEnd = (int) std::lround (session.length().inSeconds() * rate);
        trimTo (mix, juce::jmax (songEnd, lastAudibleSample (mix) + 1));
    }

    if (st.normalise)
        mix = normaliseLoudness (std::move (mix), rate, st.targetLufs, st.ceilingDbtp);

    progress (0.6f);
    result.loudness = measureLoudness (mix, rate);

    auto ext = ExportSettings::extensionFor (st.format);
    auto folder = st.destination.getParentDirectory();
    auto baseName = safeFileName (st.destination.getFileNameWithoutExtension());
    auto mixFile = folder.getChildFile (baseName + ext);

    if (! writeAudioFile (mix, rate, st, mixFile, result.error))
        return result;

    result.files.add (mixFile);

    if (st.stems)
    {
        auto stemFolder = folder.getChildFile (baseName + " stems");
        juce::Array<te::Track*> returns;

        for (int bus = 0; bus < 2; ++bus)
            if (auto* r = session.returnTrack (bus))
                returns.add (r);

        for (int i = 0; i < session.numTracks(); ++i)
        {
            auto* t = session.track (i);
            juce::Array<te::Track*> tracks (returns);
            tracks.add (t);

            juce::AudioBuffer<float> stem;
            if (! session.renderRange (range, rate, stem, &tracks, false))
            {
                result.error = "The track \"" + t->getName() + "\" couldn't be rendered.";
                return result;
            }

            trimTo (stem, mix.getNumSamples());   // every stem lines up with the mix

            auto stemFile = stemFolder.getChildFile (safeFileName (t->getName()) + ext);
            if (! writeAudioFile (stem, rate, st, stemFile, result.error))
                return result;

            result.files.add (stemFile);
            progress (0.6f + 0.4f * (float) (i + 1) / (float) session.numTracks());
        }
    }

    progress (1.0f);
    result.ok = true;
    return result;
}
}
