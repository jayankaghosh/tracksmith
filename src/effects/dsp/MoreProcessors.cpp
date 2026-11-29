// Sound processing for the milestone 3b effects.
// Pitch shifting uses Signalsmith Stretch (MIT); convolution and the phaser use juce::dsp.

#include "../Processors.h"
#include "Biquad.h"
#include <signalsmith-stretch/signalsmith-stretch.h>

namespace ts::effects
{
namespace
{
    using namespace ts::dsp;

    constexpr float twoPi = juce::MathConstants<float>::twoPi;

    int channelsOf (const juce::AudioBuffer<float>& b) { return juce::jmin (2, b.getNumChannels()); }
    int choiceOf (float v) { return (int) std::lround (v); }

    /** Phase in [0, 1) that advances by rate / sampleRate each sample. */
    struct Lfo
    {
        float advance (double rate, double sampleRate) noexcept
        {
            phase += (float) (rate / sampleRate);
            phase -= std::floor (phase);
            return phase;
        }

        float phase = 0.0f;
    };

    /** State-variable filter (topology-preserving transform): low, band and high outputs at once. */
    struct Svf
    {
        struct Out { float low, band, high; };

        void set (double sampleRate, double freq, double q)
        {
            auto g = std::tan (juce::MathConstants<double>::pi * juce::jlimit (10.0, sampleRate * 0.45, freq) / sampleRate);
            k = (float) (1.0 / juce::jmax (0.3, q));
            a1 = (float) (1.0 / (1.0 + g * (g + k)));
            a2 = (float) g * a1;
            a3 = (float) g * a2;
        }

        Out process (float x, int ch) noexcept
        {
            auto& s1 = ic1[(size_t) (ch & 1)];
            auto& s2 = ic2[(size_t) (ch & 1)];
            auto v3 = x - s2;
            auto v1 = a1 * s1 + a2 * v3;
            auto v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1;
            s2 = 2.0f * v2 - s2;
            return { v2, v1, x - k * v1 - v2 };
        }

        void reset() noexcept { ic1 = {}; ic2 = {}; }

        float k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        std::array<float, 2> ic1 {}, ic2 {};
    };

    /** 2x oversampling around a waveshaper, so drive doesn't alias. */
    struct Oversampled
    {
        void prepare (double rate, int maxBlock)
        {
            oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
            oversampler->initProcessing ((size_t) maxBlock);
            sr = rate;
        }

        void reset() { if (oversampler) oversampler->reset(); }
        double latencySeconds() const { return oversampler ? oversampler->getLatencyInSamples() / sr : 0.0; }

        template <typename Shape>
        void process (juce::AudioBuffer<float>& buf, int start, int n, Shape&& shape)
        {
            juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), 2, (size_t) start, (size_t) n);
            auto up = oversampler->processSamplesUp (block);

            for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
            {
                auto* d = up.getChannelPointer (ch);
                for (size_t i = 0; i < up.getNumSamples(); ++i)
                    d[i] = shape (d[i]);
            }

            oversampler->processSamplesDown (block);
        }

