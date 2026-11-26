// Sound processing for the core effects. Parameter arrays follow the order in CoreEffects.cpp.
// Everything here is allocation-free and lock-free in process().

#include "../Processors.h"
#include "Biquad.h"

namespace ts::effects
{
using namespace ts::dsp;

namespace
{
    int channelsOf (const juce::AudioBuffer<float>& b) { return juce::jmin (2, b.getNumChannels()); }

    //==============================================================================
    struct EqProcessor : Processor
    {
        enum { lowcut, b1f, b1g, b1q, b2f, b2g, b2q, b3f, b3g, b3q, b4f, b4g, b4q, highcut };

        void prepare (double rate, int, int) override { sr = rate; reset(); last.fill (-1.0f); }
        void reset() override { for (auto* f : all()) f->reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            update (p);
            auto useLow = p[lowcut] > 20.5f, useHigh = p[highcut] < 19900.0f;

            for (int ch = 0; ch < channelsOf (buf); ++ch)
            {
                auto* d = buf.getWritePointer (ch, start);

                if (useLow)  { hp1.processBlock (d, n, ch); hp2.processBlock (d, n, ch); }
                if (std::abs (p[b1g]) > 0.01f) low.processBlock (d, n, ch);
                if (std::abs (p[b2g]) > 0.01f) lowMid.processBlock (d, n, ch);
                if (std::abs (p[b3g]) > 0.01f) highMid.processBlock (d, n, ch);
                if (std::abs (p[b4g]) > 0.01f) high.processBlock (d, n, ch);
                if (useHigh) { lp1.processBlock (d, n, ch); lp2.processBlock (d, n, ch); }
            }
        }

    private:
        void update (const float* p)
        {
            if (std::equal (p, p + 14, last.begin()))
                return;

            std::copy (p, p + 14, last.begin());
            hp1.set (Biquad::Type::highPass, sr, p[lowcut], 0.5412);   // 4th-order Butterworth
            hp2.set (Biquad::Type::highPass, sr, p[lowcut], 1.3066);
            low.set (Biquad::Type::lowShelf, sr, p[b1f], p[b1q], p[b1g]);
            lowMid.set (Biquad::Type::bell, sr, p[b2f], p[b2q], p[b2g]);
            highMid.set (Biquad::Type::bell, sr, p[b3f], p[b3q], p[b3g]);
            high.set (Biquad::Type::highShelf, sr, p[b4f], p[b4q], p[b4g]);
            lp1.set (Biquad::Type::lowPass, sr, p[highcut], 0.5412);
            lp2.set (Biquad::Type::lowPass, sr, p[highcut], 1.3066);
        }

        std::array<Biquad*, 8> all() { return { &hp1, &hp2, &low, &lowMid, &highMid, &high, &lp1, &lp2 }; }

        double sr = 48000.0;
        Biquad hp1, hp2, low, lowMid, highMid, high, lp1, lp2;
        std::array<float, 14> last {};
    };

    //==============================================================================
    /** Gain computer shared by the compressor-style effects (dB in, dB of reduction out). */
    inline float reductionDb (float levelDb, float threshold, float ratio, float knee)
    {
        auto over = levelDb - threshold;

        if (knee > 0.0f && std::abs (over) < knee * 0.5f)
        {
            auto x = over + knee * 0.5f;
            return (1.0f / ratio - 1.0f) * x * x / (2.0f * knee);
        }

        return over > 0.0f ? over * (1.0f / ratio - 1.0f) : 0.0f;
    }

    struct CompressorProcessor : Processor
    {
        enum { threshold, ratio, attack, release, knee, makeup, mix };

        void prepare (double rate, int, int) override { sr = rate; reset(); }
        void reset() override { env.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            env.set (sr, p[attack], p[release]);
            auto chans = channelsOf (buf);
            auto wet = p[mix] * 0.01f, makeupGain = dbToGain (p[makeup]);

            for (int i = 0; i < n; ++i)
            {
                float level = 0.0f;

                for (int ch = 0; ch < chans; ++ch)
                    level = juce::jmax (level, std::abs (buf.getSample (ch, start + i)));

                auto e = env.process (level);
                auto g = dbToGain (reductionDb (gainToDb (e), p[threshold], juce::jmax (1.0f, p[ratio]), p[knee])) * makeupGain;

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto* d = buf.getWritePointer (ch, start + i);
                    *d = *d * (1.0f - wet) + *d * g * wet;
                }
            }
        }

