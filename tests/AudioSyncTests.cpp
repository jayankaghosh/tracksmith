#include "TestHelpers.h"
#include "video/AudioSync.h"
#include "video/Ffmpeg.h"

namespace ts
{
struct AudioSyncTests : juce::UnitTest
{
    AudioSyncTests() : juce::UnitTest ("AudioSync", "Tracksmith") {}

    static constexpr double rate = 16000.0;

    static int samples (double seconds) { return (int) std::lround (seconds * rate); }

    /** Noise bursts of random length and loudness at random moments. */
    static juce::AudioBuffer<float> burstSong (double seconds, juce::int64 seed)
    {
        juce::Random random (seed);
        juce::AudioBuffer<float> song (1, samples (seconds));
        song.clear();
        auto* out = song.getWritePointer (0);

        for (double t = random.nextDouble() * 0.3; t < seconds; t += 0.08 + random.nextDouble() * 0.5)
        {
            auto start = samples (t);
            auto gain = 0.1f + 0.4f * random.nextFloat();
            auto decay = 0.03 + random.nextDouble() * 0.2;

            for (int i = 0; i < samples (decay * 4) && start + i < song.getNumSamples(); ++i)
                out[start + i] += gain * (float) std::exp (-i / (decay * rate)) * (random.nextFloat() * 2.0f - 1.0f);
        }

        return song;
    }

    /** A steady 120 BPM drum loop (kick, snare on 2 and 4, eighth-note hats) with a sung-like melody of
        tones of random pitch and length on top. */
    static juce::AudioBuffer<float> beatSong (double seconds, juce::int64 seed)
    {
        juce::Random random (seed);
        juce::AudioBuffer<float> song (1, samples (seconds));
        song.clear();
        auto* out = song.getWritePointer (0);
        auto n = song.getNumSamples();

        auto hit = [&] (int start, double length, float gain, double hz)
        {
            for (int i = 0; i < samples (length) && start + i < n; ++i)
            {
                auto env = (float) std::exp (-i / (length * 0.25 * rate));
                auto tone = hz > 0 ? (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / rate) : random.nextFloat() * 2.0f - 1.0f;
                out[start + i] += gain * env * tone;
            }
        };

        for (int eighth = 0; eighth * 0.25 < seconds; ++eighth)
        {
            auto start = samples (eighth * 0.25);

            if (eighth % 4 == 0) hit (start, 0.3, 0.6f, 55.0);
            if (eighth % 4 == 2) hit (start, 0.2, 0.4f, 0.0);
            hit (start, 0.05, 0.1f, 0.0);
        }

        for (double t = 0.1; t < seconds;)
        {
            auto length = 0.15 + random.nextDouble() * 0.9;
            auto hz = 220.0 * std::pow (2.0, random.nextInt (12) / 12.0);
            auto gain = 0.15f + 0.15f * random.nextFloat();
            auto start = samples (t);

            for (int i = 0; i < samples (length) && start + i < n; ++i)
            {
                auto env = (float) juce::jmin (1.0, i / (0.02 * rate)) * (float) std::exp (-i / (length * rate));
                auto phase = juce::MathConstants<double>::twoPi * hz * i / rate;
                out[start + i] += gain * env * (float) (std::sin (phase) + 0.5 * std::sin (2 * phase) + 0.25 * std::sin (3 * phase)
                                                        + 0.1 * (random.nextDouble() * 2 - 1));
            }

            t += length + random.nextDouble() * 0.3;
        }

        return song;
    }

    /** What a camera hears: the song placed so its start lands at `offset` seconds of the recording
        (negative when the recording starts partway through), filtered, 18 dB down, with a room's
        reverb and noise. */
    static juce::AudioBuffer<float> camera (const juce::AudioBuffer<float>& song, double offset, double seconds, juce::int64 seed,
                                            bool reverb = true)
    {
        juce::Random random (seed);
        auto n = samples (seconds);
        std::vector<float> placed ((size_t) n, 0.0f);
        auto shift = samples (offset);

        for (int i = 0; i < n; ++i)
            if (auto s = i - shift; s >= 0 && s < song.getNumSamples())
                placed[(size_t) i] = song.getSample (0, s);

        juce::IIRFilter lowPass;
        lowPass.setCoefficients (juce::IIRCoefficients::makeLowPass (rate, 3000.0));
        lowPass.processSamples (placed.data(), n);

        if (reverb)
        {
            // Convolve with 0.4 s of decaying noise, through one FFT.
            auto tail = samples (0.4);
            auto order = 1;
            while ((1 << order) < n + tail) ++order;
            juce::dsp::FFT fft (order);
            auto size = (size_t) fft.getSize();
            std::vector<juce::dsp::Complex<float>> a (size), b (size), fa (size), fb (size);

            for (int i = 0; i < n; ++i) a[(size_t) i] = placed[(size_t) i];
            for (int i = 0; i < tail; ++i) b[(size_t) i] = 0.05f * (float) std::exp (-i / (0.08 * rate)) * (random.nextFloat() * 2.0f - 1.0f);
            b[0] = 1.0f;

            fft.perform (a.data(), fa.data(), false);
            fft.perform (b.data(), fb.data(), false);
            for (size_t i = 0; i < size; ++i) fa[i] *= fb[i];
            fft.perform (fa.data(), a.data(), true);

            for (int i = 0; i < n; ++i) placed[(size_t) i] = a[(size_t) i].real();
        }

        juce::AudioBuffer<float> out (1, n);
        auto quieter = juce::Decibels::decibelsToGain (-18.0f);

        for (int i = 0; i < n; ++i)
            out.setSample (0, i, placed[(size_t) i] * quieter + 0.004f * (random.nextFloat() * 2.0f - 1.0f));

        return out;
    }

