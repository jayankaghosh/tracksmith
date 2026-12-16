#pragma once

#include "PluginPanel.h"
#include "core/ActiveSong.h"
#include "core/EngineSetup.h"
#include "core/ProjectFolder.h"
#include "core/DeviceWatcher.h"

namespace ts
{
class MainComponent;

/** What every song window shares: the engine, settings, the plugin catalogue and its scanner, which
    song uses the audio interface, and how windows are opened and closed. */
struct AppContext
{
    AppContext (te::Engine& e, juce::ApplicationProperties& p)
        : engine (e), properties (p),
          plugins (e, PluginCatalogue::defaultSettingsFile (e)),
          pluginScan (plugins)
    {
        // A plugin that crashes the app while a song loads is not loaded again until the user retries it.
        if (auto* b = dynamic_cast<TracksmithBehaviour*> (&engine.getEngineBehaviour()))
        {
            b->isPluginBlocked = [this] (const juce::String& id) { return plugins.isBlockedFromLoading (id); };
            b->onPluginLoading = [this] (const juce::String& id) { plugins.noteLoading (id); };
        }

        watchDevices();
    }

    /** Closes the audio interface and opens it again, as restarting the app would (garbled sound
        after a device change). Never while a take is recording. */
    void restartAudio();

    ~AppContext()
    {
        deviceWatcher = nullptr;

        pluginScan.stop (3000);

        if (auto* b = dynamic_cast<TracksmithBehaviour*> (&engine.getEngineBehaviour()))
        {
            b->isPluginBlocked = nullptr;
            b->onPluginLoading = nullptr;
        }
    }

    te::Engine& engine;
    juce::ApplicationProperties& properties;
    PluginCatalogue plugins;
    PluginScanJob pluginScan;
    ActiveSong activeSong;

    // Windows. Left empty (as in the snapshot tool), songs open in place in the one window.
    /** Opens the song in its own window (or brings its window forward); `from` is the window asking. */
    std::function<void (const ProjectFolder&, MainComponent& from)> openInWindow;
    /** A new window with a new untitled song. */
    std::function<void()> newWindow;
    std::function<void (MainComponent&)> closeWindow;
    /** The open songs' names, in window order, and bringing one forward. */
    std::function<juce::StringArray()> windowNames;
    std::function<void (int index)> showWindow;
    /** A window's song changed (opened, renamed, closed), so the list to reopen next time is updated. */
    std::function<void()> songsChanged;
    /** Closes the audio interface and opens it again (garbled sound after a device change). */
    /** Opens the Setup window (set by the app). */
    std::function<void()> openSetup;
    /** True while the karaoke window is open: closing the last song window then leaves the app running. */
    std::function<bool()> karaokeOpen;
    /** Leaves Studio for Karaoke mode (set by the app). */
    std::function<void()> switchToKaraoke;
    /** True while the Video window is open: closing the last song window then leaves the app running. */
    std::function<bool()> videoOpen;
    /** Opens the Video window or brings it forward (set by the app). */
    std::function<void()> switchToVideo;
    /** Shows a message in whatever windows are open (set by the mode that is showing). */
    std::function<void (const juce::String&)> notify;

private:
    void watchDevices();
    std::unique_ptr<DeviceWatcher> deviceWatcher;
    int reopenTicket = 0;   // the latest device switch waiting for its settled reopen
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
}