        double sr = 48000.0;
        Envelope env;
    };

    //==============================================================================
    struct LimiterProcessor : Processor
    {
        enum { ceiling, release, gain };
        static constexpr double lookaheadSeconds = 0.0015;

        void prepare (double rate, int, int) override
        {
            sr = rate;
            look = juce::jmax (1, (int) std::lround (lookaheadSeconds * rate));
            for (auto& d : delay) d.prepare (look + 2);
            window.assign ((size_t) look + 1, 1.0f);
            reset();
        }

        void reset() override
        {
            for (auto& d : delay) d.reset();
            std::fill (window.begin(), window.end(), 1.0f);
            pos = 0;
            smoothed = 1.0f;
        }

        double latencySeconds() const override { return look / sr; }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto chans = channelsOf (buf);
            auto ceil = dbToGain (p[ceiling]), in = dbToGain (p[gain]);
            auto rel = (float) std::exp (-1.0 / (juce::jmax (1.0f, p[release]) * 0.001 * sr));
            auto att = (float) std::exp (-1.0 / (look / 5.0));

            for (int i = 0; i < n; ++i)
            {
                float peak = 0.0f;

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto x = buf.getSample (ch, start + i) * in;
                    delay[(size_t) ch].push (x);
                    peak = juce::jmax (peak, std::abs (x));
                }

                // The gain the incoming sample needs, held across the lookahead window.
                window[(size_t) pos] = peak > ceil ? ceil / peak : 1.0f;
                pos = (pos + 1) % (int) window.size();
                auto target = *std::min_element (window.begin(), window.end());