        std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
        double sr = 48000.0;
    };

    //==============================================================================
    /** Reverb from impulse responses of five spaces, made when the effect is prepared and loaded
        into five convolution engines in the background, so switching spaces never loads anything. */
    struct ConvolutionProcessor : Processor
    {
        enum { impulse, predelay, lowcut, highcut, mix };
        static constexpr int numSpaces = 5;

        ConvolutionProcessor()
        {
            for (auto& e : engines)
                e = std::make_unique<juce::dsp::Convolution> (juce::dsp::Convolution::NonUniform { 512 }, queue);
        }

        static juce::AudioBuffer<float> makeImpulse (int space, double rate)
        {
            struct Shape { double length, rt60, damping; bool early, spring; };
            static const Shape shapes[numSpaces] = {
                { 0.6, 0.45, 6500.0, true,  false },   // Small Room
                { 1.3, 1.0,  5500.0, true,  false },   // Medium Room
                { 3.2, 2.6,  4500.0, true,  false },   // Large Hall
                { 2.2, 1.8,  9000.0, false, false },   // Plate
                { 1.8, 1.4,  3800.0, false, true  },   // Spring
            };

            auto& s = shapes[space];
            auto length = (int) (s.length * rate);
            juce::AudioBuffer<float> ir (2, length);
            ir.clear();

            for (int ch = 0; ch < 2; ++ch)
            {
                juce::Random rng (1234 + space * 17 + ch);
                OnePole tone;
                tone.setCutoff (rate, s.damping);
                Biquad springBand;
                springBand.set (Biquad::Type::bandPass, rate, 1800.0, 0.8);
                auto* d = ir.getWritePointer (ch);

                for (int i = 0; i < length; ++i)
                {
                    auto t = i / rate;
                    auto noise = rng.nextFloat() * 2.0f - 1.0f;
                    auto x = tone.process (noise, 0) * (float) std::exp (-6.9 * t / s.rt60);

                    if (s.spring)
                        x = springBand.process (x, 0) * 2.0f;

                    // A short fade-in keeps the very start from clicking.
                    d[i] = x * (float) juce::jmin (1.0, t / 0.003);
                }

                if (s.early)
                {
                    static const double times[] = { 0.007, 0.011, 0.017, 0.023, 0.031, 0.041 };
                    for (size_t r = 0; r < std::size (times); ++r)
                    {
                        auto at = (int) ((times[r] * (1.0 + 0.6 * space)) * rate) + ch * 13;
                        if (at < length)
                            d[at] += (0.5f - 0.06f * (float) r) * (r % 2 == 0 ? 1.0f : -1.0f);
                    }
                }

                if (s.spring) // the boing: echoes bouncing along the spring
                {
                    auto gap = (int) (0.034 * rate);
                    for (int i = length - 1; i >= gap; --i)
                        d[i] += 0.55f * d[i - gap];
                }
            }

            return ir;
        }

        void prepare (double rate, int maxBlock, int) override
        {
            sr = rate;
            blockSize = maxBlock;
            wet.setSize (2, maxBlock);

            for (int i = 0; i < numSpaces; ++i)
            {
                engines[(size_t) i]->prepare ({ rate, (juce::uint32) maxBlock, 2 });
                engines[(size_t) i]->loadImpulseResponse (makeImpulse (i, rate), rate, juce::dsp::Convolution::Stereo::yes,
                                                          juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
            }

            for (auto& l : pre) l.prepare ((int) (rate * 0.21));
            lastLow = lastHigh = -1;
            reset();
        }

        void reset() override
        {
            for (auto& e : engines) e->reset();
            for (auto& l : pre) l.reset();
            low.reset();
            high.reset();
        }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            if (buf.getNumChannels() < 2)
                return;

            auto space = juce::jlimit (0, numSpaces - 1, choiceOf (p[impulse]));

            if (space != current)
            {
                current = space;
                engines[(size_t) space]->reset();
            }

            if (p[lowcut] != lastLow)   { lastLow = p[lowcut];   low.set (Biquad::Type::highPass, sr, p[lowcut]); }
            if (p[highcut] != lastHigh) { lastHigh = p[highcut]; high.set (Biquad::Type::lowPass, sr, p[highcut]); }

            auto delay = (float) (p[predelay] * 0.001 * sr);
            auto m = p[mix] * 0.01f;

            for (int done = 0; done < n; done += blockSize)
            {
                auto len = juce::jmin (blockSize, n - done);

                for (int ch = 0; ch < 2; ++ch)
                    wet.copyFrom (ch, 0, buf, ch, start + done, len);

                juce::dsp::AudioBlock<float> block (wet.getArrayOfWritePointers(), 2, 0, (size_t) len);
                engines[(size_t) current]->process (juce::dsp::ProcessContextReplacing<float> (block));

                for (int ch = 0; ch < 2; ++ch)
                {
                    auto* w = wet.getWritePointer (ch);
                    auto* d = buf.getWritePointer (ch, start + done);

                    for (int i = 0; i < len; ++i)
                    {
                        pre[(size_t) ch].push (w[i]);
                        auto x = high.process (low.process (pre[(size_t) ch].read (delay), ch), ch);
                        d[i] = d[i] * (1.0f - m) + x * m;
                    }
                }
            }
        }

        juce::dsp::ConvolutionMessageQueue queue;
        std::array<std::unique_ptr<juce::dsp::Convolution>, numSpaces> engines;
        juce::AudioBuffer<float> wet;
        std::array<DelayLine, 2> pre;
        Biquad low, high;
        double sr = 48000.0;
        int blockSize = 512, current = -1;
        float lastLow = -1, lastHigh = -1;
    };

    //==============================================================================
    /** Echoes that bounce between the left and right speakers. */
    struct PingPongProcessor : Processor
    {
        enum { sync, time, feedback, spread, tone, mix };

        void prepare (double rate, int, int) override
        {
            sr = rate;
            for (auto& l : lines) l.prepare ((int) (rate * 4.5));
            delaySamples.reset (rate, 0.05);
            lastTone = -1;
            reset();
        }

        void reset() override
        {
            for (auto& l : lines) l.reset();
            toneFilter.reset();
        }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext& ctx) override
        {
            if (buf.getNumChannels() < 2)
                return;

            if (p[tone] != lastTone) { lastTone = p[tone]; toneFilter.setCutoff (sr, p[tone]); }

            auto seconds = syncedSeconds (choiceOf (p[sync]), p[time] * 0.001, ctx.bpm);
            delaySamples.setTargetValue ((float) juce::jlimit (1.0, sr * 4.4, seconds * sr));

            auto fb = juce::jlimit (0.0f, 0.95f, p[feedback] * 0.01f);
            auto m = p[mix] * 0.01f;
            auto width = p[spread] * 0.01f;
            auto* l = buf.getWritePointer (0, start);
            auto* r = buf.getWritePointer (1, start);

            for (int i = 0; i < n; ++i)
            {
                auto d = delaySamples.getNextValue();
                auto outL = lines[0].read (d - 1.0f);
                auto outR = lines[1].read (d - 1.0f);

                // The input enters on the left; each echo crosses to the other side.
                lines[0].push ((l[i] + r[i]) * 0.5f + fb * toneFilter.process (outR, 1));
                lines[1].push (fb * toneFilter.process (outL, 0));

                auto centre = (outL + outR) * 0.5f;
                auto wetL = centre + (outL - centre) * width;
                auto wetR = centre + (outR - centre) * width;

                l[i] = l[i] * (1.0f - m) + wetL * m;
                r[i] = r[i] * (1.0f - m) + wetR * m;
            }
        }

        double sr = 48000.0;
        std::array<DelayLine, 2> lines;
        juce::LinearSmoothedValue<float> delaySamples;
        OnePole toneFilter;
        float lastTone = -1;
    };

    //==============================================================================
    /** A tape machine echo: the time drifts (wow and flutter), repeats get darker and saturate. */
    struct TapeEchoProcessor : Processor
    {
        enum { sync, time, feedback, wow, flutter, saturation, tone, mix };

        void prepare (double rate, int, int) override
        {
            sr = rate;
            for (auto& l : lines) l.prepare ((int) (rate * 4.6));
            glide = (float) (1.0 - std::exp (-1.0 / (0.12 * rate)));
            current = -1.0f;
            lastTone = -1;
            lowCut.set (Biquad::Type::highPass, rate, 90.0);
            reset();
        }

        void reset() override
        {
            for (auto& l : lines) l.reset();
            toneFilter.reset();
            lowCut.reset();
        }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext& ctx) override
        {
            if (p[tone] != lastTone) { lastTone = p[tone]; toneFilter.setCutoff (sr, p[tone]); }

            auto seconds = syncedSeconds (choiceOf (p[sync]), p[time] * 0.001, ctx.bpm);
            auto target = (float) juce::jlimit (2.0, sr * 4.4, seconds * sr);

            if (current < 0.0f)
                current = target;

            auto fb = juce::jlimit (0.0f, 0.95f, p[feedback] * 0.01f);
            auto wowDepth = p[wow] * 0.01f * 0.004f * (float) sr;
            auto flutterDepth = p[flutter] * 0.01f * 0.0005f * (float) sr;
            auto drive = 1.0f + p[saturation] * 0.04f;
            auto m = p[mix] * 0.01f;
            auto chans = channelsOf (buf);

            for (int i = 0; i < n; ++i)
            {
                current += (target - current) * glide;
                auto w = std::sin (twoPi * wowLfo.advance (0.55, sr));
                auto f = std::sin (twoPi * flutterLfo.advance (6.3, sr));

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto d = juce::jmax (2.0f, current + wowDepth * (1.0f + w) + flutterDepth * (ch == 0 ? f : -f));
                    auto echo = lines[(size_t) ch].read (d - 1.0f);
                    auto shaped = std::tanh (toneFilter.process (lowCut.process (echo, ch), ch) * drive) / drive;
                    auto x = buf.getSample (ch, start + i);
                    lines[(size_t) ch].push (x + fb * shaped);
                    buf.setSample (ch, start + i, x * (1.0f - m) + shaped * m);
                }
            }
        }

        double sr = 48000.0;
        std::array<DelayLine, 2> lines;
        OnePole toneFilter;
        Biquad lowCut;
        Lfo wowLfo, flutterLfo;
        float glide = 0.0f, current = -1.0f, lastTone = -1;
    };

    //==============================================================================
    /** One knob from darker to brighter: a shelf above the pivot, with the overall level
        lowered by half the tilt so the lows go down as much as the highs go up. */
    struct TiltProcessor : Processor
    {
        enum { tilt, pivot };

        void prepare (double rate, int, int) override { sr = rate; lastTilt = lastPivot = -1000; reset(); }
        void reset() override { shelf.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            if (p[tilt] != lastTilt || p[pivot] != lastPivot)
            {
                lastTilt = p[tilt];
                lastPivot = p[pivot];
                shelf.set (Biquad::Type::highShelf, sr, p[pivot], 0.6, p[tilt]);
            }

            auto gain = dbToGain (-p[tilt] * 0.5f);

            for (int ch = 0; ch < channelsOf (buf); ++ch)
            {
                auto* d = buf.getWritePointer (ch, start);
                for (int i = 0; i < n; ++i)
                    d[i] = shelf.process (d[i], ch) * gain;
            }
        }

        double sr = 48000.0;
        Biquad shelf;
        float lastTilt = -1000, lastPivot = -1000;
    };

    //==============================================================================
    /** Four-pole low, high or band-pass filter with an optional sweep. */
    struct FilterProcessor : Processor
    {
        enum { type, cutoff, resonance, lfoSync, lfoRate, lfoDepth };

        void prepare (double rate, int, int) override { sr = rate; reset(); }
        void reset() override { a.reset(); b.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext& ctx) override
        {
            auto kind = juce::jlimit (0, 2, choiceOf (p[type]));
            auto res = p[resonance] * 0.01;
            auto qB = (kind == 2 ? 0.707 : 1.307) * std::pow (12.0 / 1.307, res);
            auto qA = kind == 2 ? 0.707 : 0.541;
            auto period = syncedSeconds (choiceOf (p[lfoSync]), 1.0 / juce::jmax (0.01f, p[lfoRate]), ctx.bpm);
            auto rate = 1.0 / juce::jmax (0.01, period);
            auto octaves = p[lfoDepth] * 0.01f * 3.0f;
            auto chans = channelsOf (buf);

            for (int done = 0; done < n; done += 16)
            {
                auto len = juce::jmin (16, n - done);
                auto mod = octaves * std::sin (twoPi * lfo.phase);

                for (int i = 0; i < len; ++i)
                    lfo.advance (rate, sr);

                auto fc = p[cutoff] * std::pow (2.0f, mod);
                a.set (sr, fc, qA);
                b.set (sr, fc, qB);

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto* d = buf.getWritePointer (ch, start + done);

                    for (int i = 0; i < len; ++i)
                    {
                        auto o1 = a.process (d[i], ch);
                        auto x1 = kind == 0 ? o1.low : kind == 1 ? o1.high : o1.band * a.k;
                        auto o2 = b.process (x1, ch);
                        d[i] = kind == 0 ? o2.low : kind == 1 ? o2.high : o2.band * b.k;
                    }
                }
            }
        }

        double sr = 48000.0;
        Svf a, b;
        Lfo lfo;
    };

    //==============================================================================
    /** A resonant band-pass whose frequency follows how hard you play. */
    struct AutoWahProcessor : Processor
    {
        enum { sensitivity, low, high, resonance, attack, release, mix };

        void prepare (double rate, int, int) override { sr = rate; reset(); }
        void reset() override { svf.reset(); env.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            env.set (sr, p[attack], p[release]);
            auto gain = 0.5f * std::pow (10.0f, p[sensitivity] / 50.0f);
            auto q = 1.0 + p[resonance] * 0.09;
            auto lo = p[low], hi = juce::jmax (p[low] * 1.2f, p[high]);
            auto m = p[mix] * 0.01f;
            auto chans = channelsOf (buf);

            for (int done = 0; done < n; done += 16)
            {
                auto len = juce::jmin (16, n - done);
                float level = 0.0f;

                for (int i = 0; i < len; ++i)
                {
                    float peak = 0.0f;
                    for (int ch = 0; ch < chans; ++ch)
                        peak = juce::jmax (peak, std::abs (buf.getSample (ch, start + done + i)));
                    level = env.process (peak);
                }

                auto amount = juce::jlimit (0.0f, 1.0f, level * gain);
                svf.set (sr, lo * std::pow (hi / lo, amount), q);

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto* d = buf.getWritePointer (ch, start + done);
                    for (int i = 0; i < len; ++i)
                        d[i] = d[i] * (1.0f - m) + svf.process (d[i], ch).band * svf.k * 2.0f * m;
                }
            }
        }

        double sr = 48000.0;
        Svf svf;
        Envelope env;
    };

    //==============================================================================
    /** Raises or lowers the start of each note (attack) and its ring-out (sustain), whatever the level. */
    struct TransientProcessor : Processor
    {
        enum { attack, sustain, output };

        void prepare (double rate, int, int) override
        {
            fast.set (rate, 0.5, 40.0);
            slow.set (rate, 20.0, 40.0);
            longTail.set (rate, 0.5, 400.0);
            reset();
        }

        void reset() override { fast.reset(); slow.reset(); longTail.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto chans = channelsOf (buf);
            auto att = p[attack] * 0.01f, sus = p[sustain] * 0.01f;

            for (int i = 0; i < n; ++i)
            {
                float peak = 0.0f;
                for (int ch = 0; ch < chans; ++ch)
                    peak = juce::jmax (peak, std::abs (buf.getSample (ch, start + i)));

                auto f = gainToDb (fast.process (peak));
                auto s = gainToDb (slow.process (peak));
                auto t = gainToDb (longTail.process (peak));

                auto attackDb = att * juce::jlimit (0.0f, 12.0f, f - s);
                auto sustainDb = sus * juce::jlimit (0.0f, 12.0f, t - f);
                auto g = dbToGain (juce::jlimit (-24.0f, 12.0f, attackDb + sustainDb) + p[output]);

                for (int ch = 0; ch < chans; ++ch)
                    buf.setSample (ch, start + i, buf.getSample (ch, start + i) * g);
            }
        }

        Envelope fast, slow, longTail;
    };

    //==============================================================================
    /** Three-band compressor. Linkwitz-Riley crossovers (with an all-pass on the low band to match
        the phase of the upper split), so the bands add back up flat when nothing is compressed. */
    struct MultibandProcessor : Processor
    {
        enum { lowXover, highXover, lowThresh, lowRatio, lowGain, midThresh, midRatio, midGain,
               highThresh, highRatio, highGain, attack, release };

        void prepare (double rate, int, int) override { sr = rate; lastLow = lastHigh = -1; reset(); }

        void reset() override
        {
            for (auto* f : { &lp1a, &lp1b, &hp1a, &hp1b, &lp2a, &lp2b, &hp2a, &hp2b, &ap2 })
                f->reset();
            for (auto& e : env) e.reset();
        }

        static float reductionDb (float levelDb, float thresh, float ratio)
        {
            auto over = levelDb - thresh;
            auto slope = 1.0f - 1.0f / juce::jmax (1.0f, ratio);

            if (over <= -3.0f) return 0.0f;
            if (over >= 3.0f)  return over * slope;
            return (over + 3.0f) * (over + 3.0f) / 12.0f * slope;   // 6 dB soft knee
        }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto f1 = p[lowXover], f2 = juce::jmax (p[highXover], p[lowXover] * 1.5f);

            if (f1 != lastLow || f2 != lastHigh)
            {
                lastLow = f1;
                lastHigh = f2;
                for (auto* f : { &lp1a, &lp1b }) f->set (Biquad::Type::lowPass, sr, f1);
                for (auto* f : { &hp1a, &hp1b }) f->set (Biquad::Type::highPass, sr, f1);
                for (auto* f : { &lp2a, &lp2b }) f->set (Biquad::Type::lowPass, sr, f2);
                for (auto* f : { &hp2a, &hp2b }) f->set (Biquad::Type::highPass, sr, f2);
                ap2.set (Biquad::Type::allPass, sr, f2);
            }

            for (auto& e : env)
                e.set (sr, p[attack], p[release]);

            const float thresh[] = { p[lowThresh], p[midThresh], p[highThresh] };
            const float ratio[]  = { p[lowRatio], p[midRatio], p[highRatio] };
            const float makeup[] = { p[lowGain], p[midGain], p[highGain] };
            auto chans = channelsOf (buf);

            for (int i = 0; i < n; ++i)
            {
                float band[3][2] {};
                float peak[3] {};

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto x = buf.getSample (ch, start + i);
                    auto lo = ap2.process (lp1b.process (lp1a.process (x, ch), ch), ch);
                    auto rest = hp1b.process (hp1a.process (x, ch), ch);
                    band[0][ch] = lo;
                    band[1][ch] = lp2b.process (lp2a.process (rest, ch), ch);
                    band[2][ch] = hp2b.process (hp2a.process (rest, ch), ch);

                    for (int b = 0; b < 3; ++b)
                        peak[b] = juce::jmax (peak[b], std::abs (band[b][ch]));
                }

                float gain[3];
                for (int b = 0; b < 3; ++b)
                    gain[b] = dbToGain (makeup[b] - reductionDb (gainToDb (env[(size_t) b].process (peak[b])), thresh[b], ratio[b]));

                for (int ch = 0; ch < chans; ++ch)
                    buf.setSample (ch, start + i, band[0][ch] * gain[0] + band[1][ch] * gain[1] + band[2][ch] * gain[2]);
            }
        }

        double sr = 48000.0;
        Biquad lp1a, lp1b, hp1a, hp1b, lp2a, lp2b, hp2a, hp2b, ap2;
        std::array<Envelope, 3> env;
        float lastLow = -1, lastHigh = -1;
    };

    //==============================================================================
    struct FlangerProcessor : Processor
    {
        enum { rate, depth, delay, feedback, mix };

        void prepare (double r, int, int) override { sr = r; for (auto& l : lines) l.prepare ((int) (r * 0.025)); reset(); }
        void reset() override { for (auto& l : lines) l.reset(); last = {}; }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto base = p[delay] * 0.001f * (float) sr;
            auto amount = p[depth] * 0.01f * 0.95f;
            auto fb = juce::jlimit (-0.95f, 0.95f, p[feedback] * 0.01f);
            auto m = p[mix] * 0.01f;
            auto chans = channelsOf (buf);

            for (int i = 0; i < n; ++i)
            {
                auto phase = lfo.advance (p[rate], sr);

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto sweep = 0.5f + 0.5f * std::sin (twoPi * (phase + (ch == 1 ? 0.25f : 0.0f)));
                    auto d = juce::jmax (1.0f, base * (1.0f - amount * sweep) + 0.05f * 0.001f * (float) sr);
                    auto x = buf.getSample (ch, start + i);
                    auto& line = lines[(size_t) ch];
                    line.push (x + fb * last[(size_t) ch]);
                    auto y = line.read (d);
                    last[(size_t) ch] = y;
                    buf.setSample (ch, start + i, x * (1.0f - m) + y * m);
                }
            }
        }

        double sr = 48000.0;
        std::array<DelayLine, 2> lines;
        std::array<float, 2> last {};
        Lfo lfo;
    };

    //==============================================================================
    struct PhaserProcessor : Processor
    {
        enum { rate, depth, centre, feedback, mix };

        void prepare (double r, int maxBlock, int) override
        {
            phaser.prepare ({ r, (juce::uint32) maxBlock, 2 });
            phaser.reset();
        }

        void reset() override { phaser.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            phaser.setRate (juce::jlimit (0.01f, 20.0f, p[rate]));
            phaser.setDepth (p[depth] * 0.01f);
            phaser.setCentreFrequency (juce::jlimit (50.0f, 5000.0f, p[centre]));
            phaser.setFeedback (juce::jlimit (-0.95f, 0.95f, p[feedback] * 0.01f));
            phaser.setMix (p[mix] * 0.01f);

            juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), (size_t) channelsOf (buf), (size_t) start, (size_t) n);
            phaser.process (juce::dsp::ProcessContextReplacing<float> (block));
        }

        juce::dsp::Phaser<float> phaser;
    };

    //==============================================================================
    struct TremoloProcessor : Processor
    {
        enum { sync, rate, depth, shape, stereo };

        void prepare (double r, int, int) override { sr = r; }

        /** Every shape starts at its peak (full volume), so a note isn't dipped the moment it starts. */
        static float wave (int kind, float phase)
        {
            switch (kind)
            {
                case 1:  return 4.0f * std::abs (phase - 0.5f) - 1.0f;                          // triangle
                case 2:  return std::tanh (4.0f * std::cos (twoPi * phase)) / std::tanh (4.0f); // soft square (no clicks)
                default: return std::cos (twoPi * phase);
            }
        }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext& ctx) override
        {
            auto period = syncedSeconds (choiceOf (p[sync]), 1.0 / juce::jmax (0.05f, p[rate]), ctx.bpm);
            auto hz = 1.0 / juce::jmax (0.01, period);
            auto amount = p[depth] * 0.01f;
            auto kind = choiceOf (p[shape]);
            auto offset = p[stereo] / 360.0f;
            auto chans = channelsOf (buf);

            for (int i = 0; i < n; ++i)
            {
                auto phase = lfo.advance (hz, sr);

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto ph = phase + (ch == 1 ? offset : 0.0f);
                    ph -= std::floor (ph);
                    auto g = 1.0f - amount * (0.5f - 0.5f * wave (kind, ph));
                    buf.setSample (ch, start + i, buf.getSample (ch, start + i) * g);
                }
            }
        }

        double sr = 48000.0;
        Lfo lfo;
    };

    //==============================================================================
    /** Pitch wobble from a delay whose length swings around a fixed centre (which is its latency). */
    struct VibratoProcessor : Processor
    {
        enum { rate, depth };
        static constexpr double centreSeconds = 0.0035, maxSwingSeconds = 0.003;

        void prepare (double r, int, int) override { sr = r; for (auto& l : lines) l.prepare ((int) (r * 0.01)); reset(); }
        void reset() override { for (auto& l : lines) l.reset(); }
        double latencySeconds() const override { return centreSeconds; }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto centre = (float) (centreSeconds * sr);
            auto swing = (float) (p[depth] * 0.01 * maxSwingSeconds * sr);
            auto chans = channelsOf (buf);

            for (int i = 0; i < n; ++i)
            {
                auto d = centre + swing * std::sin (twoPi * lfo.advance (p[rate], sr));

                for (int ch = 0; ch < chans; ++ch)
                {
                    lines[(size_t) ch].push (buf.getSample (ch, start + i));
                    buf.setSample (ch, start + i, lines[(size_t) ch].read (d));
                }
            }
        }

        double sr = 48000.0;
        std::array<DelayLine, 2> lines;
        Lfo lfo;
    };

    //==============================================================================
    /** Spinning organ speaker: a horn for the highs (Doppler and level swirl) and a drum for the lows,
        each speeding up and slowing down with its own inertia. */
    struct RotaryProcessor : Processor
    {
        enum { speed, accel, drive, mix };

        void prepare (double r, int, int) override
        {
            sr = r;
            horn.prepare ((int) (r * 0.01));
            split.set (Biquad::Type::lowPass, r, 800.0);
            splitHigh.set (Biquad::Type::highPass, r, 800.0);
            hornHz = 0.8f;
            drumHz = 0.7f;
            reset();
        }

        void reset() override { horn.reset(); split.reset(); splitHigh.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            if (buf.getNumChannels() < 2)
                return;

            auto fast = choiceOf (p[speed]) == 1;
            auto hornTarget = fast ? 6.7f : 0.8f, drumTarget = fast ? 5.8f : 0.7f;
            auto seconds = juce::jmax (0.05f, p[accel]);
            auto hornCoef = (float) (1.0 - std::exp (-1.0 / (seconds * 0.6 * sr)));
            auto drumCoef = (float) (1.0 - std::exp (-1.0 / (seconds * 1.6 * sr)));
            auto g = 1.0f + p[drive] * 0.04f;
            auto norm = 1.0f / std::tanh (g);
            auto base = (float) (0.0012 * sr), swing = (float) (0.00025 * sr);
            auto m = p[mix] * 0.01f;
            auto* l = buf.getWritePointer (0, start);
            auto* r = buf.getWritePointer (1, start);

            for (int i = 0; i < n; ++i)
            {
                hornHz += (hornTarget - hornHz) * hornCoef;
                drumHz += (drumTarget - drumHz) * drumCoef;
                auto hs = std::sin (twoPi * hornLfo.advance (hornHz, sr));
                auto ds = std::sin (twoPi * drumLfo.advance (drumHz, sr));

                auto x = std::tanh ((l[i] + r[i]) * 0.5f * g) * norm;
                auto lowPart = split.process (x, 0);
                horn.push (splitHigh.process (x, 0));

                auto hornL = horn.read (base + swing * hs) * (0.75f + 0.25f * hs);
                auto hornR = horn.read (base - swing * hs) * (0.75f - 0.25f * hs);
                auto drumL = lowPart * (0.85f + 0.15f * ds);
                auto drumR = lowPart * (0.85f - 0.15f * ds);

                l[i] = l[i] * (1.0f - m) + (hornL + drumL) * m;
                r[i] = r[i] * (1.0f - m) + (hornR + drumR) * m;
            }
        }

        double sr = 48000.0;
        DelayLine horn;
        Biquad split, splitHigh;
        Lfo hornLfo, drumLfo;
        float hornHz = 0.8f, drumHz = 0.7f;
    };

    //==============================================================================
    /** Wider stereo: more of the difference between the sides, kept mono in the lows,
        with an optional short delay on the right (Haas). */
    struct WidenerProcessor : Processor
    {
        enum { width, haas, lowMono };

        void prepare (double r, int, int) override { sr = r; haasLine.prepare ((int) (r * 0.035)); lastLow = -1; reset(); }
        void reset() override { haasLine.reset(); sideFilter.reset(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            if (buf.getNumChannels() < 2)
                return;

            if (p[lowMono] != lastLow) { lastLow = p[lowMono]; sideFilter.set (Biquad::Type::highPass, sr, p[lowMono]); }

            auto w = p[width] * 0.01f;
            auto d = (float) (p[haas] * 0.001 * sr);
            auto* l = buf.getWritePointer (0, start);
            auto* r = buf.getWritePointer (1, start);

            for (int i = 0; i < n; ++i)
            {
                auto mid = (l[i] + r[i]) * 0.5f;
                auto side = sideFilter.process ((l[i] - r[i]) * 0.5f, 0) * w;
                haasLine.push (mid - side);
                l[i] = mid + side;
                r[i] = haasLine.read (d);
            }
        }

        double sr = 48000.0;
        DelayLine haasLine;
        Biquad sideFilter;
        float lastLow = -1;
    };

    //==============================================================================
    struct DistortionProcessor : Processor
    {
        enum { type, drive, tone, level };

        void prepare (double r, int maxBlock, int) override
        {
            sr = r;
            shaper.prepare (r, maxBlock);
            tighten.set (Biquad::Type::highPass, r, 80.0);
            dcBlock.set (Biquad::Type::highPass, r, 20.0);
            reset();
        }

        void reset() override { shaper.reset(); tighten.reset(); dcBlock.reset(); toneFilter.reset(); }
        double latencySeconds() const override { return shaper.latencySeconds(); }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            if (buf.getNumChannels() < 2)
                return;

            for (int ch = 0; ch < 2; ++ch)
                tighten.processBlock (buf.getWritePointer (ch, start), n, ch);

            auto pre = dbToGain (p[drive] * 0.4f);   // up to +40 dB into the shaper

            if (choiceOf (p[type]) == 1)
                shaper.process (buf, start, n, [pre] (float x)
                {
                    // Fuzz: lopsided, hard-edged clipping that adds even harmonics.
                    auto v = x * pre * 2.0f;
                    return juce::jlimit (-0.9f, 0.9f, v > 0.0f ? std::tanh (3.0f * v) : std::tanh (0.8f * v));
                });
            else
                shaper.process (buf, start, n, [pre] (float x)
                {
                    return 0.6366f * std::atan (x * pre);
                });

            toneFilter.setCutoff (sr, 800.0 * std::pow (12.0, p[tone] * 0.01));
            auto out = dbToGain (p[level]) * 0.7f;

            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = buf.getWritePointer (ch, start);
                for (int i = 0; i < n; ++i)
                    d[i] = dcBlock.process (toneFilter.process (d[i], ch), ch) * out;
            }
        }

        double sr = 48000.0;
        Oversampled shaper;
        Biquad tighten, dcBlock;
        OnePole toneFilter;
    };

    //==============================================================================
    /** Fewer bits and a lower sample rate. The quantiser has a level at zero, so silence stays silent. */
    struct BitcrusherProcessor : Processor
    {
        enum { bits, downsample, mix };

        void prepare (double, int, int) override { reset(); }
        void reset() override { held = {}; counter = 0; }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto b = juce::jlimit (1, 16, choiceOf (p[bits]));
            auto steps = (float) juce::jmax (1, (1 << (b - 1)) - 1);
            auto every = juce::jlimit (1, 64, choiceOf (p[downsample]));
            auto m = p[mix] * 0.01f;
            auto chans = channelsOf (buf);

            for (int i = 0; i < n; ++i)
            {
                auto take = counter == 0;
                counter = (counter + 1) % every;

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto x = buf.getSample (ch, start + i);

                    if (take)
                        held[(size_t) ch] = std::round (juce::jlimit (-1.0f, 1.0f, x) * steps) / steps;

                    buf.setSample (ch, start + i, x * (1.0f - m) + held[(size_t) ch] * m);
                }
            }
        }

        std::array<float, 2> held {};
        int counter = 0;
    };

    //==============================================================================
    /** Pitch shift without changing speed (Signalsmith Stretch). The dry signal is delayed by the
        same amount so mixing the two never comb-filters. */
    //==============================================================================
    /** Noise reduction by spectral subtraction. Each frequency's noise floor is followed
        automatically (it drops at once to a quieter level and creeps up slowly), so steady hiss and
        hum are learned without a "learn" step, while notes held for seconds stay well above it.
        Gains are smoothed across time and neighbouring frequencies so what is left of the noise
        does not warble. Delay: one FFT frame. */
    struct NoiseReductionProcessor : Processor
    {
        enum { reduction, sensitivity };

        void prepare (double rate, int, int) override
        {
            sr = rate;
            order = rate > 60000.0 ? 12 : 11;
            size = 1 << order;
            hop = size / 4;
            bins = size / 2 + 1;
            fft = std::make_unique<juce::dsp::FFT> (order);
            window.resize ((size_t) size);

            for (int i = 0; i < size; ++i)   // sqrt-Hann for analysis and synthesis: their product sums to 2 at 75% overlap
                window[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / size));

            frame.assign ((size_t) size * 2, 0.0f);

            for (auto& c : chans)
            {
                c.in.assign ((size_t) size, 0.0f);
                c.acc.assign ((size_t) size, 0.0f);
                c.out.assign ((size_t) hop, 0.0f);
                c.power.assign ((size_t) bins, 0.0f);
                c.slow.assign ((size_t) bins, 0.0f);
                c.noise.assign ((size_t) bins, 0.0f);
                c.gain.assign ((size_t) bins, 1.0f);
            }

            raw.assign ((size_t) bins, 0.0f);
            // The floor creeps up by 1.5 dB a second, so it can follow noise that gets louder.
            risePerHop = std::pow (10.0f, 0.15f * (float) hop / (float) sr);
            warmUpFrames = juce::jmax (1, (int) (0.4 * sr / hop));
            reset();
        }

        void reset() override
        {
            for (auto& c : chans)
            {
                std::fill (c.in.begin(), c.in.end(), 0.0f);
                std::fill (c.acc.begin(), c.acc.end(), 0.0f);
                std::fill (c.out.begin(), c.out.end(), 0.0f);
                std::fill (c.power.begin(), c.power.end(), 0.0f);
                std::fill (c.slow.begin(), c.slow.end(), 0.0f);
                std::fill (c.noise.begin(), c.noise.end(), 0.0f);
                std::fill (c.gain.begin(), c.gain.end(), 1.0f);
                c.learned = false;
                c.frames = 0;
            }

            filled = size - hop;
            outPos = 0;
        }

        double latencySeconds() const override { return (size - 1) / sr; }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            juce::ScopedNoDenormals noDenormals;
            auto floorGain = juce::Decibels::decibelsToGain (-p[reduction]);
            auto overSubtract = 1.5f + 0.06f * p[sensitivity];
            auto numCh = channelsOf (buf);

            for (int i = 0; i < n; ++i)
            {
                for (int ch = 0; ch < 2; ++ch)
                    chans[(size_t) ch].in[(size_t) filled] = buf.getSample (juce::jmin (ch, numCh - 1), start + i);

                if (++filled == size)
                {
                    for (int ch = 0; ch < numCh; ++ch)
                        processFrame (chans[(size_t) ch], floorGain, overSubtract);

                    filled = size - hop;
                    outPos = 0;
                }

                for (int ch = 0; ch < numCh; ++ch)
                    buf.setSample (ch, start + i, chans[(size_t) ch].out[(size_t) outPos]);

                ++outPos;
            }
        }

    private:
        struct Channel
        {
            std::vector<float> in, acc, out, power, slow, noise, gain;
            bool learned = false;
            int frames = 0;
        };

        void processFrame (Channel& c, float floorGain, float overSubtract)
        {
            for (int i = 0; i < size; ++i)
                frame[(size_t) i] = c.in[(size_t) i] * window[(size_t) i];

            std::fill (frame.begin() + size, frame.end(), 0.0f);
            fft->performRealOnlyForwardTransform (frame.data());

            for (int k = 0; k < bins; ++k)
            {
                auto re = frame[(size_t) (2 * k)], im = frame[(size_t) (2 * k + 1)];
                auto pw = re * re + im * im;
                auto& smooth = c.power[(size_t) k];
                smooth = c.learned ? 0.7f * smooth + 0.3f * pw : pw;

                // The floor follows a much steadier copy of the level (about 0.2 s), so it lands near
                // the noise's average rather than on its lowest dips.
                auto& steady = c.slow[(size_t) k];
                steady = c.learned ? 0.95f * steady + 0.05f * pw : pw;

                // For the first moments the floor simply follows; after that it tracks the quietest level.
                auto& nf = c.noise[(size_t) k];
                nf = c.frames < warmUpFrames || steady < nf ? steady : nf * risePerHop;

                raw[(size_t) k] = smooth > 1.0e-20f ? juce::jlimit (floorGain, 1.0f, 1.0f - overSubtract * nf / smooth) : floorGain;
            }

            c.learned = true;
            c.frames = juce::jmin (c.frames + 1, warmUpFrames);

            for (int k = 0; k < bins; ++k)
            {
                // Average with the neighbours, then open quickly and close gently.
                auto g = (raw[(size_t) juce::jmax (0, k - 1)] + 2.0f * raw[(size_t) k] + raw[(size_t) juce::jmin (bins - 1, k + 1)]) * 0.25f;
                auto& held = c.gain[(size_t) k];
                held = g > held ? 0.3f * held + 0.7f * g : 0.75f * held + 0.25f * g;
                frame[(size_t) (2 * k)] *= held;
                frame[(size_t) (2 * k + 1)] *= held;

                // The inverse transform reads the mirrored (negative-frequency) half as well.
                if (k > 0 && k < bins - 1)
                {
                    frame[(size_t) (2 * (size - k))] *= held;
                    frame[(size_t) (2 * (size - k) + 1)] *= held;
                }
            }

            fft->performRealOnlyInverseTransform (frame.data());

            for (int i = 0; i < size; ++i)
                c.acc[(size_t) i] += frame[(size_t) i] * window[(size_t) i] * 0.5f;

            std::copy (c.acc.begin(), c.acc.begin() + hop, c.out.begin());
            std::copy (c.acc.begin() + hop, c.acc.end(), c.acc.begin());
            std::fill (c.acc.end() - hop, c.acc.end(), 0.0f);
            std::copy (c.in.begin() + hop, c.in.end(), c.in.begin());
        }

        double sr = 48000.0;
        int order = 11, size = 2048, hop = 512, bins = 1025, filled = 0, outPos = 0;
        float risePerHop = 1.0f;
        int warmUpFrames = 40;
        std::unique_ptr<juce::dsp::FFT> fft;
        std::vector<float> window, frame, raw;
        std::array<Channel, 2> chans;
    };

    struct PitchProcessor : Processor
    {
        enum { semitones, cents, mix };

        void prepare (double rate, int maxBlock, int) override
        {
            blockSize = maxBlock;
            stretch.presetDefault (2, (float) rate);
            latency = stretch.inputLatency() + stretch.outputLatency();
            sr = rate;

            for (auto* b : { &in, &out })
                b->setSize (2, maxBlock);

            for (auto& l : dry) l.prepare (latency + 8);
            lastShift = 1000.0f;
            reset();
        }

        void reset() override
        {
            stretch.reset();
            for (auto& l : dry) l.reset();
        }

        double latencySeconds() const override { return latency / sr; }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto shift = p[semitones] + p[cents] * 0.01f;

            if (shift != lastShift)
            {
                lastShift = shift;
                stretch.setTransposeSemitones (shift);
            }

            auto m = p[mix] * 0.01f;
            auto chans = channelsOf (buf);

            for (int done = 0; done < n; done += blockSize)
            {
                auto len = juce::jmin (blockSize, n - done);

                for (int ch = 0; ch < 2; ++ch)
                    in.copyFrom (ch, 0, buf, juce::jmin (ch, chans - 1), start + done, len);

                stretch.process (in.getArrayOfReadPointers(), len, out.getArrayOfWritePointers(), len);

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto* d = buf.getWritePointer (ch, start + done);
                    auto* w = out.getReadPointer (ch);
                    auto& line = dry[(size_t) ch];

                    for (int i = 0; i < len; ++i)
                    {
                        line.push (d[i]);
                        d[i] = line.read ((float) latency) * (1.0f - m) + w[i] * m;
                    }
                }
            }
        }

        signalsmith::stretch::SignalsmithStretch<float> stretch { 42L };
        juce::AudioBuffer<float> in, out;
        std::array<DelayLine, 2> dry;
        double sr = 48000.0;
        int blockSize = 512, latency = 0;
        float lastShift = 1000.0f;
    };

    //==============================================================================
    /** Auto-Tune, done the way the standard tools do it: the sung pitch is measured (YIN) many times a
        second, the nearest note of the chosen key and scale becomes the target, and the voice is moved
        towards it at the retune speed (0 snaps instantly, the "hard tune" sound; slower keeps vibrato).
        The shift keeps the voice's own formants so it doesn't turn chipmunk. Pitch is measured on the
        same stretch of audio the shifter is working on, so corrections land on the right note. */
    struct AutoTuneProcessor : Processor
    {
        enum { key, scale, retune, amount, mix };
        static constexpr int hop = 128;            // how often the pitch is measured (about every 3 ms)
        static constexpr float minHz = 70.0f, maxHz = 1000.0f;

        void prepare (double rate, int maxBlock, int) override
        {
            sr = rate;
            // ~45 ms analysis: short enough to sing through, long enough for a deep voice.
            stretch.configure (2, (int) (rate * 0.045), (int) (rate * 0.0075));
            stretch.setFormantFactor (1.0f, true);
            latency = stretch.inputLatency() + stretch.outputLatency();

            decimation = rate > 64000.0 ? 4 : 2;
            auto detectRate = rate / decimation;
            minTau = juce::jmax (2, (int) (detectRate / maxHz));
            maxTau = (int) (detectRate / minHz);
            window = maxTau;
            // Measure the audio the shifter is busy with: centred on its analysis point.
            detectOffset = juce::jmax (0, stretch.inputLatency() / decimation - (window + maxTau) / 2);
            ring.assign (ringSize, 0.0f);
            frame.assign ((size_t) (window + maxTau), 0.0f);
            diff.assign ((size_t) maxTau + 1, 0.0f);

            for (auto* b : { &in, &out })
                b->setSize (2, juce::jmax (hop, maxBlock));

            for (auto& l : dry) l.prepare (latency + 8);
            reset();
        }

        void reset() override
        {
            stretch.reset();
            std::fill (ring.begin(), ring.end(), 0.0f);
            for (auto& l : dry) l.reset();
            written = 0; decimateSum = 0.0f; decimateCount = 0;
            untilDetect = hop;
            correction = 0.0f;
            lastNote = -1;
            stretch.setTransposeSemitones (0.0f);
        }

        double latencySeconds() const override { return latency / sr; }

        void process (juce::AudioBuffer<float>& buf, int start, int n, const float* p, const ProcessContext&) override
        {
            auto m = p[mix] * 0.01f;
            auto chans = channelsOf (buf);

            for (int done = 0; done < n;)
            {
                auto len = juce::jmin (n - done, untilDetect);

                for (int ch = 0; ch < 2; ++ch)
                    in.copyFrom (ch, 0, buf, juce::jmin (ch, chans - 1), start + done, len);

                // Mono, low-passed and decimated for pitch measuring.
                for (int i = 0; i < len; ++i)
                {
                    decimateSum += 0.5f * (in.getSample (0, i) + in.getSample (1, i));

                    if (++decimateCount == decimation)
                    {
                        ring[(size_t) (written++ & (ringSize - 1))] = decimateSum / (float) decimation;
                        decimateSum = 0.0f;
                        decimateCount = 0;
                    }
                }

                stretch.process (in.getArrayOfReadPointers(), len, out.getArrayOfWritePointers(), len);

                for (int ch = 0; ch < chans; ++ch)
                {
                    auto* d = buf.getWritePointer (ch, start + done);
                    auto* w = out.getReadPointer (ch);
                    auto& line = dry[(size_t) ch];

                    for (int i = 0; i < len; ++i)
                    {
                        line.push (d[i]);
                        d[i] = line.read ((float) latency) * (1.0f - m) + w[i] * m;
                    }
                }

                done += len;

                if ((untilDetect -= len) == 0)
                {
                    untilDetect = hop;
                    retarget (p);
                }
            }
        }

        /** Measures the pitch and moves the correction towards the nearest allowed note. */
        void retarget (const float* p)
        {
            auto hz = measure();
            float wanted = 0.0f;
            auto speedMs = p[retune];
            auto tau = hz > 0.0f ? speedMs * 0.5f : 30.0f;   // without a note, ease back to no correction

            if (hz > 0.0f)
            {
                auto midi = 69.0f + 12.0f * std::log2 (hz / 440.0f);
                auto note = nearestNote (midi, (int) p[key], (int) p[scale]);
                wanted = (float) (note - midi) * p[amount] * 0.01f;
                stretch.setFormantBase ((float) (hz / sr));
            }
            else
            {
                lastNote = -1;
            }

            auto hopMs = 1000.0f * (float) hop / (float) sr;
            auto follow = tau <= 0.5f ? 1.0f : 1.0f - std::exp (-hopMs / tau);
            correction += (wanted - correction) * follow;
            stretch.setTransposeSemitones (correction);
        }

        /** The nearest note of the scale, staying on the current one until another is clearly closer. */
        int nearestNote (float midi, int keyIndex, int scaleIndex)
        {
            static constexpr int major[] = { 0, 2, 4, 5, 7, 9, 11 }, minor[] = { 0, 2, 3, 5, 7, 8, 10 };
            auto allowed = [&] (int note)
            {
                auto degree = ((note - keyIndex) % 12 + 12) % 12;

                if (scaleIndex == 1) return std::find (std::begin (major), std::end (major), degree) != std::end (major);
                if (scaleIndex == 2) return std::find (std::begin (minor), std::end (minor), degree) != std::end (minor);
                return true;
            };

            int best = -1;

            for (int note = (int) std::round (midi) - 3; note <= (int) std::round (midi) + 3; ++note)
                if (allowed (note) && (best < 0 || std::abs (note - midi) < std::abs (best - midi)))
                    best = note;

            if (lastNote >= 0 && allowed (lastNote) && std::abs (lastNote - midi) < std::abs (best - midi) + 0.15f)
                best = lastNote;

            lastNote = best;
            return best;
        }

        /** YIN on the decimated input; 0 for silence, noise or anything without a clear pitch. */
        float measure()
        {
            auto length = window + maxTau;
            auto from = written - detectOffset - length;

            if (from < 0)
                return 0.0f;

            double energy = 0.0;

            for (int i = 0; i < length; ++i)
            {
                frame[(size_t) i] = ring[(size_t) ((from + i) & (ringSize - 1))];
                energy += frame[(size_t) i] * frame[(size_t) i];
            }

            if (std::sqrt (energy / length) < 0.003)   // below -50 dB: nothing sung
                return 0.0f;

            float running = 0.0f;
            diff[0] = 1.0f;

            for (int tau = 1; tau <= maxTau; ++tau)
            {
                float d = 0.0f;

                for (int j = 0; j < window; ++j)
                {
                    auto delta = frame[(size_t) j] - frame[(size_t) (j + tau)];
                    d += delta * delta;
                }

                running += d;
                diff[(size_t) tau] = running > 0.0f ? d * (float) tau / running : 1.0f;
            }

            int found = -1;

            for (int tau = minTau; tau < maxTau; ++tau)
                if (diff[(size_t) tau] < 0.15f)
                {
                    while (tau + 1 < maxTau && diff[(size_t) tau + 1] < diff[(size_t) tau])
                        ++tau;

                    found = tau;
                    break;
                }

            if (found < 0)
                return 0.0f;

            // Parabolic interpolation between neighbouring lags for sub-sample accuracy.
            auto a = diff[(size_t) found - 1], b = diff[(size_t) found], c = diff[(size_t) found + 1];
            auto denom = a - 2.0f * b + c;
            auto exact = (float) found + (std::abs (denom) > 1.0e-9f ? 0.5f * (a - c) / denom : 0.0f);
            return (float) (sr / decimation) / exact;
        }

        static constexpr int ringSize = 8192;
        signalsmith::stretch::SignalsmithStretch<float> stretch { 7L };
        juce::AudioBuffer<float> in, out;
        std::array<DelayLine, 2> dry;
        std::vector<float> ring, frame, diff;
        double sr = 48000.0;
        int latency = 0, decimation = 2, minTau = 2, maxTau = 300, window = 300, detectOffset = 0;
        juce::int64 written = 0;
        float decimateSum = 0.0f;
        int decimateCount = 0, untilDetect = hop, lastNote = -1;
        float correction = 0.0f;
    };

    template <typename T>
    std::function<std::unique_ptr<Processor>()> factory() { return [] { return std::make_unique<T>(); }; }
}

