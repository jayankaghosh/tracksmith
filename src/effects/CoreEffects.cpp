// Descriptions (controls, ranges, presets) of the core effects. The sound processing for each
// lives in its own file under src/effects/dsp and is attached via makeProcessor().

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

    const juce::StringArray offOn { "Off", "On" };
}

std::vector<EffectInfo> coreEffects()
{
    std::vector<EffectInfo> list;

    list.push_back ({ "reverb", "Reverb", "Space", "Room, plate and hall sounds",
        { p ("size", "Size", 0, 100, 50, "%"), p ("decay", "Decay", 0.2f, 12, 1.8f, "s", 2.0f), p ("damping", "Damping", 0, 100, 40, "%"),
          p ("predelay", "Pre-delay", 0, 200, 10, "ms", 40), p ("width", "Width", 0, 100, 100, "%"),
          p ("lowcut", "Low cut", 20, 1000, 150, "Hz", 200), p ("mix", "Mix", 0, 100, 25, "%") },
        { { "Room",        { { "size", 30 }, { "decay", 0.8f }, { "damping", 50 }, { "predelay", 5 },  { "mix", 20 } } },
          { "Vocal Plate", { { "size", 50 }, { "decay", 1.5f }, { "damping", 55 }, { "predelay", 30 }, { "lowcut", 250 }, { "mix", 13 } } },
          { "Karaoke Plate", { { "size", 60 }, { "decay", 2.0f }, { "damping", 50 }, { "predelay", 35 }, { "lowcut", 250 }, { "mix", 22 } } },
          { "Hall",        { { "size", 85 }, { "decay", 3.5f }, { "damping", 40 }, { "predelay", 30 }, { "mix", 25 } } },
          { "Chamber",     { { "size", 55 }, { "decay", 1.6f }, { "damping", 45 }, { "predelay", 15 }, { "mix", 22 } } },
          { "Ambience",    { { "size", 20 }, { "decay", 0.5f }, { "damping", 60 }, { "predelay", 0 },  { "mix", 18 } } } },
        makeProcessor ("reverb") });

    list.push_back ({ "delay", "Delay / Echo", "Space", "Tempo-synced echoes",
        { choice ("sync", "Sync", syncChoiceNames(), 3), p ("time", "Time", 1, 2000, 375, "ms", 300),
          p ("feedback", "Feedback", 0, 95, 30, "%"), p ("lowcut", "Low cut", 20, 2000, 120, "Hz", 300),
          p ("highcut", "High cut", 1000, 20000, 8000, "Hz", 6000), choice ("pingpong", "Ping-pong", offOn), p ("mix", "Mix", 0, 100, 25, "%") },
        { { "Slapback",      { { "sync", 0 }, { "time", 110 }, { "feedback", 5 },  { "mix", 30 } } },
          { "Quarter",       { { "sync", 3 }, { "feedback", 30 }, { "mix", 25 } } },
          { "Dotted Eighth", { { "sync", 7 }, { "feedback", 35 }, { "mix", 25 } } },
          { "Karaoke Echo",  { { "sync", 0 }, { "time", 320 }, { "feedback", 22 }, { "lowcut", 300 }, { "highcut", 5000 }, { "mix", 12 } } },
          { "Long Ambient",  { { "sync", 2 }, { "feedback", 55 }, { "highcut", 4000 }, { "mix", 20 } } } },
        makeProcessor ("delay") });

    list.push_back ({ "eq", "EQ", "Tone", "Four bands plus low and high cut",
        { p ("lowcut", "Low cut", 20, 1000, 20, "Hz", 120),
          p ("b1freq", "Low freq", 30, 500, 100, "Hz", 120), p ("b1gain", "Low", -18, 18, 0, "dB"), p ("b1q", "Low Q", 0.3f, 8, 0.8f, "", 1.4f),
          p ("b2freq", "Low-mid freq", 100, 3000, 500, "Hz", 600), p ("b2gain", "Low-mid", -18, 18, 0, "dB"), p ("b2q", "Low-mid Q", 0.3f, 8, 1, "", 1.4f),
          p ("b3freq", "High-mid freq", 500, 10000, 2500, "Hz", 2500), p ("b3gain", "High-mid", -18, 18, 0, "dB"), p ("b3q", "High-mid Q", 0.3f, 8, 1, "", 1.4f),
          p ("b4freq", "High freq", 2000, 20000, 8000, "Hz", 8000), p ("b4gain", "High", -18, 18, 0, "dB"), p ("b4q", "High Q", 0.3f, 8, 0.8f, "", 1.4f),
          p ("highcut", "High cut", 2000, 20000, 20000, "Hz", 8000) },
        { { "Vocal Presence", { { "lowcut", 90 }, { "b2freq", 300 }, { "b2gain", -2 }, { "b3freq", 3500 }, { "b3gain", 3 }, { "b4gain", 2 } } },
          { "Guitar Clarity", { { "lowcut", 80 }, { "b2freq", 400 }, { "b2gain", -3 }, { "b3freq", 2500 }, { "b3gain", 2 } } },
          { "Bass Tighten",   { { "lowcut", 35 }, { "b1freq", 80 }, { "b1gain", 2 }, { "b2freq", 250 }, { "b2gain", -3 } } },
          { "Air Lift",       { { "b4freq", 12000 }, { "b4gain", 4 } } },
          { "Telephone",      { { "lowcut", 400 }, { "highcut", 3500 }, { "b3freq", 1500 }, { "b3gain", 4 } } } },
        makeProcessor ("eq") });

    list.push_back ({ "compressor", "Compressor", "Dynamics", "Evens out levels",
        { p ("threshold", "Threshold", -60, 0, -18, "dB"), p ("ratio", "Ratio", 1, 20, 3, ":1", 4),
          p ("attack", "Attack", 0.1f, 100, 10, "ms", 10), p ("release", "Release", 10, 1000, 120, "ms", 150),
          p ("knee", "Knee", 0, 12, 6, "dB"), p ("makeup", "Makeup", 0, 24, 0, "dB"), p ("mix", "Mix", 0, 100, 100, "%") },
        { { "Gentle Glue",   { { "threshold", -14 }, { "ratio", 2 }, { "attack", 30 }, { "release", 200 }, { "knee", 6 }, { "makeup", 2 } } },
          { "Vocal Leveler", { { "threshold", -18 }, { "ratio", 3 }, { "attack", 5 },  { "release", 120 }, { "knee", 6 }, { "makeup", 4 } } },
          { "Karaoke Leveler", { { "threshold", -28 }, { "ratio", 4 }, { "attack", 3 },  { "release", 140 }, { "knee", 8 }, { "makeup", 10 } } },
          { "Punchy Drums",  { { "threshold", -16 }, { "ratio", 4 }, { "attack", 25 }, { "release", 80 },  { "makeup", 3 } } },
          { "Bass Squash",   { { "threshold", -20 }, { "ratio", 6 }, { "attack", 5 },  { "release", 150 }, { "makeup", 5 } } } },
        makeProcessor ("compressor") });

    list.push_back ({ "limiter", "Limiter", "Dynamics", "Stops peaks going over a ceiling",
        { p ("ceiling", "Ceiling", -12, 0, -1, "dB"), p ("release", "Release", 10, 1000, 100, "ms", 100), p ("gain", "Input gain", 0, 24, 0, "dB") },
        { { "Master",      { { "ceiling", -1 }, { "release", 100 }, { "gain", 0 } } },
          { "Loud Master", { { "ceiling", -1 }, { "release", 60 },  { "gain", 6 } } } },
        makeProcessor ("limiter") });

    list.push_back ({ "gate", "Noise Gate", "Dynamics", "Silences hiss and hum between notes",
        { p ("threshold", "Threshold", -80, 0, -50, "dB"), p ("range", "Range", -80, 0, -80, "dB"),
          p ("attack", "Attack", 0.1f, 50, 1, "ms", 5), p ("hold", "Hold", 0, 500, 50, "ms", 80), p ("release", "Release", 5, 2000, 150, "ms", 200) },
        { { "Guitar",      { { "threshold", -55 }, { "hold", 30 }, { "release", 120 } } },
          { "Tight Drums", { { "threshold", -35 }, { "hold", 10 }, { "release", 60 } } },
          { "Vocal",       { { "threshold", -50 }, { "range", -20 }, { "hold", 80 }, { "release", 250 } } } },
        makeProcessor ("gate") });

    list.push_back ({ "deesser", "De-esser", "Dynamics", "Tames harsh S sounds",
        { p ("frequency", "Frequency", 3000, 12000, 6500, "Hz", 6000), p ("threshold", "Threshold", -60, 0, -30, "dB"), p ("amount", "Amount", 0, 24, 8, "dB") },
        { { "Soft",   { { "threshold", -28 }, { "amount", 6 } } },
          { "Strong", { { "threshold", -34 }, { "amount", 12 } } } },
        makeProcessor ("deesser") });

    list.push_back ({ "chorus", "Chorus", "Modulation", "Thickens and widens",
        { p ("rate", "Rate", 0.05f, 5, 0.6f, "Hz", 0.8f), p ("depth", "Depth", 0, 100, 30, "%"), p ("delay", "Delay", 2, 30, 8, "ms"),
          p ("feedback", "Feedback", -90, 90, 0, "%"), p ("mix", "Mix", 0, 100, 40, "%") },
        { { "Subtle Doubler", { { "rate", 0.3f }, { "depth", 15 }, { "delay", 12 }, { "mix", 30 } } },
          { "Lush",           { { "rate", 0.8f }, { "depth", 55 }, { "delay", 8 },  { "mix", 50 } } } },
        makeProcessor ("chorus") });

    list.push_back ({ "overdrive", "Overdrive", "Drive & Amp", "Warm pedal-style drive",
        { p ("drive", "Drive", 0, 100, 40, "%"), p ("tone", "Tone", 0, 100, 50, "%"), p ("level", "Level", -24, 12, 0, "dB") },
        { { "Light Crunch",  { { "drive", 25 }, { "tone", 55 }, { "level", -3 } } },
          { "Classic Drive", { { "drive", 60 }, { "tone", 50 }, { "level", -6 } } } },
        makeProcessor ("overdrive") });

    list.push_back ({ "amp", "Amp + Cabinet", "Drive & Amp", "Guitar and bass amp with speaker cabinet",
        { p ("gain", "Gain", 0, 100, 40, "%"), p ("bass", "Bass", 0, 10, 5), p ("mid", "Mid", 0, 10, 5), p ("treble", "Treble", 0, 10, 5),
          p ("presence", "Presence", 0, 10, 5), p ("master", "Master", -24, 12, -6, "dB"),
          choice ("cabinet", "Cabinet", { "Open 1x12", "Closed 4x12", "Bass 1x15", "Off" }) },
        { { "Clean",    { { "gain", 15 }, { "treble", 6 }, { "master", -3 },  { "cabinet", 0 } } },
          { "Crunch",   { { "gain", 50 }, { "mid", 6 }, { "treble", 6 }, { "master", -8 }, { "cabinet", 1 } } },
          { "Lead",     { { "gain", 80 }, { "bass", 6 }, { "mid", 7 }, { "treble", 6 }, { "presence", 6 }, { "master", -12 }, { "cabinet", 1 } } },
          { "Bass Amp", { { "gain", 30 }, { "bass", 7 }, { "mid", 4 }, { "treble", 4 }, { "master", -4 }, { "cabinet", 2 } } } },
        makeProcessor ("amp") });

    list.push_back ({ "tape", "Tape Saturation", "Drive & Amp", "Warmth and glue of analog tape",
        { p ("drive", "Drive", 0, 100, 30, "%"), p ("warmth", "Warmth", 0, 100, 40, "%"), p ("wow", "Wow", 0, 100, 10, "%"), p ("mix", "Mix", 0, 100, 100, "%") },
        { { "Warm Tape", { { "drive", 35 }, { "warmth", 50 }, { "wow", 10 } } } },
        makeProcessor ("tape") });

    list.push_back ({ "utility", "Utility", "Pitch & Utility", "Gain, polarity, mono and width",
        { p ("gain", "Gain", -24, 24, 0, "dB"), choice ("polarity", "Polarity", { "Normal", "Inverted" }),
          choice ("mono", "Mono", offOn), p ("width", "Width", 0, 200, 100, "%") },
        { { "Utility", {} } },
        makeProcessor ("utility") });

    return list;
}
}
