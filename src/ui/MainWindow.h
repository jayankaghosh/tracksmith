#pragma once

#include "ArrangeView.h"
#include "TransportBar.h"
#include "DeviceBanner.h"
#include "MixerPanel.h"
#include "SidePanel.h"
#include "EffectsRack.h"
#include "DrumPanel.h"
#include "PluginPanel.h"
#include "KaraokeDialog.h"
#include "core/Autosaver.h"
#include "core/DeviceWatcher.h"
#include "core/Selection.h"
#include "Commands.h"
#include "AppContext.h"

namespace ts
{
/** Everything inside the main window for one open song. */
class MainComponent : public juce::Component,
                      public juce::DragAndDropContainer,
                      public juce::MenuBarModel,
                      public juce::ApplicationCommandTarget
{
public:
    explicit MainComponent (AppContext&);
    ~MainComponent() override;

    /** Opens the last song, or a new "Untitled" one, in this window. */
    void openStartupSong();

    /** Opens the song in this window, closing the one that was here. */
    void openSong (const ProjectFolder&);

    /** Saves and closes the current song, leaving no song open. */
    void closeSong();

    /** A new, untitled song made in this window and not touched since: opening another song can
        simply replace it, and closing it leaves nothing behind. */
    bool isBlank() const;

    /** The song now open here was just created as a new song. */
    void markNewSong() { songIsNew = true; }

    /** Closes the song, and if it was blank also removes its empty folder. */
    void closeSongDiscardingIfBlank();

    /** This window came to the front. */
    void windowActivated();

    /** Shows a message along the top of the window. */
    void notify (const juce::String& message) { banner.show (message); }

    /** Opens a song folder (or the song file inside one), e.g. one double-clicked in Finder. */
    void openSongFile (const juce::File&);

    /** Selects a track and shows its effects (used by the snapshot tool too). */
    void showEffectsFor (int trackIndex) { selection.selectTrack (trackIndex); showBottomTab (effectsPage); }

    /** Shows the step editor (used by the snapshot tool too). */
    void showDrumEditor() { showBottomTab (drumsPage); sidePanel.showTab (2); }

    /** Saves the open song (if changed, or always when forced); returns false if it couldn't. */
    bool saveSong (bool force = false);

    void resized() override;
    void paint (juce::Graphics&) override;

    juce::ApplicationCommandManager& getCommandManager() { return commandManager; }

    /** The open song, if any (the snapshot tool uses it to render dialogs). */
    Session* currentSession() const { return session.get(); }

    // ApplicationCommandTarget
    juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
    void getAllCommands (juce::Array<juce::CommandID>&) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    void menuItemSelected (int, int) override;

private:
    /** Builds the views for the song just opened (or explains why it couldn't be read). */
    void showOpenedSong (const ProjectFolder&);
    void newSong();
    /** Save: an untitled song asks for its name the first time. */
    void save();
    void saveSongAs();
    void renameSongDialog();
    /** Closes the song, moves its folder, and opens it from where it now is (or where it was, if that failed). */
    void relocateSong (std::function<juce::Result (const ProjectFolder&, ProjectFolder&)> move);
    void openSongDialog();
    void showAudioSettings();
    void showCalibration();
    void showExport();
    void record();
    void deleteSelection();
    void silenceSelection();
    te::Clip* selectedClip() const;
    /** The selected recording, or the one under the playhead on the selected track. */
    te::Clip* clipForPlayheadEdit() const;
    void showContextMenu (te::Clip*, int trackIndex, te::TimePosition);
    bool isTyping() const;

    /** Asks macOS for audio input access if needed (reopening the device once granted), then runs `then`. */
    void ensureMicrophoneAccess (std::function<void()> then);

    AppContext& app;
    bool songIsNew = false;
    te::Engine& engine;
    juce::ApplicationProperties& properties;

    std::unique_ptr<Session> session;
    std::unique_ptr<Autosaver> autosaver;
    std::unique_ptr<TransportBar> transport;
    std::unique_ptr<ArrangeView> arrange;
    DeviceBanner banner;
    std::unique_ptr<MixerPanel> mixer;
    std::unique_ptr<EffectsRack> rack;
    std::unique_ptr<StepEditor> stepEditor;
    std::unique_ptr<DrumLibrary> drumLibrary;
    juce::TextButton mixerTab { "Mixer" }, effectsTab { "Effects" }, drumsTab { "Drums" };
    enum { mixerPage, effectsPage, drumsPage };
    int bottomPage = mixerPage;
    void showBottomTab (int page);
    void addFromLibrary (const juce::String& key, int trackIndex);
    te::Plugin* addToTrackOrPart (int trackIndex, const std::function<te::Plugin* (Session::ChainRef)>& add);
    SidePanel sidePanel;
    PluginCatalogue* pluginCatalogue;
    PluginScanJob* pluginScan;
    std::unique_ptr<PluginBrowser> pluginBrowser;
    PluginWindows pluginWindows;
    void addPlugin (const juce::String& identifier, int trackIndex, int position = -1);
    void showPluginManager();
    void startKaraoke();
    void karaokeFromFile();
    void karaokeFromLink();
    void separateForKaraoke (KaraokeDialog*);
    juce::Component::SafePointer<juce::DialogWindow> pluginManagerWindow;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
    Selection selection;
    juce::ApplicationCommandManager commandManager;

    JUCE_DECLARE_WEAK_REFERENCEABLE (MainComponent)
};

class MainWindow : public juce::DocumentWindow
{
public:
    explicit MainWindow (AppContext&);
    ~MainWindow() override;

    void closeButtonPressed() override;
    void activeWindowStatusChanged() override;
    MainComponent& content() { return *mainComponent; }

private:
    AppContext& app;
    MainComponent* mainComponent;
};
}
