#pragma once

#include <JuceHeader.h>

namespace ts
{
/** The child side of plugin scanning. The app (and the test runner) call this first thing: when
    the command line says this copy was started by the plugin scanner, it connects back, scans each
    plugin it is asked about and replies (the same messages Tracktion's scanner sends and expects),
    and returns true; the caller then just runs the message loop. Optional log of every step. */
bool startPluginScanWorker (const juce::String& commandLine, const juce::File& logFile = {});

/** True when the command line is the plugin scanner starting a worker. */
bool isPluginScanWorkerCommandLine (const juce::String& commandLine);
}
