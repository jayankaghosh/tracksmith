#pragma once

#include <JuceHeader.h>

namespace ts
{
/** The little line above a meter that marks the recent peak: held for 1.5 s, then falling at 20 dB/s.
    Message thread only; fed with the meter's level and the current time in seconds. */
class PeakHold
{
public:
    static constexpr double holdSeconds = 1.5;
    static constexpr float fallDbPerSecond = 20.0f;

    void push (float db, double now)
    {
        auto falling = now - heldAt > holdSeconds
                         ? held - fallDbPerSecond * (float) (now - heldAt - holdSeconds)
                         : held;

        if (db >= falling)
        {
            held = db;
            heldAt = now;
            current = db;
        }
        else
        {
            current = falling;
        }
    }

    float value() const { return current; }

private:
    float held = -100.0f, current = -100.0f;
    double heldAt = -1.0e9;
};

/** A stable colour slot (0..5) for each effect category; unknown categories use 0. */
inline int categoryColourIndex (const juce::String& category)
{
    static const juce::StringArray order { "Space", "Tone", "Dynamics", "Modulation", "Drive & Amp", "Pitch & Utility" };
    return juce::jmax (0, order.indexOf (category));
}
}