                smoothed = target < smoothed ? target + att * (smoothed - target) : target + rel * (smoothed - target);
                auto g = juce::jmin (smoothed, 1.0f);

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto y = delay[(size_t) ch].read ((float) look) * g;
                    buf.setSample (ch, start + i, juce::jlimit (-ceil, ceil, y)); // never above the ceiling
                }
            }
        }

        double sr = 48000.0;
        int look = 72, pos = 0;
        std::array<DelayLine, 2> delay;
        std::vector<float> window;
        float smoothed = 1.0f;
    };

    //==============================================================================
    struct GateProcessor : Processor
    {
        enum { threshold, range, attack, hold, release };

        void prepare (double rate, int, int) override { sr = rate; detector.set (rate, 0.1, 30.0); reset(); }
        void reset() override { detector.reset(); gain = 0.0f; holdLeft = 0; open = false; }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto chans = channelsOf (buf);
            auto openAt = dbToGain (p[threshold]), closeAt = dbToGain (p[threshold] - 3.0f); // hysteresis
            auto floorGain = dbToGain (p[range]);
            auto attStep = 1.0f / (float) juce::jmax (1.0, p[attack] * 0.001 * sr);
            auto relCoef = (float) std::exp (-1.0 / (juce::jmax (1.0f, p[release]) * 0.001 * sr));
            auto holdSamples = (int) (p[hold] * 0.001 * sr);

            for (int i = 0; i < n; ++i)
            {
                float level = 0.0f;
                for (int ch = 0; ch < chans; ++ch)
                    level = juce::jmax (level, std::abs (buf.getSample (ch, start + i)));

                auto e = detector.process (level);

                if (e > openAt)        { open = true; holdLeft = holdSamples; }
                else if (e < closeAt)  { if (holdLeft > 0) --holdLeft; else open = false; }

                gain = open ? juce::jmin (1.0f, gain + attStep) : gain * relCoef;
                auto g = floorGain + (1.0f - floorGain) * gain;

                for (int ch = 0; ch < chans; ++ch)
                    buf.setSample (ch, start + i, buf.getSample (ch, start + i) * g);
            }
        }

        double sr = 48000.0;
        Envelope detector;
        float gain = 0.0f;
        int holdLeft = 0;
        bool open = false;
    };

    //==============================================================================
    struct DeEsserProcessor : Processor
    {
        enum { frequency, threshold, amount };

        void prepare (double rate, int, int) override { sr = rate; env.set (rate, 0.5, 40.0); reset(); lastFreq = -1; }
        void reset() override { detect.reset(); env.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            if (p[frequency] != lastFreq)
            {
                lastFreq = p[frequency];
                detect.set (Biquad::Type::bandPass, sr, p[frequency], 1.0);
            }

            auto chans = channelsOf (buf);
            auto thr = p[threshold], maxCut = p[amount];

            for (int i = 0; i < n; ++i)
            {
                float level = 0.0f;

                for (int ch = 0; ch < chans; ++ch)
                    level = juce::jmax (level, std::abs (detect.process (buf.getSample (ch, start + i), ch)));

                // Wideband de-essing: the S band decides, the whole signal dips briefly.
                auto over = gainToDb (env.process (level)) - thr;
                auto g = dbToGain (-juce::jlimit (0.0f, maxCut, over));

                for (int ch = 0; ch < chans; ++ch)
                    buf.setSample (ch, start + i, buf.getSample (ch, start + i) * g);
            }
        }

        double sr = 48000.0;
        Biquad detect;
        Envelope env;
        float lastFreq = -1;
    };

    //==============================================================================
    struct DelayProcessor : Processor
    {
        enum { sync, time, feedback, lowcut, highcut, pingpong, mix };

        void prepare (double rate, int, int) override
        {
            sr = rate;
            for (auto& l : lines) l.prepare ((int) (rate * 4.5)); // up to a 1/1 note at 60 bpm, plus room
            delaySamples.reset (rate, 0.05);
            reset();
            lastLow = lastHigh = -1;
        }

        void reset() override
        {
            for (auto& l : lines) l.reset();
            for (auto* f : { &lowFilter, &highFilter }) f->reset();
        }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext& ctx) override
        {
            if (p[lowcut] != lastLow)   { lastLow = p[lowcut];   lowFilter.set (Biquad::Type::highPass, sr, p[lowcut]); }
            if (p[highcut] != lastHigh) { lastHigh = p[highcut]; highFilter.set (Biquad::Type::lowPass, sr, p[highcut]); }

            auto seconds = syncedSeconds ((int) std::lround (p[sync]), p[time] * 0.001, ctx.bpm);
            delaySamples.setTargetValue ((float) juce::jlimit (1.0, sr * 4.4, seconds * sr));

            auto fb = juce::jlimit (0.0f, 0.95f, p[feedback] * 0.01f);
            auto wet = p[mix] * 0.01f;
            auto pp = p[pingpong] > 0.5f;
            auto chans = channelsOf (buf);

            for (int i = 0; i < n; ++i)
            {
                auto d = delaySamples.getNextValue();
                auto inL = buf.getSample (0, start + i);
                auto inR = chans > 1 ? buf.getSample (1, start + i) : inL;

                // Read before writing so a delay of d samples lands exactly d samples later.
                auto outL = highFilter.process (lowFilter.process (lines[0].read (d - 1.0f), 0), 0);
                auto outR = highFilter.process (lowFilter.process (lines[1].read (d - 1.0f), 1), 1);

                if (pp)
                {
                    lines[0].push ((inL + inR) * 0.5f + fb * outR);
                    lines[1].push (fb * outL);
                }
                else
                {
                    lines[0].push (inL + fb * outL);
                    lines[1].push (inR + fb * outR);
                }

                buf.setSample (0, start + i, inL * (1.0f - wet) + outL * wet);
                if (chans > 1)
                    buf.setSample (1, start + i, inR * (1.0f - wet) + outR * wet);
            }
        }

        double sr = 48000.0;
        std::array<DelayLine, 2> lines;
        juce::LinearSmoothedValue<float> delaySamples;
        Biquad lowFilter, highFilter;
        float lastLow = -1, lastHigh = -1;
    };

    //==============================================================================
    /** 8-line feedback delay network with input diffusion, damping and pre-delay. */
    struct ReverbProcessor : Processor
    {
        enum { size, decay, damping, predelay, width, lowcut, mix };
        static constexpr int lines = 8;
        static constexpr int diffusers = 4;

        void prepare (double rate, int, int) override
        {
            sr = rate;
            auto scale = rate / 48000.0;

            for (int i = 0; i < lines; ++i)
                fdn[(size_t) i].prepare ((int) (baseLengths[(size_t) i] * 1.6 * scale) + 8);

            for (int i = 0; i < diffusers; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    allpass[(size_t) i][(size_t) ch].prepare ((int) (diffuserLengths[(size_t) i] * scale) + 4);

            for (auto& d : pre) d.prepare ((int) (0.21 * rate) + 4);
            reset();
            lastLow = -1;
        }

        void reset() override
        {
            for (auto& l : fdn) l.reset();
            for (auto& a : allpass) for (auto& c : a) c.reset();
            for (auto& d : pre) d.reset();
            for (auto& d : damp) d = 0.0f;
            wetFilter.reset();

            for (int l = 0; l < lines; ++l)
                lfoPhase[(size_t) l] = juce::MathConstants<float>::twoPi * (float) l / lines;
        }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            juce::ScopedNoDenormals noDenormals;

            if (p[lowcut] != lastLow) { lastLow = p[lowcut]; wetFilter.set (Biquad::Type::highPass, sr, p[lowcut]); }

            auto scale = (float) (sr / 48000.0) * (0.5f + p[size] * 0.01f);
            std::array<float, lines> len {}, g {};

            for (int i = 0; i < lines; ++i)
            {
                len[(size_t) i] = baseLengths[(size_t) i] * scale;
                // Gain per pass so the level falls 60 dB in `decay` seconds.
                g[(size_t) i] = std::pow (10.0f, -3.0f * len[(size_t) i] / (juce::jmax (0.1f, p[decay]) * (float) sr));
            }

            auto dampCoef = juce::jlimit (0.0f, 0.95f, p[damping] * 0.009f);
            auto preDelay = p[predelay] * 0.001f * (float) sr;
            auto wet = p[mix] * 0.01f, w = p[width] * 0.01f;
            auto chans = channelsOf (buf);

            // Each line's length drifts slowly by a few samples, each at its own rate. A fixed network
            // rings at a set of pitches (a metallic, robotic tail on voices); the drift smears them out.
            auto modDepth = 24.0f * (float) (sr / 48000.0);
            std::array<float, lines> lfoStep {};
            for (int l = 0; l < lines; ++l)
                lfoStep[(size_t) l] = juce::MathConstants<float>::twoPi * lfoRates[(size_t) l] / (float) sr;

            for (int i = 0; i < n; ++i)
            {
                auto inL = buf.getSample (0, start + i);
                auto inR = chans > 1 ? buf.getSample (1, start + i) : inL;

                pre[0].push (inL); pre[1].push (inR);
                std::array<float, 2> x { pre[0].read (preDelay), pre[1].read (preDelay) };

                // Input diffusion: a few short all-passes smear the attack.
                for (int a = 0; a < diffusers; ++a)
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        auto& ap = allpass[(size_t) a][(size_t) ch];
                        auto delayed = ap.read (diffuserLengths[(size_t) a] * (float) (sr / 48000.0) - 1.0f);
                        auto v = x[(size_t) ch] + 0.6f * delayed;
                        ap.push (v);
                        x[(size_t) ch] = delayed - 0.6f * v;
                    }

                // Read lines, damp, mix with a Householder matrix, feed back.
                std::array<float, lines> o {};
                float sum = 0.0f;

                for (int l = 0; l < lines; ++l)
                {
                    auto& ph = lfoPhase[(size_t) l];
                    ph += lfoStep[(size_t) l];
                    if (ph > juce::MathConstants<float>::twoPi) ph -= juce::MathConstants<float>::twoPi;
                    auto v = fdn[(size_t) l].read (len[(size_t) l] - 1.0f - modDepth * (1.0f + std::sin (ph)));
                    damp[(size_t) l] = v + dampCoef * (damp[(size_t) l] - v);
                    o[(size_t) l] = damp[(size_t) l] * g[(size_t) l];
                    sum += o[(size_t) l];
                }

                auto h = sum * (2.0f / lines);

                for (int l = 0; l < lines; ++l)
                    fdn[(size_t) l].push (o[(size_t) l] - h + x[(size_t) (l & 1)] * 0.35f);

                auto wl = o[0] + o[2] + o[4] + o[6];
                auto wr = o[1] + o[3] + o[5] + o[7];
                auto mid = (wl + wr) * 0.5f, side = (wl - wr) * 0.5f * w;
                wl = wetFilter.process (mid + side, 0);
                wr = wetFilter.process (mid - side, 1);

                buf.setSample (0, start + i, inL * (1.0f - wet) + wl * wet);
                if (chans > 1)
                    buf.setSample (1, start + i, inR * (1.0f - wet) + wr * wet);
            }
        }

        double sr = 48000.0;
        static constexpr std::array<float, lines> baseLengths { 1557, 1617, 1491, 1422, 1277, 1356, 1188, 1116 };
        static constexpr std::array<float, diffusers> diffuserLengths { 142, 107, 379, 277 };
        std::array<DelayLine, lines> fdn;
        std::array<std::array<DelayLine, 2>, diffusers> allpass;
        std::array<DelayLine, 2> pre;
        std::array<float, lines> damp {}, lfoPhase {};
        static constexpr std::array<float, lines> lfoRates { 0.31f, 0.47f, 0.73f, 0.59f, 0.83f, 0.37f, 0.67f, 0.53f };
        Biquad wetFilter;
        float lastLow = -1;
    };

    //==============================================================================
    struct ChorusProcessor : Processor
    {
        enum { rate, depth, delay, feedback, mix };

        void prepare (double sampleRate, int maxBlock, int) override
        {
            chorus.prepare ({ sampleRate, (juce::uint32) maxBlock, 2 });
            chorus.reset();
        }

        void reset() override { chorus.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            chorus.setRate (juce::jlimit (0.01f, 20.0f, p[rate]));
            chorus.setDepth (p[depth] * 0.01f);
            chorus.setCentreDelay (juce::jlimit (1.0f, 99.0f, p[delay]));
            chorus.setFeedback (juce::jlimit (-0.95f, 0.95f, p[feedback] * 0.01f));
            chorus.setMix (p[mix] * 0.01f);

            juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), (size_t) channelsOf (buf), (size_t) start, (size_t) n);
            chorus.process (juce::dsp::ProcessContextReplacing<float> (block));
        }

        juce::dsp::Chorus<float> chorus;
    };

    //==============================================================================
    /** Drive stages shared by overdrive and amp: oversampled soft clipping without DC. */
    struct Saturator
    {
        void prepare (double rate, int maxBlock)
        {
            oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
            oversampler->initProcessing ((size_t) maxBlock);
            sr = rate;
        }

        void reset() { if (oversampler) oversampler->reset(); }

        /** stages of tanh with the given pre-gain; bias makes it asymmetric (warmer) without a DC step. */
        void process (juce::AudioBuffer<float>& buf, int start, int n, float preGain, int stages, float bias)
        {
            juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), 2, (size_t) start, (size_t) n);
            auto up = oversampler->processSamplesUp (block);
            auto offset = std::tanh (bias);

            for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
            {
                auto* d = up.getChannelPointer (ch);

                for (size_t i = 0; i < up.getNumSamples(); ++i)
                {
                    auto x = d[i] * preGain;

                    for (int s = 0; s < stages; ++s)
                        x = std::tanh (x + bias) - offset;

                    d[i] = x;
                }
            }

            oversampler->processSamplesDown (block);
        }

        double latencySeconds() const { return oversampler ? oversampler->getLatencyInSamples() / sr : 0.0; }

        std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
        double sr = 48000.0;
    };

    /** Mono-to-stereo helper: processors that need two channels get a copy of the left one. */
    inline void ensureStereo (juce::AudioBuffer<float>& buf, int start, int n)
    {
        if (buf.getNumChannels() < 2)
            return;
        juce::ignoreUnused (start, n);
    }

    struct OverdriveProcessor : Processor
    {
        enum { drive, tone, level };

        void prepare (double rate, int maxBlock, int) override { sr = rate; sat.prepare (rate, maxBlock); reset(); }
        void reset() override { sat.reset(); toneFilter.reset(); }
        double latencySeconds() const override { return sat.latencySeconds(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            if (buf.getNumChannels() < 2)
                return;

            auto pre = dbToGain (p[drive] * 0.36f);       // up to +36 dB into the clipper
            sat.process (buf, start, n, pre, 1, 0.2f);

            toneFilter.setCutoff (sr, 1000.0 * std::pow (12.0, p[tone] * 0.01)); // 1 kHz .. 12 kHz
            auto out = dbToGain (p[level]) * 0.8f;

            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = buf.getWritePointer (ch, start);
                for (int i = 0; i < n; ++i)
                    d[i] = toneFilter.process (d[i], ch) * out;
            }
        }

        double sr = 48000.0;
        Saturator sat;
        OnePole toneFilter;
    };

    //==============================================================================
    struct AmpProcessor : Processor
    {
        enum { gain, bass, mid, treble, presence, master, cabinet };

        void prepare (double rate, int maxBlock, int) override { sr = rate; sat.prepare (rate, maxBlock); reset(); last.fill (-1.0f); }
        void reset() override { sat.reset(); for (auto* f : filters()) f->reset(); }
        double latencySeconds() const override { return sat.latencySeconds(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            if (buf.getNumChannels() < 2)
                return;

            update (p);

            for (int ch = 0; ch < 2; ++ch)
                inputHp.processBlock (buf.getWritePointer (ch, start), n, ch);

            sat.process (buf, start, n, dbToGain (6.0f + p[gain] * 0.42f), 2, 0.15f);

            auto cab = (int) std::lround (p[cabinet]);
            auto out = dbToGain (p[master]) * 0.7f;

            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = buf.getWritePointer (ch, start);
                bassF.processBlock (d, n, ch);
                midF.processBlock (d, n, ch);
                trebleF.processBlock (d, n, ch);
                presenceF.processBlock (d, n, ch);

                if (cab != 3)
                {
                    cabHp.processBlock (d, n, ch);
                    cabBody.processBlock (d, n, ch);
                    cabLp1.processBlock (d, n, ch);
                    cabLp2.processBlock (d, n, ch);
                    cabLp3.processBlock (d, n, ch);
                }

                for (int i = 0; i < n; ++i)
                    d[i] *= out;
            }
        }

    private:
        void update (const float* p)
        {
            if (std::equal (p, p + 7, last.begin()))
                return;

            std::copy (p, p + 7, last.begin());
            auto knob = [] (float v) { return (v - 5.0f) * 2.4f; }; // 0..10 -> -12..+12 dB
            inputHp.set (Biquad::Type::highPass, sr, 70.0);
            bassF.set (Biquad::Type::lowShelf, sr, 120.0, 0.7, knob (p[bass]));
            midF.set (Biquad::Type::bell, sr, 700.0, 0.7, knob (p[mid]));
            trebleF.set (Biquad::Type::highShelf, sr, 3000.0, 0.7, knob (p[treble]));
            presenceF.set (Biquad::Type::highShelf, sr, 5000.0, 0.7, knob (p[presence]) * 0.5f);

            // Speaker cabinet models: roll-off, body resonance and a steep top end.
            switch ((int) std::lround (p[cabinet]))
            {
                case 0: // open 1x12
                    cabHp.set (Biquad::Type::highPass, sr, 80.0, 0.8);
                    cabBody.set (Biquad::Type::bell, sr, 2500.0, 1.2, 3.0);
                    cabLp1.set (Biquad::Type::lowPass, sr, 5000.0, 0.7);
                    cabLp2.set (Biquad::Type::lowPass, sr, 5500.0, 0.9);
                    cabLp3.set (Biquad::Type::lowPass, sr, 7000.0, 0.7);
                    break;
                case 1: // closed 4x12
                    cabHp.set (Biquad::Type::highPass, sr, 70.0, 1.1);
                    cabBody.set (Biquad::Type::bell, sr, 120.0, 1.0, 3.0);
                    cabLp1.set (Biquad::Type::lowPass, sr, 4500.0, 0.7);
                    cabLp2.set (Biquad::Type::lowPass, sr, 4500.0, 1.0);
                    cabLp3.set (Biquad::Type::lowPass, sr, 5000.0, 0.7);
                    break;
                default: // bass 1x15
                    cabHp.set (Biquad::Type::highPass, sr, 40.0, 0.8);
                    cabBody.set (Biquad::Type::bell, sr, 90.0, 1.0, 2.0);
                    cabLp1.set (Biquad::Type::lowPass, sr, 3000.0, 0.7);
                    cabLp2.set (Biquad::Type::lowPass, sr, 3500.0, 0.9);
                    cabLp3.set (Biquad::Type::lowPass, sr, 4500.0, 0.7);
                    break;
            }
        }

        std::array<Biquad*, 10> filters()
        { return { &inputHp, &bassF, &midF, &trebleF, &presenceF, &cabHp, &cabBody, &cabLp1, &cabLp2, &cabLp3 }; }

        double sr = 48000.0;
        Saturator sat;
        Biquad inputHp, bassF, midF, trebleF, presenceF, cabHp, cabBody, cabLp1, cabLp2, cabLp3;
        std::array<float, 7> last {};
    };

    //==============================================================================
    struct TapeProcessor : Processor
    {
        enum { drive, warmth, wow, mix };
        static constexpr double baseDelaySeconds = 0.001;

        void prepare (double rate, int, int) override
        {
            sr = rate;
            for (auto& d : lines) d.prepare ((int) (rate * 0.01) + 4);
            reset();
        }

        void reset() override { for (auto& d : lines) d.reset(); roll.reset(); phase = flutterPhase = 0.0; }
        double latencySeconds() const override { return baseDelaySeconds; }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto chans = channelsOf (buf);
            auto d = p[drive] * 0.01f, wet = p[mix] * 0.01f;
            auto g = 1.0f + d * 4.0f;
            roll.setCutoff (sr, 20000.0 * std::pow (0.3, p[warmth] * 0.01)); // 20 kHz .. 6 kHz
            auto depth = p[wow] * 0.01f * 0.0006f * (float) sr;                  // up to 0.6 ms
            auto base = (float) (baseDelaySeconds * sr);

            for (int i = 0; i < n; ++i)
            {
                phase += 0.5 / sr;
                flutterPhase += 6.0 / sr;
                if (phase > 1.0) phase -= 1.0;
                if (flutterPhase > 1.0) flutterPhase -= 1.0;

                auto mod = depth * (float) (0.8 * std::sin (juce::MathConstants<double>::twoPi * phase)
                                            + 0.2 * std::sin (juce::MathConstants<double>::twoPi * flutterPhase));

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto x = buf.getSample (ch, start + i);
                    auto sat = std::tanh (x * g) / std::tanh (g); // unity at full scale
                    auto shaped = (1.0f - d) * x + d * sat;
                    lines[(size_t) ch].push (roll.process (shaped, ch));
                    auto y = lines[(size_t) ch].read (base - 1.0f + mod);
                    buf.setSample (ch, start + i, x * (1.0f - wet) + y * wet);
                }
            }
        }

        double sr = 48000.0, phase = 0.0, flutterPhase = 0.0;
        std::array<DelayLine, 2> lines;
        OnePole roll;
    };

    //==============================================================================
    struct UtilityProcessor : Processor
    {
        enum { gain, polarity, mono, width };

        void prepare (double, int, int) override {}

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto g = dbToGain (p[gain]) * (p[polarity] > 0.5f ? -1.0f : 1.0f);
            auto chans = channelsOf (buf);

            if (chans < 2)
            {
                buf.applyGain (0, start, n, g);
                return;
            }

            auto* l = buf.getWritePointer (0, start);
            auto* r = buf.getWritePointer (1, start);
            auto w = p[mono] > 0.5f ? 0.0f : p[width] * 0.01f;

            for (int i = 0; i < n; ++i)
            {
                auto m = (l[i] + r[i]) * 0.5f, s = (l[i] - r[i]) * 0.5f * w;
                l[i] = (m + s) * g;
                r[i] = (m - s) * g;
            }
        }
    };

    struct PassThrough : Processor
    {
        void prepare (double, int, int) override {}
        void process (juce::AudioBuffer<float>&, int, int, const float*, const ProcessContext&) override {}
    };
}

