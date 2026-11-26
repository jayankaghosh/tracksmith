#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace te = tracktion;

/** Engine-wide behaviour Tracksmith needs, e.g. where recordings are written. */
struct TracksmithBehaviour : te::EngineBehaviour
{
    /** %projectdir% is the song folder (the edit file's parent), so takes land in its Audio folder. */
    juce::String getDefaultAudioRecordingFilePattern() override
    {
        return "%projectdir%/Audio/%track%_Take_%take%";
    }

    bool autoInitialiseDeviceManager() override { return true; }
};

/** UI hooks the engine calls. Long tasks (rendering) run to completion on the calling
    thread; the export milestone replaces this with a progress window. */
struct TracksmithUIBehaviour : te::UIBehaviour
{
    void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& task) override
    {
        while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain)
        {}
    }
};

/** Creates the one engine the app (or the test runner) uses. */
inline std::unique_ptr<te::Engine> createEngine (const juce::String& name)
{
    return std::make_unique<te::Engine> (name, std::make_unique<TracksmithUIBehaviour>(),
                                        std::make_unique<TracksmithBehaviour>());
}
}
