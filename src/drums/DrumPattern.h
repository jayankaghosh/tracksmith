#pragma once

#include <JuceHeader.h>
#include <optional>

namespace ts
{
/** The drum sounds, in the order the step editor shows them. */
enum class DrumVoice { kick, snare, rim, clap, closedHat, openHat, lowTom, midTom, highTom, crash, ride };
inline constexpr int numDrumVoices = 11;

/** General MIDI drum note for a voice, and back. */
int drumNoteFor (DrumVoice);
std::optional<DrumVoice> drumVoiceForNote (int note);
juce::String drumVoiceName (DrumVoice);

/** One hit, in beats from the start of the pattern's clip. */
struct DrumNote
{
    DrumVoice voice;
    double beat = 0.0;
    double lengthBeats = 0.1;
    int velocity = 100;
};

/** A drum pattern: velocities per voice and step (0 is no hit), plus feel.

    A beat is the time signature's bottom note (as in Tracktion): a quarter in 3/4 and 4/4, an
    eighth in 6/8. Steps are sixteenths or thirty-seconds, so a beat has 4 or 8 steps when it is a
    quarter, and 2 or 4 when it is an eighth. */
struct DrumPattern
{
    int beatsPerBar = 4, stepsPerBeat = 4, bars = 1;
    /** The time signature's bottom number: 4 or 8. */
    int beatUnit = 4;

    /** 0 is straight; 1 moves the off-beat to the triplet position. */
    float swing = 0.0f;
    /** Swing the eighths (shuffle) rather than the sixteenths. */
    bool swingEighths = false;
    /** 0 is machine-tight; 1 moves hits by up to 0.02 beat and velocities by up to 15. */
    float humanize = 0.0f;

    DrumPattern() : DrumPattern (4, 4, 1) {}
    DrumPattern (int beatsPerBar, int stepsPerBeat, int bars, int beatUnit = 4);

    /** Steps per beat for sixteenths (16) or thirty-seconds (32) at this pattern's beat unit. */
    int stepsPerBeatFor (int noteValue) const { return juce::jmax (1, noteValue / beatUnit); }

    int numSteps() const { return beatsPerBar * stepsPerBeat * bars; }
    double lengthBeats() const { return (double) (beatsPerBar * bars); }

    int velocity (DrumVoice, int step) const;
    void set (DrumVoice, int step, int velocity);
    bool isEmpty() const;

    /** The hits, repeated to cover totalBeats, with swing and humanize applied (humanize is
        repeatable: the same seed gives the same result). */
    std::vector<DrumNote> notes (double totalBeats, int seed = 0) const;

    /** The same hits at another resolution (2, 4 or 8 steps per beat); finer steps that do not fit are dropped. */
    DrumPattern withStepsPerBeat (int) const;
    /** More bars repeat the pattern; fewer cut it. */
    DrumPattern withBars (int) const;

    juce::String toString() const;
    static std::optional<DrumPattern> fromString (const juce::String&);

    bool operator== (const DrumPattern&) const;

private:
    std::array<std::vector<juce::uint8>, numDrumVoices> steps;
};
}
