#include "DrumPattern.h"

namespace ts
{
namespace
{
    constexpr int gmNotes[numDrumVoices] = { 36, 38, 37, 39, 42, 46, 45, 47, 50, 49, 51 };
    const char* const names[numDrumVoices] = { "Kick", "Snare", "Rim", "Clap", "Closed hat", "Open hat",
                                               "Low tom", "Mid tom", "High tom", "Crash", "Ride" };

    /** A repeatable value in -1..1 from a few integers. */
    double hashUnit (int a, int b, int c, int d)
    {
        auto h = (juce::uint32) a * 73856093u ^ (juce::uint32) b * 19349663u ^ (juce::uint32) c * 83492791u ^ (juce::uint32) d * 2654435761u;
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        return (double) (h & 0xffffff) / (double) 0x7fffff - 1.0;
    }

    /** Swing as a warp of the position inside a unit (a beat for eighth swing, half a beat for
        sixteenth swing): the middle moves later by swing/6 of the unit, the halves stretch to fit. */
    double warp (double p, double swing)
    {
        auto mid = 0.5 + swing / 6.0;
        return p < 0.5 ? p * mid / 0.5 : mid + (p - 0.5) * (1.0 - mid) / 0.5;
    }
}

int drumNoteFor (DrumVoice v)              { return gmNotes[(int) v]; }
juce::String drumVoiceName (DrumVoice v)   { return names[(int) v]; }

std::optional<DrumVoice> drumVoiceForNote (int note)
{
    for (int i = 0; i < numDrumVoices; ++i)
        if (gmNotes[i] == note)
            return (DrumVoice) i;

    return std::nullopt;
}

DrumPattern::DrumPattern (int bpb, int spb, int b, int unit)
    : beatsPerBar (juce::jlimit (1, 16, bpb)), stepsPerBeat (spb == 8 ? 8 : spb == 2 ? 2 : 4), bars (juce::jlimit (1, 64, b)),
      beatUnit (unit == 8 ? 8 : 4)
{
    for (auto& v : steps)
        v.assign ((size_t) numSteps(), 0);
}

int DrumPattern::velocity (DrumVoice v, int step) const
{
    auto& row = steps[(size_t) v];
    return juce::isPositiveAndBelow (step, (int) row.size()) ? row[(size_t) step] : 0;
}

void DrumPattern::set (DrumVoice v, int step, int vel)
{
    auto& row = steps[(size_t) v];

    if (juce::isPositiveAndBelow (step, (int) row.size()))
        row[(size_t) step] = (juce::uint8) juce::jlimit (0, 127, vel);
}

bool DrumPattern::isEmpty() const
{
    for (auto& row : steps)
        for (auto v : row)
            if (v > 0)
                return false;

    return true;
}

std::vector<DrumNote> DrumPattern::notes (double totalBeats, int seed) const
{
    std::vector<DrumNote> out;
    auto length = lengthBeats();

    if (length <= 0.0 || totalBeats <= 0.0)
        return out;

    auto stepBeats = 1.0 / stepsPerBeat;
    // Swing works on pairs: sixteenth swing within each eighth note, eighth swing within each quarter.
    auto unit = swingEighths ? beatUnit / 4.0 : beatUnit / 8.0;

    for (int rep = 0; rep * length < totalBeats; ++rep)
        for (int s = 0; s < numSteps(); ++s)
        {
            auto onGrid = rep * length + s * stepBeats;

            if (onGrid >= totalBeats)
                break;

            auto unitStart = std::floor (onGrid / unit + 1.0e-9) * unit;
            auto beat = swing > 0.0f ? unitStart + unit * warp ((onGrid - unitStart) / unit, juce::jlimit (0.0f, 1.0f, swing))
                                     : onGrid;

            for (int v = 0; v < numDrumVoices; ++v)
            {
                int vel = steps[(size_t) v][(size_t) s];

                if (vel <= 0)
                    continue;

                auto b = beat;

                if (humanize > 0.0f)
                {
                    b += humanize * 0.02 * hashUnit (seed, rep, s, v);
                    vel += juce::roundToInt (humanize * 15.0 * hashUnit (seed + 1, rep, s, v + 31));
                }

                out.push_back ({ (DrumVoice) v, juce::jmax (0.0, b), 0.1, juce::jlimit (1, 127, vel) });
            }
        }

    return out;
}

DrumPattern DrumPattern::withStepsPerBeat (int spb) const
{
    DrumPattern p (beatsPerBar, spb, bars, beatUnit);
    p.swing = swing; p.swingEighths = swingEighths; p.humanize = humanize;

    for (int v = 0; v < numDrumVoices; ++v)
        for (int s = 0; s < numSteps(); ++s)
            if (auto vel = velocity ((DrumVoice) v, s); vel > 0)
            {
                auto pos = s * p.stepsPerBeat;

                if (pos % stepsPerBeat == 0)
                    p.set ((DrumVoice) v, pos / stepsPerBeat, vel);
            }

    return p;
}

DrumPattern DrumPattern::withBars (int newBars) const
{
    DrumPattern p (beatsPerBar, stepsPerBeat, newBars, beatUnit);
    p.swing = swing; p.swingEighths = swingEighths; p.humanize = humanize;

    for (int v = 0; v < numDrumVoices; ++v)
        for (int s = 0; s < p.numSteps(); ++s)
            p.set ((DrumVoice) v, s, velocity ((DrumVoice) v, s % numSteps()));

    return p;
}

juce::String DrumPattern::toString() const
{
    // "drums1 beats steps bars swing eighths humanize | hex velocities per voice ..."
    juce::StringArray parts;
    parts.add ("drums2 " + juce::String (beatsPerBar) + " " + juce::String (stepsPerBeat) + " " + juce::String (bars) + " "
               + juce::String (swing, 4) + " " + juce::String (swingEighths ? 1 : 0) + " " + juce::String (humanize, 4)
               + " " + juce::String (beatUnit));

    for (auto& row : steps)
        parts.add (juce::String::toHexString (row.data(), (int) row.size(), 0));

    return parts.joinIntoString ("|");
}

std::optional<DrumPattern> DrumPattern::fromString (const juce::String& text)
{
    auto parts = juce::StringArray::fromTokens (text, "|", {});

    if (parts.size() != numDrumVoices + 1)
        return std::nullopt;

    auto head = juce::StringArray::fromTokens (parts[0], " ", {});

    // drums1 (before 6/8 support) has no beat unit: it was always a quarter note.
    auto v1 = head.size() == 7 && head[0] == "drums1", v2 = head.size() == 8 && head[0] == "drums2";

    if (! v1 && ! v2)
        return std::nullopt;

    DrumPattern p (head[1].getIntValue(), head[2].getIntValue(), head[3].getIntValue(), v2 ? head[7].getIntValue() : 4);
    auto unit = [] (float v) { return std::isfinite (v) ? juce::jlimit (0.0f, 1.0f, v) : 0.0f; };
    p.swing = unit (head[4].getFloatValue());
    p.swingEighths = head[5].getIntValue() != 0;
    p.humanize = unit (head[6].getFloatValue());

    for (int v = 0; v < numDrumVoices; ++v)
    {
        auto hex = parts[v + 1];

        if (hex.length() != p.numSteps() * 2)
            return std::nullopt;

        for (int s = 0; s < p.numSteps(); ++s)
            p.set ((DrumVoice) v, s, hex.substring (s * 2, s * 2 + 2).getHexValue32());
    }

    return p;
}

bool DrumPattern::operator== (const DrumPattern& o) const
{
    return beatsPerBar == o.beatsPerBar && stepsPerBeat == o.stepsPerBeat && bars == o.bars && beatUnit == o.beatUnit
        && std::abs (swing - o.swing) < 1.0e-3f && swingEighths == o.swingEighths
        && std::abs (humanize - o.humanize) < 1.0e-3f && steps == o.steps;
}
}