std::function<std::unique_ptr<Processor>()> makeMoreProcessor (const juce::String& id)
{
    if (id == "convolution") return factory<ConvolutionProcessor>();
    if (id == "pingpong")    return factory<PingPongProcessor>();
    if (id == "tapeecho")    return factory<TapeEchoProcessor>();
    if (id == "tilt")        return factory<TiltProcessor>();
    if (id == "filter")      return factory<FilterProcessor>();
    if (id == "autowah")     return factory<AutoWahProcessor>();
    if (id == "transient")   return factory<TransientProcessor>();
    if (id == "multiband")   return factory<MultibandProcessor>();
    if (id == "flanger")     return factory<FlangerProcessor>();
    if (id == "phaser")      return factory<PhaserProcessor>();
    if (id == "tremolo")     return factory<TremoloProcessor>();
    if (id == "vibrato")     return factory<VibratoProcessor>();
    if (id == "rotary")      return factory<RotaryProcessor>();
    if (id == "widener")     return factory<WidenerProcessor>();
    if (id == "distortion")  return factory<DistortionProcessor>();
    if (id == "bitcrusher")  return factory<BitcrusherProcessor>();
    if (id == "pitch")       return factory<PitchProcessor>();
    if (id == "denoise")     return factory<NoiseReductionProcessor>();
    if (id == "autotune")    return factory<AutoTuneProcessor>();
    return {};
}
}
