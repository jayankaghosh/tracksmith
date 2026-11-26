#pragma once

#include "ArrangeView.h"
#include "TransportBar.h"
#include "DeviceBanner.h"
#include "MixerPanel.h"
#include "SidePanel.h"
#include "core/Autosaver.h"
#include "core/DeviceWatcher.h"

namespace ts
{
/** Everything inside the main window for one open song. */
class MainComponent : public juce::Component,
                      public juce::MenuBarModel
{
public:
    MainComponent (te::Engine&, juce::ApplicationProperties&);
    ~MainComponent() override;

    /** Opens the last song, or a new "Untitled" one. */
    void openStartupSong();

    /** Saves the open song (if changed, or always when forced); returns false if it couldn't. */
    bool saveSong (bool force = false);

    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    void menuItemSelected (int, int) override {}

private:
    void openSong (const ProjectFolder&);
    void newSongDialog();
    void openSongDialog();
    void showAudioSettings();
    void record();

    /** Asks macOS for audio input access if needed (reopening the device once granted), then runs `then`. */
    void ensureMicrophoneAccess (std::function<void()> then);

    te::Engine& engine;
    juce::ApplicationProperties& properties;

    std::unique_ptr<Session> session;
    std::unique_ptr<Autosaver> autosaver;
    std::unique_ptr<DeviceWatcher> deviceWatcher;
    std::unique_ptr<TransportBar> transport;
    std::unique_ptr<ArrangeView> arrange;
    DeviceBanner banner;
    std::unique_ptr<MixerPanel> mixer;
    SidePanel sidePanel;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_WEAK_REFERENCEABLE (MainComponent)
};

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (te::Engine&, juce::ApplicationProperties&);
    ~MainWindow() override;

    void closeButtonPressed() override;
    MainComponent& content() { return *mainComponent; }

private:
    MainComponent* mainComponent;
};
}
