#pragma once

#include <JuceHeader.h>
#include "effects/Registry.h"
#include "core/LoudnessMeter.h"
#include "drums/DrumKitPlugin.h"

namespace ts
{
namespace te = tracktion;

/** Engine-wide behaviour Tracksmith needs, e.g. where recordings are written. */
struct TracksmithBehaviour : te::EngineBehaviour
{
    explicit TracksmithBehaviour (bool openDevice = true) : openAudioDevice (openDevice) {}

    /** False for the tests: they use a simulated device and never open the real interface
        (opening it is microphone use, and macOS asks for permission every time the tests change). */
    const bool openAudioDevice;

    /** %projectdir% is the song folder (the edit file's parent), so takes land in its Audio folder. */
    juce::String getDefaultAudioRecordingFilePattern() override
    {
        return "%projectdir%/Audio/%track%_Take_%take%";
    }

    bool autoInitialiseDeviceManager() override { return openAudioDevice; }

    /** Plugins are scanned in a child copy of the app, so one that crashes can't take it down. */
    bool canScanPluginsOutOfProcess() override { return true; }

    /** While recording with low latency, plugins switched off for the take leave the playback graph
        entirely, so they add no delay (Tracktion otherwise keeps a bypassed plugin's delay). */
    std::atomic<bool> removeBypassedPlugins { false };

    /** Plugins that crashed the app while loading are not loaded again until the user says so. */
    std::function<bool (const juce::String& identifier)> isPluginBlocked;
    /** Told just before a plugin is loaded (the catalogue leaves a marker in case it crashes). */
    std::function<void (const juce::String& identifier)> onPluginLoading;

    bool shouldLoadPlugin (te::ExternalPlugin& p) override
    {
        auto id = p.desc.createIdentifierString();

        if (isPluginBlocked && isPluginBlocked (id))
            return false;

        if (onPluginLoading)
            onPluginLoading (id);

        return te::EngineBehaviour::shouldLoadPlugin (p);
    }
    bool shouldBypassedPluginsBeRemovedFromPlaybackGraph() override { return removeBypassedPlugins.load(); }

    /** Room for real chains: Tracktion's defaults allow only 4 plugins on the master. */
    te::EditLimits getEditLimits() override
    {
        te::EditLimits limits;
        limits.maxPluginsOnTrack = 32;
        limits.maxNumMasterPlugins = 24;
        limits.maxPluginsOnClip = 12;   // a section of a recording can carry a whole chain
        return limits;
    }

    /** Every input channel is its own mono input (a guitar on input 2 records on its own),
        outputs stay in stereo pairs. */
    bool isDescriptionOfWaveDevicesSupported() override { return true; }

    void describeWaveDevices (std::vector<te::WaveDeviceDescription>& out, juce::AudioIODevice& device, bool isInput) override
    {
        auto names = isInput ? device.getInputChannelNames() : device.getOutputChannelNames();

        if (isInput)
        {
            for (int i = 0; i < names.size(); ++i)
                out.push_back (te::WaveDeviceDescription::withNumChannels ("In " + juce::String (i + 1) + " - " + names[i].trim(),
                                                                           (uint32_t) i, 1, true));
            return;
        }

        for (int i = 0; i < names.size(); i += 2)
        {
            auto pair = i + 1 < names.size();
            out.push_back (te::WaveDeviceDescription::withNumChannels ("Out " + juce::String (i + 1) + (pair ? "+" + juce::String (i + 2) : juce::String()),
                                                                       (uint32_t) i, pair ? 2u : 1u, true));
        }
    }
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
inline std::unique_ptr<te::Engine> createEngine (const juce::String& name, bool openAudioDevice = true)
{
    auto engine = std::make_unique<te::Engine> (name, std::make_unique<TracksmithUIBehaviour>(),
                                                std::make_unique<TracksmithBehaviour> (openAudioDevice));
    effects::registerAll (*engine);
    engine->getPluginManager().createBuiltInType<LoudnessMeterPlugin>();
    engine->getPluginManager().createBuiltInType<DrumKitPlugin>();
    return engine;
}
}
