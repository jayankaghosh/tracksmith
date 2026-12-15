#include "AudioSync.h"
#include "Ffmpeg.h"

namespace ts
{
namespace
{
constexpr double envelopeRate = 100.0;
constexpr double analysisRate = 16000.0;
// Chance matches between unrelated sounds reach about 6.5; real matches score 15 and up (tests and the owner's videos).
constexpr float minConfidence = 9.0f;

/** Builds a loudness envelope from sound fed in pieces, so a long recording never has to be held whole. */
class EnvelopeBuilder
{
public:
    explicit EnvelopeBuilder (double sampleRate) : rate (sampleRate) {}

    void add (const float* samples, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            sum += (double) samples[i] * samples[i];

            // Frame edges at round (k * rate / 100), so rates like 22050 Hz stay exact over time.
            if (++count >= (juce::int64) std::llround ((double) (energies.size() + 1) * rate / envelopeRate) - taken)
            {
                energies.push_back ((float) (sum / (double) count));
                taken += count;
                sum = 0.0;
                count = 0;
            }
        }
    }

    std::vector<float> finish() const
    {
        std::vector<float> env (energies.size(), 0.0f);
        double mean = 0.0;

        for (auto e : energies)
            mean += e;

        mean /= (double) juce::jmax ((size_t) 1, energies.size());

        if (mean <= 0.0)
            return env;

        // Log energy above a floor 30 dB under the average, so hiss in the gaps doesn't count as onsets.
        auto floor = 1.0e-3 * mean;
        std::vector<float> rise (energies.size(), 0.0f);

        for (size_t i = 1; i < energies.size(); ++i)
            rise[i] = (float) juce::jmax (0.0, std::log10 ((energies[i] + floor) / (energies[i - 1] + floor)));

        // A light smoothing, so the correlation peak is round enough to place between frames.
        for (size_t i = 0; i < rise.size(); ++i)
            env[i] = 0.5f * rise[i] + 0.25f * (i > 0 ? rise[i - 1] : 0.0f) + 0.25f * (i + 1 < rise.size() ? rise[i + 1] : 0.0f);

        return env;
    }

private:
    double rate, sum = 0.0;
    juce::int64 count = 0, taken = 0;
    std::vector<float> energies;
};

bool normalise (std::vector<float>& v)
{
    if (v.empty())
        return false;

    double mean = 0.0, sq = 0.0;

    for (auto x : v) mean += x;
    mean /= (double) v.size();

    for (auto x : v) sq += (x - mean) * (x - mean);
    auto sd = std::sqrt (sq / (double) v.size());

    if (sd < 1.0e-9)
        return false;

    for (auto& x : v)
        x = (float) ((x - mean) / sd);

    return true;
}

/** The song, mixed to mono and brought to 16 kHz, a second at a time. */
std::optional<std::vector<float>> songEnvelope (const juce::File& song, const std::function<bool()>& shouldStop)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (song));

    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate < 8000.0)
        return std::nullopt;

    // One second of the source in, exactly 16000 samples out, so the interpolator stays in step across reads.
    auto block = (int) std::lround (reader->sampleRate);
    auto ratio = (double) block / analysisRate;
    juce::AudioBuffer<float> in ((int) juce::jlimit (1u, 2u, reader->numChannels), block);
    std::vector<float> mono ((size_t) block), out ((size_t) analysisRate);
    juce::LagrangeInterpolator interp;
    EnvelopeBuilder env (analysisRate);

    for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += block)
    {
        if (shouldStop())
            return std::nullopt;

        in.clear();
        reader->read (&in, 0, block, pos, true, in.getNumChannels() > 1);

        for (int i = 0; i < block; ++i)
        {
            float s = 0.0f;
            for (int ch = 0; ch < in.getNumChannels(); ++ch) s += in.getSample (ch, i);
            mono[(size_t) i] = s / (float) in.getNumChannels();
        }

        interp.process (ratio, mono.data(), out.data(), (int) out.size());
        auto keep = (int) juce::jmin ((juce::int64) out.size(), (juce::int64) std::ceil ((double) (reader->lengthInSamples - pos) / ratio));
        env.add (out.data(), keep);
    }

    return env.finish();
}

/** The camera's sound, streamed from ffmpeg as 16 kHz mono floats. */
std::optional<std::vector<float>> cameraEnvelope (const juce::File& video, const std::function<bool()>& shouldStop)
{
    FfmpegJob job;

    if (! job.start ({ "-v", "error", "-nostats", "-i", video.getFullPathName(), "-vn", "-ac", "1", "-ar", "16000", "-f", "f32le", "pipe:1" }, true))
        return std::nullopt;

    EnvelopeBuilder env (analysisRate);
    std::vector<char> bytes (65536);
    size_t held = 0;   // bytes of a float split across two reads

    for (;;)
    {
        if (shouldStop())
        {
            job.kill();
            return std::nullopt;
        }

        auto n = job.readSome (bytes.data() + held, (int) (bytes.size() - held));

        if (n <= 0)
            break;

        held += (size_t) n;
        auto whole = held / sizeof (float);
        std::vector<float> samples (whole);
        std::memcpy (samples.data(), bytes.data(), whole * sizeof (float));
        env.add (samples.data(), (int) whole);
        std::memmove (bytes.data(), bytes.data() + whole * sizeof (float), held - whole * sizeof (float));
        held -= whole * sizeof (float);
    }

    return env.finish();
}
}

