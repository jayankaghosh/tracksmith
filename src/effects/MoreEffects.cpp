// Descriptions of the milestone 3b effects and the ready-made chains.

#include "Registry.h"
#include "Processors.h"

namespace ts::effects
{
namespace
{
    ParamSpec p (const char* id, const char* name, float min, float max, float def, const char* unit = "", float centre = 0.0f)
    {
        ParamSpec s;
        s.id = id; s.name = name; s.min = min; s.max = max; s.def = def; s.unit = unit; s.skewCentre = centre;
        return s;
    }

    ParamSpec choice (const char* id, const char* name, juce::StringArray choices, int def = 0)
    {
        ParamSpec s;
        s.id = id; s.name = name; s.choices = choices; s.min = 0.0f; s.max = (float) choices.size() - 1.0f; s.def = (float) def;
        return s;
    }
}

std::vector<EffectInfo> moreEffects()
{
    std::vector<EffectInfo> list;

    list.push_back ({ "convolution", "Convolution Reverb", "Space", "Real-space reverb from impulse responses",
        { choice ("impulse", "Space", { "Small Room", "Medium Room", "Large Hall", "Plate", "Spring" }, 1),
          p ("predelay", "Pre-delay", 0, 200, 0, "ms", 40), p ("lowcut", "Low cut", 20, 1000, 100, "Hz", 200),
          p ("highcut", "High cut", 2000, 20000, 12000, "Hz", 8000), p ("mix", "Mix", 0, 100, 30, "%") },
        { { "Small Room", { { "impulse", 0 }, { "mix", 25 } } },
          { "Big Hall",   { { "impulse", 2 }, { "predelay", 20 }, { "mix", 30 } } } },
        makeProcessor ("convolution") });

    list.push_back ({ "pingpong", "Ping-Pong Delay", "Space", "Echoes bouncing left and right",
        { choice ("sync", "Sync", syncChoiceNames(), 4), p ("time", "Time", 1, 2000, 300, "ms", 300),
          p ("feedback", "Feedback", 0, 95, 40, "%"), p ("spread", "Spread", 0, 100, 100, "%"),
          p ("tone", "Tone", 1000, 20000, 6000, "Hz", 5000), p ("mix", "Mix", 0, 100, 25, "%") },
        { { "Wide",   { { "sync", 3 }, { "feedback", 40 }, { "spread", 100 } } },
          { "Eighth", { { "sync", 4 }, { "feedback", 35 } } } },
        makeProcessor ("pingpong") });

    list.push_back ({ "tapeecho", "Tape Echo", "Space", "Warm, wobbly echoes like a tape machine",
        { choice ("sync", "Sync", syncChoiceNames(), 0), p ("time", "Time", 20, 1500, 350, "ms", 300),
          p ("feedback", "Feedback", 0, 95, 45, "%"), p ("wow", "Wow", 0, 100, 20, "%"), p ("flutter", "Flutter", 0, 100, 15, "%"),
          p ("saturation", "Saturation", 0, 100, 30, "%"), p ("tone", "Tone", 1000, 12000, 3500, "Hz", 3500), p ("mix", "Mix", 0, 100, 30, "%") },
        { { "Vintage", { { "time", 320 }, { "feedback", 40 }, { "wow", 20 }, { "saturation", 30 } } },
          { "Dub",     { { "sync", 7 }, { "feedback", 70 }, { "tone", 2500 }, { "saturation", 50 }, { "mix", 35 } } } },
        makeProcessor ("tapeecho") });

    list.push_back ({ "tilt", "Tilt EQ", "Tone", "One knob from darker to brighter",
        { p ("tilt", "Tilt", -6, 6, 0, "dB"), p ("pivot", "Pivot", 200, 5000, 1000, "Hz", 1000) },
        { { "Warmer",   { { "tilt", -2 } } },
          { "Brighter", { { "tilt", 2 } } } },
        makeProcessor ("tilt") });

    list.push_back ({ "filter", "Filter", "Tone", "Low, high or band-pass with an optional sweep",
        { choice ("type", "Type", { "Low-pass", "High-pass", "Band-pass" }), p ("cutoff", "Cutoff", 20, 20000, 2000, "Hz", 1000),
          p ("resonance", "Resonance", 0, 100, 20, "%"), choice ("lfoSync", "Sweep sync", syncChoiceNames(), 0),
          p ("lfoRate", "Sweep rate", 0.05f, 10, 0.5f, "Hz", 1.0f), p ("lfoDepth", "Sweep depth", 0, 100, 0, "%") },
        { { "Low-pass Sweep",     { { "type", 0 }, { "cutoff", 800 }, { "resonance", 40 }, { "lfoSync", 2 }, { "lfoDepth", 60 } } },
          { "High-pass Clean-up", { { "type", 1 }, { "cutoff", 120 }, { "resonance", 0 } } } },
        makeProcessor ("filter") });

    list.push_back ({ "autowah", "Auto-Wah", "Tone", "A wah that follows how hard you play",
        { p ("sensitivity", "Sensitivity", 0, 100, 50, "%"), p ("low", "Low", 100, 1000, 300, "Hz", 300), p ("high", "High", 500, 5000, 2500, "Hz", 2000),
          p ("resonance", "Resonance", 0, 100, 60, "%"), p ("attack", "Attack", 1, 100, 5, "ms", 10), p ("release", "Release", 10, 500, 80, "ms", 100),
          p ("mix", "Mix", 0, 100, 100, "%") },
        { { "Funk Wah", { { "sensitivity", 60 }, { "resonance", 70 } } },
          { "Quack",    { { "sensitivity", 80 }, { "resonance", 85 }, { "low", 400 }, { "high", 3000 } } } },
        makeProcessor ("autowah") });

    list.push_back ({ "transient", "Transient Shaper", "Dynamics", "More or less punch on each hit",
        { p ("attack", "Attack", -100, 100, 40, "%"), p ("sustain", "Sustain", -100, 100, 0, "%"), p ("output", "Output", -24, 12, 0, "dB") },
        { { "More Attack", { { "attack", 60 } } },
          { "Softer Hits", { { "attack", -50 }, { "sustain", 20 } } } },
        makeProcessor ("transient") });

    list.push_back ({ "multiband", "Multiband Compressor", "Dynamics", "Separate control of lows, mids and highs",
        { p ("lowXover", "Low/mid", 60, 1000, 200, "Hz", 200), p ("highXover", "Mid/high", 1000, 12000, 3000, "Hz", 3000),
          p ("lowThresh", "Low threshold", -60, 0, -24, "dB"), p ("lowRatio", "Low ratio", 1, 10, 2, ":1"), p ("lowGain", "Low gain", -12, 12, 0, "dB"),
          p ("midThresh", "Mid threshold", -60, 0, -24, "dB"), p ("midRatio", "Mid ratio", 1, 10, 2, ":1"), p ("midGain", "Mid gain", -12, 12, 0, "dB"),
          p ("highThresh", "High threshold", -60, 0, -24, "dB"), p ("highRatio", "High ratio", 1, 10, 2, ":1"), p ("highGain", "High gain", -12, 12, 0, "dB"),
          p ("attack", "Attack", 1, 100, 10, "ms", 10), p ("release", "Release", 20, 1000, 150, "ms", 150) },
        { { "Master Polish", { { "lowThresh", -20 }, { "lowRatio", 2 }, { "midThresh", -18 }, { "midRatio", 1.8f },
                               { "highThresh", -22 }, { "highRatio", 2 }, { "highGain", 1 } } } },
        makeProcessor ("multiband") });

    list.push_back ({ "flanger", "Flanger", "Modulation", "Jet-plane sweep",
        { p ("rate", "Rate", 0.02f, 5, 0.25f, "Hz", 0.5f), p ("depth", "Depth", 0, 100, 60, "%"), p ("delay", "Delay", 0.1f, 10, 2, "ms"),
          p ("feedback", "Feedback", -95, 95, 50, "%"), p ("mix", "Mix", 0, 100, 50, "%") },
        { { "Jet",    { { "rate", 0.15f }, { "depth", 90 }, { "feedback", 75 } } },
          { "Subtle", { { "rate", 0.3f }, { "depth", 30 }, { "feedback", 20 }, { "mix", 35 } } } },
        makeProcessor ("flanger") });

    list.push_back ({ "phaser", "Phaser", "Modulation", "Swirling phase sweep",
        { p ("rate", "Rate", 0.02f, 5, 0.4f, "Hz", 0.5f), p ("depth", "Depth", 0, 100, 60, "%"), p ("centre", "Centre", 200, 2000, 800, "Hz", 700),
          p ("feedback", "Feedback", -95, 95, 40, "%"), p ("mix", "Mix", 0, 100, 50, "%") },
        { { "Slow Swirl", { { "rate", 0.15f }, { "depth", 70 } } },
          { "Fast",       { { "rate", 2.5f }, { "depth", 50 }, { "feedback", 20 } } } },
        makeProcessor ("phaser") });

    list.push_back ({ "tremolo", "Tremolo", "Modulation", "Pulsing volume",
        { choice ("sync", "Sync", syncChoiceNames(), 0), p ("rate", "Rate", 0.5f, 15, 5, "Hz", 4), p ("depth", "Depth", 0, 100, 50, "%"),
          choice ("shape", "Shape", { "Sine", "Triangle", "Square" }), p ("stereo", "Stereo", 0, 180, 0, "deg") },
        { { "Surf", { { "rate", 6 }, { "depth", 60 }, { "shape", 0 } } },
          { "Chop", { { "sync", 5 }, { "depth", 100 }, { "shape", 2 } } } },
        makeProcessor ("tremolo") });

    list.push_back ({ "vibrato", "Vibrato", "Modulation", "Wavering pitch",
        { p ("rate", "Rate", 0.5f, 10, 5, "Hz", 4), p ("depth", "Depth", 0, 100, 30, "%") },
        { { "Warble", { { "rate", 4 }, { "depth", 40 } } } },
        makeProcessor ("vibrato") });

    list.push_back ({ "rotary", "Rotary Speaker", "Modulation", "Spinning organ speaker",
        { choice ("speed", "Speed", { "Slow", "Fast" }), p ("accel", "Spin-up", 0.2f, 5, 1, "s"), p ("drive", "Drive", 0, 100, 20, "%"),
          p ("mix", "Mix", 0, 100, 100, "%") },
        { { "Slow", { { "speed", 0 } } },
          { "Fast", { { "speed", 1 } } } },
        makeProcessor ("rotary") });

    list.push_back ({ "widener", "Stereo Widener", "Modulation", "Wider stereo image",
        { p ("width", "Width", 0, 200, 150, "%"), p ("haas", "Haas delay", 0, 30, 0, "ms"), p ("lowMono", "Mono below", 20, 500, 120, "Hz", 120) },
        { { "Wide Vocals", { { "width", 160 }, { "haas", 8 } } } },
        makeProcessor ("widener") });

    list.push_back ({ "distortion", "Distortion / Fuzz", "Drive & Amp", "From gritty to fuzzy",
        { choice ("type", "Type", { "Distortion", "Fuzz" }), p ("drive", "Drive", 0, 100, 60, "%"), p ("tone", "Tone", 0, 100, 50, "%"),
          p ("level", "Level", -24, 12, -6, "dB") },
        { { "Fuzz",  { { "type", 1 }, { "drive", 80 } } },
          { "Heavy", { { "type", 0 }, { "drive", 85 }, { "tone", 45 } } } },
        makeProcessor ("distortion") });

    list.push_back ({ "bitcrusher", "Bitcrusher", "Drive & Amp", "Lo-fi digital crunch",
        { p ("bits", "Bits", 1, 16, 8), p ("downsample", "Downsample", 1, 32, 4, "x"), p ("mix", "Mix", 0, 100, 100, "%") },
        { { "Lo-fi", { { "bits", 12 }, { "downsample", 3 }, { "mix", 60 } } },
          { "8-bit", { { "bits", 8 }, { "downsample", 6 } } } },
        makeProcessor ("bitcrusher") });

    list.push_back ({ "denoise", "Noise Reduction", "Dynamics", "Removes steady hiss, hum and room noise",
        { p ("reduction", "Reduction", 0, 40, 18, "dB"), p ("sensitivity", "Sensitivity", 0, 100, 50, "%") },
        { { "Gentle",       { { "reduction", 10 }, { "sensitivity", 35 } } },
          { "Hiss and Hum", { { "reduction", 18 }, { "sensitivity", 55 } } },
          { "Strong",       { { "reduction", 30 }, { "sensitivity", 80 } } } },
        makeProcessor ("denoise") });

    list.push_back ({ "pitch", "Pitch Shifter", "Pitch & Utility", "Shift pitch without changing speed",
        { p ("semitones", "Semitones", -24, 24, 0, "st"), p ("cents", "Cents", -100, 100, 0, "ct"), p ("mix", "Mix", 0, 100, 100, "%") },
        { { "Octave Down", { { "semitones", -12 } } },
          { "Fifth Up",    { { "semitones", 7 }, { "mix", 50 } } } },
        makeProcessor ("pitch") });

    // Standard Auto-Tune controls: key and scale pick the notes, retune speed how fast the voice is pulled there.
    list.push_back ({ "autotune", "Auto-Tune", "Pitch & Utility", "Pulls the voice onto the notes of a key, from natural to robotic",
        { choice ("key", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0),
          choice ("scale", "Scale", { "Chromatic", "Major", "Minor" }, 0),
          p ("retune", "Retune speed", 0, 400, 40, "ms", 60), p ("amount", "Amount", 0, 100, 100, "%"),
          p ("mix", "Mix", 0, 100, 100, "%") },
        { { "Natural",   { { "retune", 60 }, { "amount", 90 } } },
          { "Pop",       { { "retune", 20 }, { "amount", 100 } } },
          { "Hard Tune", { { "retune", 0 }, { "amount", 100 } } },
          { "Gentle",    { { "retune", 150 }, { "amount", 70 } } } },
        makeProcessor ("autotune") });

    return list;
}

std::vector<ChainPreset> chainPresets()
{
    return {
        { "Vocal", "Gate, de-ess, level, presence and a plate",
          { { "gate", "Vocal" }, { "deesser", "Soft" }, { "compressor", "Vocal Leveler" }, { "eq", "Vocal Presence" }, { "reverb", "Vocal Plate" } } },
        { "Karaoke Voice", "Levelled and lifted, with a plate and a soft echo (nothing that delays what you hear)",
          { { "gate", "Vocal" }, { "compressor", "Karaoke Leveler" }, { "deesser", "Soft" }, { "eq", "Vocal Presence" },
            { "reverb", "Karaoke Plate" }, { "delay", "Karaoke Echo" } } },
        { "Acoustic Guitar", "Clarity, gentle glue and a room",
          { { "eq", "Guitar Clarity" }, { "compressor", "Gentle Glue" }, { "reverb", "Room" } } },
        { "Electric Clean", "Clean amp, chorus and slapback",
          { { "gate", "Guitar" }, { "amp", "Clean" }, { "chorus", "Subtle Doubler" }, { "delay", "Slapback" } } },
        { "Electric Crunch", "Drive into a crunchy amp with echo",
          { { "gate", "Guitar" }, { "overdrive", "Light Crunch" }, { "amp", "Crunch" }, { "delay", "Quarter" } } },
        { "Bass DI", "Even, tight and warm",
          { { "compressor", "Bass Squash" }, { "eq", "Bass Tighten" }, { "tape", "Warm Tape" } } },
        { "Master Bus", "Air, polish and a safe ceiling",
          { { "eq", "Air Lift" }, { "multiband", "Master Polish" }, { "limiter", "Master" } } },
    };
}
}