std::function<std::unique_ptr<Processor>()> makeMoreProcessor (const juce::String& effectId);

std::function<std::unique_ptr<Processor>()> makeProcessor (const juce::String& id)
{
    if (id == "eq")         return [] { return std::make_unique<EqProcessor>(); };
    if (id == "compressor") return [] { return std::make_unique<CompressorProcessor>(); };
    if (id == "limiter")    return [] { return std::make_unique<LimiterProcessor>(); };
    if (id == "gate")       return [] { return std::make_unique<GateProcessor>(); };
    if (id == "deesser")    return [] { return std::make_unique<DeEsserProcessor>(); };
    if (id == "delay")      return [] { return std::make_unique<DelayProcessor>(); };
    if (id == "reverb")     return [] { return std::make_unique<ReverbProcessor>(); };
    if (id == "chorus")     return [] { return std::make_unique<ChorusProcessor>(); };
    if (id == "overdrive")  return [] { return std::make_unique<OverdriveProcessor>(); };
    if (id == "amp")        return [] { return std::make_unique<AmpProcessor>(); };
    if (id == "tape")       return [] { return std::make_unique<TapeProcessor>(); };
    if (id == "utility")    return [] { return std::make_unique<UtilityProcessor>(); };

    if (auto more = makeMoreProcessor (id))
        return more;

    return [] { return std::make_unique<PassThrough>(); };
}
}