std::vector<float> loudnessEnvelope (const juce::AudioBuffer<float>& buffer, double sampleRate)
{
    EnvelopeBuilder env (sampleRate);
    std::vector<float> mono ((size_t) buffer.getNumSamples(), 0.0f);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        juce::FloatVectorOperations::addWithMultiply (mono.data(), buffer.getReadPointer (ch), 1.0f / (float) buffer.getNumChannels(), (int) mono.size());

    env.add (mono.data(), (int) mono.size());
    return env.finish();
}

std::optional<SyncResult> findOffset (const std::vector<float>& cameraEnv, const std::vector<float>& songEnv, double maxShiftSeconds)
{
    auto camera = cameraEnv, song = songEnv;

    if (! normalise (camera) || ! normalise (song))
        return std::nullopt;

    auto nc = (int) camera.size(), ns = (int) song.size();
    auto order = 1;
    while ((1 << order) < nc + ns) ++order;

    juce::dsp::FFT fft (order);
    auto size = fft.getSize();
    std::vector<juce::dsp::Complex<float>> a ((size_t) size), b ((size_t) size), fa ((size_t) size), fb ((size_t) size);

    for (int i = 0; i < nc; ++i) a[(size_t) i] = camera[(size_t) i];
    for (int i = 0; i < ns; ++i) b[(size_t) i] = song[(size_t) i];

    fft.perform (a.data(), fa.data(), false);
    fft.perform (b.data(), fb.data(), false);

    for (int i = 0; i < size; ++i)
        fa[(size_t) i] *= std::conj (fb[(size_t) i]);

    fft.perform (fa.data(), a.data(), true);

    // corr (k) = sum camera[t + k] * song[t]: highest where song time 0 sits at camera frame k.
    auto maxLag = (int) (maxShiftSeconds * envelopeRate);
    auto lo = juce::jmax (-(ns - 1), -maxLag), hi = juce::jmin (nc - 1, maxLag);
    // Only shifts where at least 5 s of the two overlap: a match on a few frames at the ends means nothing.
    auto minOverlap = (int) (5.0 * envelopeRate);
    lo = juce::jmax (lo, minOverlap - ns);
    hi = juce::jmin (hi, nc - minOverlap);
    auto corr = [&] (int k) { return a[(size_t) (k >= 0 ? k : size + k)].real(); };

    if (hi - lo < 1000)
        return std::nullopt;   // under 10 s of shifts: too little to tell a match from chance

    auto peak = lo;

    for (int k = lo; k <= hi; ++k)
        if (corr (k) > corr (peak))
            peak = k;

    // The peak against everything more than a bar (2.5 s) away: a steady beat's repeats sit close by and don't count against it.
    auto bar = (int) (2.5 * envelopeRate);
    double sum = 0.0, sq = 0.0;
    int n = 0;

    for (int k = lo; k <= hi; ++k)
        if (std::abs (k - peak) > bar)
        {
            sum += corr (k);
            sq += (double) corr (k) * corr (k);
            ++n;
        }

    if (n < 500)
        return std::nullopt;

    auto mean = sum / n;
    auto sd = std::sqrt (juce::jmax (0.0, sq / n - mean * mean));

    if (sd <= 0.0)
        return std::nullopt;

    auto z = (float) ((corr (peak) - mean) / sd);

    if (z < minConfidence)
        return std::nullopt;

    double where = peak;

    if (peak > lo && peak < hi)
    {
        auto l = corr (peak - 1), c = corr (peak), r = corr (peak + 1);
        auto curve = l - 2.0f * c + r;

        if (curve < 0.0f)
            where += juce::jlimit (-0.5, 0.5, 0.5 * (l - r) / curve);
    }

    return SyncResult { where / envelopeRate, z };
}

std::optional<SyncResult> syncSongToVideo (const juce::File& video, const juce::File& song, std::function<bool()> shouldStop)
{
    if (! shouldStop)
        shouldStop = [] { return false; };

    auto songEnv = songEnvelope (song, shouldStop);

    if (! songEnv || shouldStop())
        return std::nullopt;

    auto cameraEnv = cameraEnvelope (video, shouldStop);

    if (! cameraEnv || shouldStop())
        return std::nullopt;

    return findOffset (*cameraEnv, *songEnv);
}
}
