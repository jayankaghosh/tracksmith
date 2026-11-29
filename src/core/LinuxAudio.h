#pragma once

#include <JuceHeader.h>

#if JUCE_LINUX
namespace ts
{
/** Asks PipeWire (when it is the JACK server) for a 128-sample period. Call before the audio device
    opens. A setting the user already made in the environment stands. */
void requestLowPipeWireLatency();

/** Switches to JACK once, when a JACK server (PipeWire's or jackd) is running: it reaches lower
    latency than ALSA's shared default device. ALSA stays the fallback, and the user's later choice
    in Audio Settings stands. */
void preferJackOnce (juce::AudioDeviceManager&, juce::PropertySet& settings);

/** Why the audio thread can't run in real time for this user, with the fix; empty when it can. */
juce::String realtimeAudioProblem();

/** The reason realtimeAudioProblem gives, from the facts it reads (kept apart so it can be tested). */
juce::String realtimeAudioProblem (bool inAudioGroup, bool realtimeAllowed);
}
#endif