    static std::vector<float> env (const juce::AudioBuffer<float>& b) { return loudnessEnvelope (b, rate); }

    void expectFound (std::optional<SyncResult> r, double expected, const juce::String& what)
    {
        expect (r.has_value(), what + ": no match found");

        if (r)
        {
            logMessage (what + ": offset " + juce::String (r->offset, 4) + " s, confidence " + juce::String (r->confidence, 2));
            expectWithinAbsoluteError (r->offset, expected, 0.010, what);
        }
    }

    void expectNone (std::optional<SyncResult> r, const juce::String& what)
    {
        if (r)
            logMessage (what + ": wrongly matched at " + juce::String (r->offset, 4) + " s, confidence " + juce::String (r->confidence, 2));

        expect (! r.has_value(), what + " should give nothing");
    }

    void runTest() override
    {
        auto song = burstSong (60.0, 11);
        auto songEnv = env (song);

        beginTest ("the envelope runs at 100 Hz");
        expectEquals ((int) songEnv.size(), 6000);

        beginTest ("a camera that hears the song 3.27 s in, filtered, quiet, in a room, is lined up");
        expectFound (findOffset (env (camera (song, 3.27, 60.0, 1)), songEnv), 3.27, "3.27 s");

        beginTest ("a recording that starts partway through the song gives a negative offset");
        expectFound (findOffset (env (camera (song, -1.5, 60.0, 2)), songEnv), -1.5, "-1.5 s");

        beginTest ("an unrelated sound gives nothing");
        {
            auto other = burstSong (60.0, 99);
            expectNone (findOffset (env (camera (other, 0.0, 60.0, 3)), songEnv), "unrelated bursts");

            juce::Random random (5);
            juce::AudioBuffer<float> noise (1, samples (60.0));
            for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (0, i, 0.1f * (random.nextFloat() * 2.0f - 1.0f));
            expectNone (findOffset (env (noise), songEnv), "steady noise");
        }

        beginTest ("a silent camera gives nothing");
        {
            juce::AudioBuffer<float> silence (1, samples (60.0));
            silence.clear();
            expectNone (findOffset (env (silence), songEnv), "digital silence");

            juce::Random random (6);
            for (int i = 0; i < silence.getNumSamples(); ++i) silence.setSample (0, i, 1.0e-5f * (random.nextFloat() * 2.0f - 1.0f));
            expectNone (findOffset (env (silence), songEnv), "a muted recording's hiss");
        }

        beginTest ("a song shorter than the recording is found inside it");
        {
            auto shortSong = burstSong (20.0, 21);
            expectFound (findOffset (env (camera (shortSong, 25.0, 60.0, 4)), env (shortSong)), 25.0, "short song at 25 s");
        }

        beginTest ("a steady drum loop under a melody is lined up, not thrown off by the beat");
        {
            auto beat = beatSong (60.0, 31);
            expectFound (findOffset (env (camera (beat, 1.84, 60.0, 7, false)), env (beat)), 1.84, "beat at 1.84 s");
            expectFound (findOffset (env (camera (beat, 1.84, 60.0, 8)), env (beat)), 1.84, "beat at 1.84 s with reverb");
        }

        beginTest ("nothing when the shift is beyond the limit");
        expectNone (findOffset (env (camera (song, 30.0, 60.0, 9)), songEnv, 10.0), "30 s with a 10 s limit");

        auto ffmpeg = findFfmpeg();

        if (! ffmpeg)
        {
            logMessage ("ffmpeg isn't installed: the live sync test is skipped");
            return;
        }

        beginTest ("a song muxed into a video 2.0 s in is found there");
        {
            auto dir = test::tempDir();
            auto songFile = dir.getChildFile ("song.wav");
            auto songRate = 44100.0;
            juce::AudioBuffer<float> wavSong (1, (int) (12 * songRate));
            {
                auto at16k = burstSong (12.0, 41);
                juce::LagrangeInterpolator interp;
                interp.process (rate / songRate, at16k.getReadPointer (0), wavSong.getWritePointer (0), wavSong.getNumSamples());
            }

            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> stream (songFile.createOutputStream());
                auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (songRate).withNumChannels (1).withBitsPerSample (24));
                expect (writer != nullptr && writer->writeFromAudioSampleBuffer (wavSong, 0, wavSong.getNumSamples()));
            }

            auto video = dir.getChildFile ("clip.mp4");
            juce::ChildProcess make;
            expect (make.start (juce::StringArray { ffmpeg->getFullPathName(), "-v", "error", "-f", "lavfi", "-i", "color=c=black:s=160x120:r=25:d=16",
                                                    "-i", songFile.getFullPathName(), "-filter_complex", "[1:a]adelay=2000,apad[a]",
                                                    "-map", "0:v", "-map", "[a]", "-t", "16", "-pix_fmt", "yuv420p", "-c:a", "aac",
                                                    video.getFullPathName() }));
            make.waitForProcessToFinish (60000);
            expect (video.existsAsFile());

            auto r = syncSongToVideo (video, songFile, [] { return false; });
            expect (r.has_value(), "no match in the muxed video");

            if (r)
            {
                logMessage ("muxed video: offset " + juce::String (r->offset, 4) + " s, confidence " + juce::String (r->confidence, 2));
                expectWithinAbsoluteError (r->offset, 2.0, 0.02);
            }

            expect (! syncSongToVideo (video, songFile, [] { return true; }).has_value(), "a stopped sync gives nothing");
        }
    }
};

static AudioSyncTests audioSyncTests;
}
