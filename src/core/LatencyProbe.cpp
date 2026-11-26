#include "LatencyProbe.h"

namespace ts
{
int findImpulseDelay (const float* sent, int n, const float* rx, int m)
{
    if (sent == nullptr || rx == nullptr || n <= 0 || m < n)
        return -1;

    double sentEnergy = 0.0;
    for (int i = 0; i < n; ++i)
        sentEnergy += (double) sent[i] * sent[i];

    if (sentEnergy <= 0.0)
        return -1;

    // Running energy of the received window
    double windowEnergy = 0.0;
    for (int i = 0; i < n; ++i)
        windowEnergy += (double) rx[i] * rx[i];

    int bestLag = -1;
    double best = 0.0;

    for (int lag = 0; lag + n <= m; ++lag)
    {
        if (lag > 0)
            windowEnergy += (double) rx[lag + n - 1] * rx[lag + n - 1] - (double) rx[lag - 1] * rx[lag - 1];

        if (windowEnergy <= 1.0e-12)
            continue;

        double dot = 0.0;
        for (int i = 0; i < n; ++i)
            dot += (double) sent[i] * rx[lag + i];

        auto score = dot / std::sqrt (sentEnergy * windowEnergy);

        if (score > best)
        {
            best = score;
            bestLag = lag;
        }
    }

    return best >= 0.5 ? bestLag : -1;
}

std::vector<float> LatencyProbe::makeChirp()
{
    // 256-sample Hann-windowed sweep from 500 Hz to 8 kHz (at 48 kHz): sharp, unmistakable peak.
    constexpr int n = 256;
    std::vector<float> c ((size_t) n);
    double phase = 0.0;

    for (int i = 0; i < n; ++i)
    {
        auto t = (double) i / (n - 1);
        auto freq = 500.0 + (8000.0 - 500.0) * t;
        phase += juce::MathConstants<double>::twoPi * freq / 48000.0;
        auto window = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * t);
        c[(size_t) i] = (float) (0.5 * window * std::sin (phase));
    }

    return c;
}

LatencyProbe::LatencyProbe (juce::AudioDeviceManager& m, int outPos, int inPos, double sampleRate)
    : manager (m), outputPosition (outPos), inputPosition (inPos),
      spacing (juce::roundToInt (sampleRate * 0.3)),
      totalLength (spacing * repeats + juce::roundToInt (sampleRate * 0.5)),
      chirp (makeChirp()), received ((size_t) totalLength, 0.0f)
{
}

LatencyProbe::~LatencyProbe()
{
    stopTimer();

    if (registered)
        manager.removeAudioCallback (this);
}

void LatencyProbe::start()
{
    std::fill (received.begin(), received.end(), 0.0f);
    position.store (0);

    if (! registered)
    {
        manager.addAudioCallback (this);
        registered = true;
    }

    startTimerHz (20);
}

void LatencyProbe::audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                                     int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int i = 0; i < numOutputs; ++i)
        if (outputs[i] != nullptr)
            juce::FloatVectorOperations::clear (outputs[i], numSamples);

    auto pos = position.load();

    if (pos < 0 || pos >= totalLength)
        return;

    auto* out = juce::isPositiveAndBelow (outputPosition, numOutputs) ? outputs[outputPosition] : nullptr;
    auto* in = juce::isPositiveAndBelow (inputPosition, numInputs) ? inputs[inputPosition] : nullptr;
    const auto chirpLength = (int) chirp.size();

    for (int i = 0; i < numSamples && pos + i < totalLength; ++i)
    {
        auto t = pos + i;

        if (in != nullptr)
            received[(size_t) t] = in[i];

        auto intoRepeat = t % spacing;

        if (out != nullptr && t / spacing < repeats && intoRepeat < chirpLength)
            out[i] = chirp[(size_t) intoRepeat];
    }

    position.store (pos + numSamples);
}

void LatencyProbe::timerCallback()
{
    if (position.load() < totalLength)
        return;

    stopTimer();
    manager.removeAudioCallback (this);
    registered = false;

    std::vector<int> delays;

    for (int r = 0; r < repeats; ++r)
    {
        auto start = r * spacing;
        auto length = juce::jmin (spacing, totalLength - start);
        auto d = findImpulseDelay (chirp.data(), (int) chirp.size(), received.data() + start, length);

        if (d >= 0)
            delays.push_back (d);
    }

    std::optional<int> result;

    if ((int) delays.size() >= repeats - 1)
    {
        std::sort (delays.begin(), delays.end());
        auto spread = delays.back() - delays.front();
        auto oneMs = spacing / 300; // samples per ms

        if (spread <= oneMs)
            result = delays[delays.size() / 2];
    }

    if (onResult)
        onResult (result);
}
}
