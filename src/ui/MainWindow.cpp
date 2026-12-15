#include "MainWindow.h"
#include "core/EngineSetup.h"
#include "AudioSettingsPanel.h"
#include "TunerView.h"
#include "CalibrationDialog.h"
#include "ExportDialog.h"
#include "Theme.h"
#include "core/Permissions.h"
#include "core/Recovery.h"
#include "core/Format.h"
#include "KaraokeView.h"
#include "karaoke/SongDownload.h"

namespace ts
{
namespace
{
    constexpr const char* lastSongKey = "lastSong";

}

MainComponent::MainComponent (AppContext& a)
    : app (a), engine (a.engine), properties (a.properties), pluginCatalogue (&a.plugins), pluginScan (&a.pluginScan)
{
    setWantsKeyboardFocus (true);

    addAndMakeVisible (sidePanel);
    sidePanel.onAdd = [this] (const juce::String& key) { addFromLibrary (key, selection.hasTrack() ? selection.selectedTrack() : -1); };
    sidePanel.onDragStarted = [this] { if (rack != nullptr) showBottomTab (effectsPage); };

    // Third-party plugins: the catalogue and its scanner are shared by every window.
    pluginBrowser = std::make_unique<PluginBrowser> (*pluginCatalogue, *pluginScan);
    pluginBrowser->onAdd = [this] (const juce::String& key) { addFromLibrary (key, selection.hasTrack() ? selection.selectedTrack() : -1); };
    pluginBrowser->onDragStarted = [this] { if (rack != nullptr) showBottomTab (effectsPage); };
    pluginBrowser->onManage = [this] { showPluginManager(); };
    pluginBrowser->canScan = [this] { return app.activeSong.current() == nullptr || ! app.activeSong.current()->isRecording(); };
    sidePanel.setTabContent (1, pluginBrowser.get());

    for (auto* tab : { &mixerTab, &effectsTab, &drumsTab })
    {
        addAndMakeVisible (tab);
        tab->setClickingTogglesState (true);
        tab->setRadioGroupId (101);
        tab->setWantsKeyboardFocus (false);
        tab->setColour (juce::TextButton::buttonOnColourId, colours::raised2);
    }

    mixerTab.setToggleState (true, juce::dontSendNotification);
    mixerTab.onClick = [this] { showBottomTab (mixerPage); };
    effectsTab.onClick = [this] { showBottomTab (effectsPage); };
    drumsTab.onClick = [this] { showBottomTab (drumsPage); };

    addChildComponent (banner);

    commandManager.registerAllCommandsForTarget (this);
    commandManager.setFirstCommandTarget (this);
    addKeyListener (commandManager.getKeyMappings());

    setSize (1280, 800);
}

MainComponent::~MainComponent()
{
    if (session != nullptr)
        session->stop();

    if (pluginManagerWindow != nullptr)
        delete pluginManagerWindow.getComponent();

    if (session != nullptr)
        app.activeSong.forget (*session);

    pluginWindows.closeAll();
    sidePanel.setTabContent (2, nullptr);
    drumLibrary = nullptr;
    stepEditor = nullptr;
    rack = nullptr;
    mixer = nullptr;
    arrange = nullptr;
    transport = nullptr;
    autosaver = nullptr;
    session = nullptr;
}

//==============================================================================
void MainComponent::ensureMicrophoneAccess (std::function<void()> then)
{
    if (hasMicrophonePermission())
    {
        if (then) then();
        return;
    }

    juce::Component::SafePointer<MainComponent> safe (this);
    requestMicrophonePermission ([safe, then] (bool granted)
    {
        if (safe == nullptr)
            return;

        if (! granted)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Tracksmith can't hear your audio interface",
                microphoneAccessAdvice() + " Then try again.");
            return;
        }

        // The input was opened before access was granted and may only deliver silence until reopened.
        safe->engine.getDeviceManager().deviceManager.restartLastAudioDevice();

        if (then) then();
    });
}

void MainComponent::openStartupSong()
{
    ensureMicrophoneAccess ({});

    ProjectFolder folder;
    auto last = juce::File (properties.getUserSettings()->getValue (lastSongKey));

    if (last.isDirectory() && ProjectFolder::open (last, folder).wasOk())
    {
        openSong (folder);
        return;
    }

    auto dir = ProjectFolder::defaultSongsDir();
    dir.createDirectory();

    if (ProjectFolder::create (dir, ProjectFolder::firstFreeName (dir, "Untitled"), folder).wasOk())
        openSong (folder);
}

void MainComponent::openSong (const ProjectFolder& folder)
{
    closeSong();
    session = Session::open (engine, folder);
    pluginCatalogue->loadingFinished();   // every plugin in the song loaded without taking the app down
    showOpenedSong (folder);
}

void MainComponent::closeSong()
{
    songIsNew = false;

    if (session != nullptr)
    {
        session->stop();
        saveSong (true);
        app.activeSong.forget (*session);
    }

    pluginWindows.closeAll();
    sidePanel.setTabContent (2, nullptr);
    drumLibrary = nullptr;
    stepEditor = nullptr;
    rack = nullptr;
    mixer = nullptr;
    arrange = nullptr;
    transport = nullptr;
    autosaver = nullptr;
    session = nullptr;

    selection.clear();
}

void MainComponent::showOpenedSong (const ProjectFolder& folder)
{
    if (session == nullptr)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't open song",
                                                "Tracksmith couldn't read " + folder.root.getFullPathName());
        return;
    }

    // Only one open song uses the audio interface; pressing play here takes it over unless another song records.
    session->canStart = [this]
    {
        if (session != nullptr && app.activeSong.requestStart (*session))
            return true;

        banner.show ("Another song is recording. Stop it there first.");
        return false;
    };
    app.activeSong.focus (*session);

    session->setLiveMonitoring (properties.getUserSettings()->getBoolValue ("hearYourself", false));
    session->setLowLatencyMonitoring (properties.getUserSettings()->getBoolValue ("lowLatencyMonitoring", true));
    autosaver = std::make_unique<Autosaver> (*session);
    session->onRecordingStopped = [this] { if (autosaver) autosaver->saveNow(); };
    session->onTakeClipped = [this] (const juce::String& advice) { banner.show (advice); };
    session->onRecordingInterrupted = [] (const juce::String& reason)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Recording stopped", reason);
    };

    transport = std::make_unique<TransportBar> (*session);
    transport->onRecordPressed = [this] { record(); };
    transport->onSettingsPressed = [this] { showAudioSettings(); };
    transport->onSongNamePressed = [this] { renameSongDialog(); };
    transport->onHearYourselfChanged = [this] (bool on)
    {
        properties.getUserSettings()->setValue ("hearYourself", on);
        properties.saveIfNeeded();
    };
    addAndMakeVisible (*transport);

    arrange = std::make_unique<ArrangeView> (*session, selection);
    arrange->onContextMenu = [this] (te::Clip* c, int t, te::TimePosition time) { showContextMenu (c, t, time); };
    arrange->onMessage = [this] (const juce::String& m) { banner.show (m); };
    arrange->onTunerRequested = [this] (int index, juce::Component& anchor)
    {
        auto input = session->trackInput (index);
        auto channel = session->deviceChannelFor (input);

        if (channel < 0)
        {
            banner.show ("Pick an input for this track to use the tuner.");
            return;
        }

        juce::CallOutBox::launchAsynchronously (std::make_unique<TunerView> (engine.getDeviceManager().deviceManager, channel, input),
                                                anchor.getScreenBounds(), nullptr);
    };
    arrange->onArmWithoutInput = [this] (int)
    {
        banner.show ("Pick an input for this track first (the box under its name).");
    };
    addAndMakeVisible (*arrange);

    mixer = std::make_unique<MixerPanel> (*session);
    addAndMakeVisible (*mixer);

    rack = std::make_unique<EffectsRack> (*session, selection);
    rack->onMessage = [this] (const juce::String& m) { banner.show (m); };
    rack->findPlugin = [this] (const juce::String& id) { return pluginCatalogue->find (id); };
    rack->onOpenPlugin = [this] (te::Plugin& p)
    {
        if (! pluginWindows.open (p))
            banner.show (Session::pluginProblem (p));
    };
    addChildComponent (*rack);

    stepEditor = std::make_unique<StepEditor> (*session, selection);
    stepEditor->onAddDrumTrack = [this] { drumui::targetDrumTrack (*session, selection, true); };
    stepEditor->onDrumClipChosen = [this] { showBottomTab (drumsPage); };
    addChildComponent (*stepEditor);

    drumLibrary = std::make_unique<DrumLibrary> (*session, selection);
    drumLibrary->onMessage = [this] (const juce::String& m) { banner.show (m); };
    drumLibrary->onPatternAdded = [this] { showBottomTab (drumsPage); };
    sidePanel.setTabContent (2, drumLibrary.get());

    showBottomTab (bottomPage);

    arrange->onEffectDropped = [this] (const juce::String& key, int trackIndex) { addFromLibrary (key, trackIndex); };
    arrange->onMessage = [this] (const juce::String& m) { banner.show (m); };
    arrange->onDrumsAdded = [this] { showBottomTab (drumsPage); };
    arrange->onShowEffects = [this] (int trackIndex) { selection.selectTrack (trackIndex); showBottomTab (effectsPage); };

    properties.getUserSettings()->setValue (lastSongKey, folder.root.getFullPathName());
    properties.saveIfNeeded();

    if (auto* device = engine.getDeviceManager().deviceManager.getCurrentAudioDevice(); device != nullptr && isLikelyBluetooth (device->getName()))
        banner.show (device->getName() + " is Bluetooth, which adds a long delay. Choose your audio interface in Audio Settings.");

    if (auto recovered = recoverOrphanedTakes (*session); recovered > 0)
    {
        autosaver->saveNow();
        banner.show ("Recovered " + juce::String (recovered) + " take(s) from an interrupted session.");
    }

    if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
        w->setName (folder.name() + " - Tracksmith");

    if (app.songsChanged)
        app.songsChanged();

    resized();
    banner.toFront (false);
    grabKeyboardFocus();
}

bool MainComponent::saveSong (bool force)
{
    if (session == nullptr || ! (force || session->hasUnsavedChanges()))
        return true;

    if (session->save())
        return true;

    banner.show ("Couldn't save the song. Check there is free disk space.");
    return false;
}

bool MainComponent::isBlank() const
{
    return songIsNew && session != nullptr && session->folder().isUntitled() && session->numTracks() == 0
        && ! session->hasUnsavedChanges() && ! session->isRecording();
}

void MainComponent::closeSongDiscardingIfBlank()
{
    if (session == nullptr)
        return;

    auto blank = isBlank();
    auto folder = session->folder();
    closeSong();

    // An untouched new song leaves nothing behind (only ever an empty Audio folder and the song file).
    if (blank && folder.audioDir().findChildFiles (juce::File::findFilesAndDirectories, true).isEmpty())
        folder.root.deleteRecursively();
}

void MainComponent::windowActivated()
{
    if (session != nullptr)
        app.activeSong.focus (*session);
}

void MainComponent::newSong()
{
    if (app.newWindow)
    {
        app.newWindow();
        return;
    }

    auto dir = ProjectFolder::defaultSongsDir();
    dir.createDirectory();

    ProjectFolder folder;

    if (auto r = ProjectFolder::create (dir, ProjectFolder::firstFreeName (dir, "Untitled"), folder); r.wasOk())
    {
        openSong (folder);
        markNewSong();
    }
    else
    {
        banner.show (r.getErrorMessage());
    }
}

void MainComponent::save()
{
    if (session != nullptr && session->folder().isUntitled() && ! session->isRecording())
        saveSongAs();
    else
        saveSong (true);
}

void MainComponent::saveSongAs()
{
    if (session == nullptr)
        return;

    if (session->isRecording())
    {
        banner.show ("Stop recording before saving the song under another name.");
        return;
    }

    saveSong (true);   // nothing is lost whatever happens next

    auto current = session->folder();
    auto suggested = current.isUntitled() ? juce::String() : current.name();
    auto startIn = current.isUntitled() ? ProjectFolder::defaultSongsDir() : current.root.getParentDirectory();

    chooser = std::make_unique<juce::FileChooser> (current.isUntitled() ? "Name your song" : "Save the song as",
                                                   startIn.getChildFile (suggested), "*" + juce::String (ProjectFolder::folderExtension));

    juce::Component::SafePointer<MainComponent> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode, [safe, current] (const juce::FileChooser& fc)
    {
        auto dest = fc.getResult();

        if (safe == nullptr || dest == juce::File() || safe->session == nullptr || safe->session->folder().root != current.root)
            return;

        if (dest.withFileExtension ({}) == current.root.withFileExtension ({}))
        {
            safe->saveSong (true);
            return;
        }

        if (current.isUntitled())
        {
            // An untitled song simply becomes the named one: no "Untitled" copy is left behind.
            safe->relocateSong ([dest] (const ProjectFolder& song, ProjectFolder& out) { return ProjectFolder::moveTo (song, dest, out); });
            return;
        }

        ProjectFolder copy;

        if (auto r = ProjectFolder::copyTo (current, dest, copy); r.wasOk())
        {
            safe->openSong (copy);
            safe->banner.show ("Saved as \"" + copy.name() + "\". \"" + current.name() + "\" is still where it was.");
        }
        else
        {
            safe->banner.show (r.getErrorMessage());
        }
    });
}

void MainComponent::renameSongDialog()
{
    if (session == nullptr)
        return;

    if (session->isRecording())
    {
        banner.show ("Stop recording before renaming the song.");
        return;
    }

    auto* w = new juce::AlertWindow ("Rename song", "New name:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", session->folder().isUntitled() ? juce::String() : session->folder().name());
    w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MainComponent> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (safe == nullptr || result != 1 || safe->session == nullptr)
            return;

        auto name = w->getTextEditorContents ("name");

        if (name.trim().isEmpty())
        {
            safe->banner.show ("Type a name for the song.");
            return;
        }

        safe->relocateSong ([name] (const ProjectFolder& song, ProjectFolder& out) { return ProjectFolder::rename (song, name, out); });
    }), true);
}

void MainComponent::relocateSong (std::function<juce::Result (const ProjectFolder&, ProjectFolder&)> move)
{
    auto from = session->folder();
    closeSong();   // the engine lets go of the song's files before they move

    ProjectFolder to;
    auto r = move (from, to);
    openSong (r.wasOk() ? to : from);

    if (r.failed())
        banner.show (r.getErrorMessage());
}

void MainComponent::openSongDialog()
{
    // Songs show up as single documents; the song file inside one is accepted too.
    chooser = std::make_unique<juce::FileChooser> ("Open a song", ProjectFolder::defaultSongsDir(),
                                                   juce::String ("*") + ProjectFolder::folderExtension + ";" + ProjectFolder::editFileName);

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                            | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
    {
        if (auto f = fc.getResult(); f != juce::File())
            openSongFile (f);
    });
}

void MainComponent::openSongFile (const juce::File& f)
{
    if (session != nullptr && session->isRecording())
    {
        banner.show ("Stop recording before opening another song.");
        return;
    }

    ProjectFolder folder;

    if (auto r = ProjectFolder::open (f, folder); r.failed())
    {
        banner.show ("That isn't a Tracksmith song (its name should end in .tracksmith).");
        return;
    }

    if (app.openInWindow)
        app.openInWindow (folder, *this);
    else if (session == nullptr || folder.root != session->folder().root)
        openSong (folder);
}

void MainComponent::showAudioSettings()
{
    if (session != nullptr && session->isRecording())
    {
        banner.show ("Stop recording before changing audio settings.");
        return;
    }

    juce::DialogWindow::LaunchOptions o;
    auto* panel = new AudioSettingsPanel (engine);
    juce::Component::SafePointer<MainComponent> safe (this);
    panel->onMeasureLatency = [safe] { if (safe != nullptr) safe->showCalibration(); };
    panel->getOffsetMs = [safe] { return safe != nullptr && safe->session != nullptr ? safe->session->recordingOffsetMs() : 0.0; };
    panel->setOffsetMs = [safe] (double ms) { if (safe != nullptr && safe->session != nullptr) safe->session->setRecordingOffsetMs (ms); };
    o.content.setOwned (panel);
    o.dialogTitle = "Audio Settings";
    o.dialogBackgroundColour = colours::panel;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::showBottomTab (int page)
{
    bottomPage = page;
    if (mixer != nullptr)      mixer->setVisible (page == mixerPage);
    if (rack != nullptr)       rack->setVisible (page == effectsPage);
    if (stepEditor != nullptr) stepEditor->setVisible (page == drumsPage);
    mixerTab.setToggleState (page == mixerPage, juce::dontSendNotification);
    effectsTab.setToggleState (page == effectsPage, juce::dontSendNotification);
    drumsTab.setToggleState (page == drumsPage, juce::dontSendNotification);
}

void MainComponent::startKaraoke()
{
    if (session == nullptr || session->isRecording())
        return;

    if (! VocalSeparator::isAvailable())
    {
        juce::String why;
        VocalSeparator::loadModel ({}, why);
        banner.show ("Karaoke: " + why);
        return;
    }

    juce::PopupMenu m;
    m.addSectionHeader ("Karaoke from a song");
    m.addItem ("From a file...", [this] { karaokeFromFile(); });
    m.addItem ("From a link (YouTube)...", [this] { karaokeFromLink(); });
    m.showMenuAsync (juce::PopupMenu::Options().withMinimumWidth (220));
}

void MainComponent::karaokeFromFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a song to sing over", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.caf;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
    {
        auto song = fc.getResult();

        if (safe != nullptr && song.existsAsFile() && safe->session != nullptr)
            safe->separateForKaraoke (new KaraokeDialog (song, safe->session->folder().audioDir()));
    });
}

void MainComponent::karaokeFromLink()
{
    auto ask = [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe == nullptr)
            return;

        if (! findDownloader())
        {
            safe->banner.show ("Song links need yt-dlp. Install it in Setup, then try again.");
            if (safe->app.openSetup) safe->app.openSetup();
            return;
        }

        auto clipboard = juce::SystemClipboard::getTextFromClipboard().trim();
        auto* w = new juce::AlertWindow ("Karaoke from a link",
                                         "Paste a link to the song (YouTube for now: any kind of YouTube link works). Its audio is downloaded, then the vocals are taken out.",
                                         juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("link", isVideoLink (clipboard) ? clipboard : juce::String(), "Link");
        w->addButton ("Get song", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
        {
            auto link = w->getTextEditorContents ("link").trim();

            if (safe == nullptr || result != 1 || safe->session == nullptr)
                return;

            if (! isVideoLink (link))
            {
                safe->banner.show ("Tracksmith can't get a song from that link yet. YouTube links work.");
                return;
            }

            safe->separateForKaraoke (new KaraokeDialog (link, KaraokeView::karaokeDir().getChildFile ("Downloads"),
                                                         safe->session->folder().audioDir()));
        }), true);
    };

    // The same one-time personal-use agreement as in Karaoke mode.
    if (app.properties.getUserSettings()->getBoolValue ("youtubeAgreed"))
        return ask();

    auto* agree = new juce::AlertWindow ("Songs from YouTube",
        juce::String::fromUTF8 ("Tracksmith can download a song's audio from a YouTube link so you can sing along to it. By clicking I agree you confirm that:\n\n"
                                "\xe2\x80\xa2  you'll use downloaded songs for your own personal practice only;\n"
                                "\xe2\x80\xa2  you won't publish, share, sell or monetize them, or anything you make with them;\n"
                                "\xe2\x80\xa2  you're responsible for following YouTube's terms and the songs' copyright."),
        juce::MessageBoxIconType::NoIcon);
    agree->addButton ("I agree", 1, juce::KeyPress (juce::KeyPress::returnKey));
    agree->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    agree->enterModalState (true, juce::ModalCallbackFunction::create ([ask, safe = juce::Component::SafePointer<MainComponent> (this)] (int result)
    {
        if (safe == nullptr || result != 1)
            return;

        safe->app.properties.getUserSettings()->setValue ("youtubeAgreed", true);
        safe->app.properties.saveIfNeeded();
        ask();
    }), true);
}

void MainComponent::separateForKaraoke (KaraokeDialog* dialog)
{
    // Separation is heavy: the song stops while it runs, and the results go straight into its Audio folder.
    session->stop();
    auto* forSession = session.get();
    auto safe = juce::Component::SafePointer<MainComponent> (this);

    dialog->onFinished = [safe, forSession] (const SeparationResult& result, const juce::File& song, const juce::File& backing, const juce::File& vocals)
    {
        // The song may have been closed or switched meanwhile: then the files are simply left unused.
        if (safe == nullptr || safe->session.get() != forSession)
            return;

        if (! result.ok)
        {
            if (result.error != "Stopped.")
                safe->banner.show ("Karaoke: " + result.error);
            return;
        }

        auto* s = safe->session.get();
        auto yours = s->setUpKaraoke (backing, vocals, song.getFileNameWithoutExtension());

        if (yours < 0)
        {
            backing.deleteFile();
            vocals.deleteFile();
            safe->banner.show ("Karaoke: the separated tracks couldn't be added.");
            return;
        }

        // Colours: the backing in violet, the guide grey, your vocal pink.
        if (auto* t = s->track (yours - 2)) t->setColour (colours::trackColour (0));
        if (auto* t = s->track (yours - 1)) t->setColour (colours::faint);
        if (auto* t = s->track (yours))     t->setColour (colours::trackColour (1));

        safe->selection.selectTrack (yours);
        s->setPosition ({});

        juce::String message ("Karaoke ready: the click is off and the original vocal is muted (unmute it for a guide). ");
        message << (! s->isArmed (yours) ? "Pick an input for Your vocal, then press R to sing."
                   : s->liveMonitoring() ? "Press R to sing; you'll hear yourself in your headphones."
                                         : "Press R to sing. Plug in headphones and turn on Hear yourself to hear your voice.");
        safe->banner.show (message);
    };

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (dialog);
    o.dialogTitle = "Karaoke";
    o.dialogBackgroundColour = colours::panel;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.escapeKeyTriggersCloseButton = false;
    o.launchAsync();
}

void MainComponent::showPluginManager()
{
    if (pluginManagerWindow != nullptr)
    {
        pluginManagerWindow->toFront (true);
        return;
    }

    pluginManagerWindow = PluginManagerPanel::show (*pluginCatalogue, *pluginScan);
}

void MainComponent::addPlugin (const juce::String& identifier, int trackIndex, int position)
{
    auto desc = pluginCatalogue->find (identifier);

    if (desc == nullptr)
    {
        banner.show ("That plugin is no longer installed. Scan again in the Plugins tab.");
        return;
    }

    auto* p = addToTrackOrPart (trackIndex, [&] (Session::ChainRef c) { return session->addPlugin (c, *desc, position); });
    pluginCatalogue->loadingFinished();

    if (p != nullptr)
    {
        if (trackIndex >= 0 && p->getOwnerClip() == nullptr)
            selection.selectTrack (trackIndex);

        showBottomTab (effectsPage);
        pluginWindows.open (*p);   // most plugins are set up in their own window
    }
    else
    {
        banner.show (session->whyCantAddEffect (trackIndex));
    }
}

te::Plugin* MainComponent::addToTrackOrPart (int trackIndex, const std::function<te::Plugin* (Session::ChainRef)>& add)
{
    // With part of a recording dragged across on this track, the effect goes on just that part.
    if (selection.selectedTracks().contains (trackIndex) && (selection.hasRange() || selection.hasSeveralTracks()))
        return addToChosenChain (*session, selection, trackIndex, add);

    return add (trackIndex);
}

void MainComponent::addFromLibrary (const juce::String& key, int trackIndex)
{
    if (session == nullptr)
        return;

    if (session->isRecording())
    {
        banner.show ("Effects can't be added while recording.");
        return;
    }

    if (key.startsWith ("plugin:"))
    {
        addPlugin (key.fromFirstOccurrenceOf ("plugin:", false, false), trackIndex);
        return;
    }

    auto* added = addToTrackOrPart (trackIndex, [&] (Session::ChainRef c)
    {
        if (key.startsWith ("chain:"))
            return session->applyChain (c, key.fromFirstOccurrenceOf ("chain:", false, false)) ? session->effectsOn (c).getLast() : nullptr;

        return session->addEffect (c, key);
    });

    if (added != nullptr)
    {
        if (trackIndex >= 0 && added->getOwnerClip() == nullptr)
            selection.selectTrack (trackIndex);

        showBottomTab (effectsPage);
    }
    else if (! key.startsWith ("chain:"))
    {
        banner.show (session->whyCantAddEffect (trackIndex));
    }
}

void MainComponent::showExport()
{
    if (session == nullptr || session->isRecording())
        return;

    if (session->isPlaying())
        session->stop();

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new ExportDialog (*session));
    o.dialogTitle = "Export";
    o.dialogBackgroundColour = colours::panel;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::showCalibration()
{
    if (session == nullptr || session->isRecording())
        return;

    juce::Component::SafePointer<MainComponent> safe (this);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new CalibrationDialog (*session, [safe] (const juce::String& m) { if (safe != nullptr) safe->banner.show (m); }));
    o.dialogTitle = "Measure Latency";
    o.dialogBackgroundColour = colours::panel;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::record()
{
    if (session == nullptr)
        return;

    if (session->isRecording())
    {
        session->toggleRecord();
        return;
    }

    if (! hasMicrophonePermission())
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        ensureMicrophoneAccess ([safe] { if (safe != nullptr && hasMicrophonePermission()) safe->record(); });
        return;
    }

    if (auto problem = session->recordProblem(); problem.isNotEmpty())
    {
        banner.show (problem);
        return;
    }

    session->toggleRecord();
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (colours::base);

    // Tab strip above the bottom panel
    auto strip = getLocalBounds().removeFromBottom (MixerPanel::height + 30).removeFromTop (30);
    g.setColour (colours::panel);
    g.fillRect (strip);
    g.setColour (colours::line);
    g.drawHorizontalLine (strip.getY(), 0.0f, (float) getWidth());
}

void MainComponent::resized()
{
    auto r = getLocalBounds();

    if (transport != nullptr)
        transport->setBounds (r.removeFromTop (TransportBar::height));

    banner.setBounds (getLocalBounds().withTop (TransportBar::height).withHeight (DeviceBanner::height));

    auto bottom = r.removeFromBottom (MixerPanel::height + 30);
    auto tabs = bottom.removeFromTop (30);
    tabs.removeFromLeft (10);
    mixerTab.setBounds (tabs.removeFromLeft (76).reduced (0, 4));
    tabs.removeFromLeft (4);
    effectsTab.setBounds (tabs.removeFromLeft (76).reduced (0, 4));
    tabs.removeFromLeft (4);
    drumsTab.setBounds (tabs.removeFromLeft (76).reduced (0, 4));

    if (mixer != nullptr)      mixer->setBounds (bottom);
    if (rack != nullptr)       rack->setBounds (bottom);
    if (stepEditor != nullptr) stepEditor->setBounds (bottom);

    sidePanel.setBounds (r.removeFromRight (SidePanel::width));

    if (arrange != nullptr)
        arrange->setBounds (r);
}

te::Clip* MainComponent::selectedClip() const
{
    if (session == nullptr || ! selection.hasClip())
        return nullptr;

    return te::findClipForID (session->edit(), selection.selectedClip());
}

te::Clip* MainComponent::clipForPlayheadEdit() const
{
    if (auto* c = selectedClip())
        return c;

    if (session != nullptr)
        if (auto* t = session->track (selection.selectedTrack()))
            for (auto* c : t->getClips())
                if (c->getPosition().time.contains (session->position()))
                    return c;

    return nullptr;
}

void MainComponent::showContextMenu (te::Clip* clip, int trackIndex, te::TimePosition)
{
    if (session == nullptr)
        return;

    juce::PopupMenu m;
    auto editable = ! session->isRecording();

    if (clip != nullptr)
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        auto clipId = clip->itemID;
        auto withClip = [safe, clipId] (std::function<void (Session&, te::Clip&)> fn)
        {
            return [safe, clipId, fn]
            {
                if (safe != nullptr && safe->session != nullptr)
                    if (auto* c = te::findClipForID (safe->session->edit(), clipId))
                        fn (*safe->session, *c);
            };
        };

        auto* ac = dynamic_cast<te::AudioClipBase*> (clip);
        m.addSectionHeader (clip->getName());
        m.addCommandItem (&commandManager, commands::splitAtPlayhead);
        m.addCommandItem (&commandManager, commands::duplicate);
        m.addCommandItem (&commandManager, commands::moveBy);

        if (ac != nullptr)
        {
            struct Fade { const char* name; double seconds; };
            const Fade fades[] = { { "None", 0.0 }, { "Short (10 ms)", 0.01 }, { "Medium (100 ms)", 0.1 }, { "Long (1 s)", 1.0 } };

            juce::PopupMenu fadeIn, fadeOut, gain;

            for (auto& f : fades)
            {
                auto d = te::TimeDuration::fromSeconds (f.seconds);
                fadeIn.addItem (juce::PopupMenu::Item (f.name).setEnabled (editable)
                                    .setTicked (std::abs (ac->getFadeIn().inSeconds() - f.seconds) < 0.001)
                                    .setAction (withClip ([d] (Session& s, te::Clip& c)
                                    { s.setClipFades (c, d, dynamic_cast<te::AudioClipBase&> (c).getFadeOut()); })));
                fadeOut.addItem (juce::PopupMenu::Item (f.name).setEnabled (editable)
                                     .setTicked (std::abs (ac->getFadeOut().inSeconds() - f.seconds) < 0.001)
                                     .setAction (withClip ([d] (Session& s, te::Clip& c)
                                     { s.setClipFades (c, dynamic_cast<te::AudioClipBase&> (c).getFadeIn(), d); })));
            }

            for (auto db : { 6.0f, 3.0f, 0.0f, -3.0f, -6.0f, -12.0f })
                gain.addItem (juce::PopupMenu::Item ((db > 0 ? "+" : "") + juce::String ((int) db) + " dB").setEnabled (editable)
                                  .setTicked (std::abs (ac->getGainDB() - db) < 0.05f)
                                  .setAction (withClip ([db] (Session& s, te::Clip& c) { s.setClipGainDb (c, db); })));

            m.addSeparator();
            m.addSubMenu ("Fade in", fadeIn, editable);
            m.addSubMenu ("Fade out", fadeOut, editable);
            m.addSubMenu ("Gain", gain, editable);
        }

        if (auto takes = session->numTakes (*clip); takes > 1)
        {
            juce::PopupMenu takeMenu;
            auto current = session->currentTake (*clip);

            for (int i = 0; i < takes; ++i)
                takeMenu.addItem (juce::PopupMenu::Item ("Take " + juce::String (i + 1)).setTicked (i == current).setEnabled (editable)
                                      .setAction (withClip ([i] (Session& s, te::Clip& c) { s.setCurrentTake (c, i); })));

            m.addSeparator();
            m.addSubMenu ("Takes (" + juce::String (takes) + ")", takeMenu, editable);
        }

        m.addSeparator();
        m.addCommandItem (&commandManager, commands::deleteSelection, "Delete recording");
    }
    else if (auto* t = session->track (trackIndex))
    {
        selection.selectTrack (trackIndex);
        juce::PopupMenu colourMenu;

        for (int i = 0; i < 8; ++i)
        {
            auto c = colours::trackColour (i);
            static const char* names[] = { "Violet", "Pink", "Teal", "Amber", "Blue", "Lilac", "Coral", "Lime" };
            colourMenu.addItem (juce::PopupMenu::Item (names[i]).setColour (c).setTicked (t->getColour() == c)
                                    .setAction ([this, trackIndex, c] { if (auto* tr = session->track (trackIndex)) tr->setColour (c); }));
        }

        m.addSectionHeader (t->getName());
        m.addItem (juce::PopupMenu::Item ("Rename").setAction ([this, trackIndex] { arrange->renameTrack (trackIndex); }));
        m.addSubMenu ("Colour", colourMenu);
        m.addSeparator();
        m.addCommandItem (&commandManager, commands::muteTrack);
        m.addCommandItem (&commandManager, commands::soloTrack);
        m.addCommandItem (&commandManager, commands::armTrack);
        m.addSeparator();
        m.addCommandItem (&commandManager, commands::deleteSelection, "Delete track");
    }
    else
    {
        m.addCommandItem (&commandManager, commands::addTrack);
        m.addItem (juce::PopupMenu::Item ("Add drum track").setEnabled (! session->isRecording()).setAction ([this]
        {
            if (auto* t = session->addDrumTrack())
            {
                t->setColour (colours::trackColour (3));
                selection.selectTrack (session->numTracks() - 1);
                showBottomTab (drumsPage);
            }
        }));
        m.addCommandItem (&commandManager, commands::importAudio);
        m.addCommandItem (&commandManager, commands::addMarker);
    }

    m.showMenuAsync (juce::PopupMenu::Options().withMinimumWidth (220));
}

bool MainComponent::isTyping() const
{
    return dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr;
}

void MainComponent::deleteSelection()
{
    if (session == nullptr || isTyping() || session->isRecording())
        return;

    if (selection.hasClip())
    {
        if (auto* clip = te::findClipForID (session->edit(), selection.selectedClip()))
            session->deleteClip (clip);

        selection.selectTrack (selection.selectedTrack());
    }
    else if (selection.hasTrack())
    {
        arrange->confirmDeleteTrack (selection.selectedTrack());
    }
}

void MainComponent::silenceSelection()
{
    if (session == nullptr || isTyping() || session->isRecording())
        return;

    // An area silences that stretch of every selected track; a recording alone goes quiet whole.
    auto range = selection.selectedRange();
    auto tracks = selection.selectedTracks();

    if (! selection.hasRange())
    {
        if (auto* clip = te::findClipForID (session->edit(), selection.selectedClip()))
        {
            range = clip->getPosition().time;
            tracks = { selection.selectedTrack() };
        }
    }

    if (range.isEmpty() || tracks.isEmpty())
    {
        banner.show ("Drag across a part of the song first, then Silence (Cmd+L).");
        return;
    }

    session->beginGesture ("Silence");
    auto any = false;
    for (auto t : tracks)
        any = session->silence (t, range) || any;

    if (any)
        session->endGesture();
    else
        session->cancelGesture();

    if (! any)
        banner.show ("Nothing to silence there.");
    else if (selection.hasClip())
        selection.selectTrack (selection.selectedTrack());
}

//==============================================================================
void MainComponent::getAllCommands (juce::Array<juce::CommandID>& ids)
{
    ids.addArray (commands::all());
}

void MainComponent::getCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info)
{
    commands::describe (id, info);

    auto hasSong = session != nullptr;
    auto recording = hasSong && session->isRecording();

    // While any dialog or pop-up is open, keys belong to it, not the song.
    if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0)
    {
        info.setActive (false);
        return;
    }
    auto track = hasSong ? session->track (selection.selectedTrack()) : nullptr;

    switch (id)
    {
        case commands::newSong: case commands::openSong: case commands::audioSettings:
            info.setActive (! recording); break;
        case commands::closeWindow:
            info.setActive (! recording && app.closeWindow != nullptr); break;
        case commands::restartAudio:
            info.setActive (! recording); break;
        case commands::save: case commands::revealSong: case commands::togglePlay: case commands::record: case commands::toStart: case commands::toEnd: case commands::zoomIn: case commands::zoomOut:
            info.setActive (hasSong); break;
        case commands::addTrack: case commands::exportSong: case commands::karaoke: case commands::saveAs: case commands::renameSong:
            info.setActive (hasSong && ! recording); break;
        case commands::deleteSelection:
            info.setActive (hasSong && ! recording && selection.hasTrack()); break;
        case commands::selectAll:
            info.setActive (hasSong && session->numTracks() > 0 && ! isTyping()); break;
        case commands::silence:
            info.setActive (hasSong && ! recording && (selection.hasRange() || selection.hasClip())); break;
        case commands::selectPrevTrack: case commands::selectNextTrack:
            info.setActive (hasSong && session->numTracks() > 0); break;
        case commands::muteTrack:
            info.setActive (track != nullptr); info.setTicked (track != nullptr && track->isMuted (false)); break;
        case commands::soloTrack:
            info.setActive (track != nullptr); info.setTicked (track != nullptr && track->isSolo (false)); break;
        case commands::armTrack:
            info.setActive (track != nullptr && ! recording);
            info.setTicked (track != nullptr && session->isArmed (selection.selectedTrack())); break;
        case commands::undo:
            info.setActive (hasSong && ! recording && ! session->inGesture() && session->canUndo()); break;
        case commands::redo:
            info.setActive (hasSong && ! recording && ! session->inGesture() && session->canRedo()); break;
        case commands::splitAtPlayhead:
            info.setActive (hasSong && ! recording && clipForPlayheadEdit() != nullptr); break;
        case commands::duplicate: case commands::nudgeLeft: case commands::nudgeRight:
        case commands::nudgeLeftFine: case commands::nudgeRightFine: case commands::moveBy:
            info.setActive (hasSong && ! recording && selectedClip() != nullptr); break;
        case commands::toggleSnap:
            info.setActive (hasSong); info.setTicked (hasSong && session->grid != GridSize::off); break;
        case commands::addMarker:
            info.setActive (hasSong && ! recording); break;
        case commands::toggleMetronome:
            info.setActive (hasSong); info.setTicked (hasSong && session->metronome()); break;
        case commands::importAudio:
            info.setActive (hasSong && ! recording); break;
        case commands::measureLatency:
            info.setActive (hasSong && ! recording); break;
        case commands::lowLatency:
            info.setActive (hasSong && ! recording); info.setTicked (hasSong && session->lowLatencyMonitoring()); break;
        case commands::toggleLoop:
            info.setActive (hasSong && ! recording); info.setTicked (hasSong && session->looping()); break;
        case commands::togglePunch:
            info.setActive (hasSong && ! recording); info.setTicked (hasSong && session->punch()); break;
        default:
            info.setActive (false); break; // arrives with later tasks
    }
}

bool MainComponent::perform (const InvocationInfo& info)
{
    if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0)
        return false;


    if (session == nullptr && info.commandID != commands::newSong && info.commandID != commands::openSong && info.commandID != commands::audioSettings
         && info.commandID != commands::closeWindow && info.commandID != commands::restartAudio)
        return false;

    auto index = selection.selectedTrack();
    auto* track = session != nullptr ? session->track (index) : nullptr;

    switch (info.commandID)
    {
        case commands::newSong:          newSong(); break;
        case commands::openSong:         openSongDialog(); break;
        case commands::save:             save(); break;
        case commands::saveAs:           saveSongAs(); break;
        case commands::renameSong:       renameSongDialog(); break;
        case commands::closeWindow:      if (app.closeWindow) app.closeWindow (*this); break;
        case commands::restartAudio:
            app.restartAudio();
            banner.show ("Audio restarted.");
            break;
        case commands::revealSong:       session->folder().root.revealToUser(); break;
        case commands::audioSettings:    showAudioSettings(); break;
        case commands::measureLatency:   showCalibration(); break;
        case commands::lowLatency:
            session->setLowLatencyMonitoring (! session->lowLatencyMonitoring());
            properties.getUserSettings()->setValue ("lowLatencyMonitoring", session->lowLatencyMonitoring());
            properties.saveIfNeeded();
            banner.show (session->lowLatencyMonitoring() ? "Low-latency monitoring on: effects that add delay pause while you record."
                                                         : "Low-latency monitoring off: all effects stay on while you record.");
            break;
        case commands::deleteSelection:  deleteSelection(); break;
        case commands::selectAll:        selection.selectAllTracks (session->numTracks()); break;
        case commands::silence:          silenceSelection(); break;
        case commands::addTrack:         arrange->addTrack(); selection.selectTrack (session->numTracks() - 1); break;
        case commands::togglePlay:       session->togglePlay(); break;
        case commands::record:           record(); break;
        case commands::toStart:          session->setPosition ({}); arrange->revealPlayhead(); break;
        case commands::exportSong:       showExport(); break;
        case commands::karaoke:          startKaraoke(); break;
        case commands::toEnd:            session->setPosition (te::TimePosition() + session->length()); arrange->revealPlayhead(); break;
        case commands::zoomIn:           arrange->zoom (1.5); break;
        case commands::zoomOut:          arrange->zoom (1.0 / 1.5); break;

        case commands::undo:   session->undo(); break;
        case commands::redo:   session->redo(); break;

        case commands::splitAtPlayhead:
            if (auto* c = clipForPlayheadEdit())
                if (auto* right = session->splitClip (*c, session->position()))
                    selection.selectClip (right->itemID, index);
            break;

        case commands::duplicate:
            if (auto* c = selectedClip())
                if (auto* copy = session->duplicateClip (*c))
                    selection.selectClip (copy->itemID, index);
            break;

        case commands::nudgeLeft: case commands::nudgeRight: case commands::nudgeLeftFine: case commands::nudgeRightFine:
            if (auto* c = selectedClip())
            {
                auto fine = info.commandID == commands::nudgeLeftFine || info.commandID == commands::nudgeRightFine;
                auto left = info.commandID == commands::nudgeLeft || info.commandID == commands::nudgeLeftFine;
                auto step = session->nudgeStep (fine);
                session->moveClipBy (*c, left ? te::TimeDuration() - step : step);
            }
            break;

        case commands::moveBy:
            if (auto* c = selectedClip())
            {
                auto* w = new juce::AlertWindow ("Move recording", "Milliseconds to move (negative = earlier):", juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("ms", "0");
                w->addButton ("Move", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                juce::Component::SafePointer<MainComponent> safe (this);
                auto id = c->itemID;
                w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, id] (int r)
                {
                    if (safe == nullptr || safe->session == nullptr || r != 1)
                        return;

                    if (auto* clip = te::findClipForID (safe->session->edit(), id))
                        safe->session->moveClipBy (*clip, te::TimeDuration::fromSeconds (w->getTextEditorContents ("ms").getDoubleValue() / 1000.0));
                }), true);
            }
            break;

        case commands::toggleSnap:
            session->grid = session->grid == GridSize::off ? GridSize::beat : GridSize::off;
            banner.show (session->grid == GridSize::off ? "Snap off: recordings move freely." : "Snap on: recordings snap to the beat.");
            break;

        case commands::toggleMetronome:
            session->setMetronome (! session->metronome());
            break;

        case commands::toggleLoop:
            if (! session->looping() && session->loopRange().getLength() < te::TimeDuration::fromSeconds (0.1))
                session->setLoopRange ({ te::TimePosition(), session->edit().tempoSequence.toTime (tracktion::BeatPosition::fromBeats (8.0)) });
            session->setLooping (! session->looping());
            break;

        case commands::togglePunch:
            session->setPunch (! session->punch());
            break;

        case commands::importAudio:
        {
            chooser = std::make_unique<juce::FileChooser> ("Import audio", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                           "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
            auto target = selection.hasTrack() ? selection.selectedTrack() : session->numTracks();
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [this, target] (const juce::FileChooser& fc)
            {
                juce::StringArray paths;
                for (auto& f : fc.getResults())
                    paths.add (f.getFullPathName());

                if (! paths.isEmpty() && arrange != nullptr)
                    arrange->importFiles (paths, target, session->position());
            });
            break;
        }

        case commands::addMarker:
            session->addMarker (session->position(), "Marker " + juce::String (session->markers().size() + 1));
            break;

        case commands::selectPrevTrack:
            selection.selectTrack (juce::jlimit (0, session->numTracks() - 1, index < 0 ? 0 : index - 1)); break;
        case commands::selectNextTrack:
            selection.selectTrack (juce::jlimit (0, session->numTracks() - 1, index + 1)); break;

        case commands::muteTrack:        if (track != nullptr) track->setMute (! track->isMuted (false)); break;
        case commands::soloTrack:        if (track != nullptr) track->setSolo (! track->isSolo (false)); break;
        case commands::armTrack:
            if (track != nullptr)
            {
                if (session->trackInput (index).isEmpty())
                    banner.show ("Pick an input for this track first (the box under its name).");
                else
                    session->setArmed (index, ! session->isArmed (index));
            }
            break;

        default: return false;
    }

    commandManager.commandStatusChanged();
    return true;
}

//==============================================================================
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Track", "Transport", "View", "Audio", "Window" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String& name)
{
    juce::PopupMenu m;
    auto add = [&] (juce::CommandID id) { m.addCommandItem (&commandManager, id); };

    if (index == 0)
    {
        for (auto id : { commands::newSong, commands::openSong }) add (id);
        m.addSeparator();
        for (auto id : { commands::save, commands::saveAs, commands::renameSong, commands::revealSong }) add (id);
        m.addSeparator();
        m.addItem ("Setup...", [this] { if (app.openSetup) app.openSetup(); });
        m.addItem ("Open Karaoke", app.switchToKaraoke != nullptr, false, [this] { if (app.switchToKaraoke) app.switchToKaraoke(); });
        m.addItem ("Open Video", app.switchToVideo != nullptr, false, [this] { if (app.switchToVideo) app.switchToVideo(); });
        m.addSeparator();
        add (commands::closeWindow);
        m.addSeparator();
        for (auto id : { commands::importAudio, commands::exportSong }) add (id);
        m.addSeparator();
        add (commands::karaoke);
        return m;
    }

    if (index == 1)
    {
        for (auto id : { commands::undo, commands::redo }) add (id);
        m.addSeparator();
        for (auto id : { commands::splitAtPlayhead, commands::duplicate, commands::deleteSelection, commands::silence }) add (id);
        add (commands::selectAll);
        m.addSeparator();
        for (auto id : { commands::nudgeLeft, commands::nudgeRight, commands::nudgeLeftFine, commands::nudgeRightFine, commands::moveBy }) add (id);
        m.addSeparator();
        add (commands::addMarker);
        return m;
    }

    // The rest list their category in order.
    for (auto id : commands::all())
    {
        juce::ApplicationCommandInfo info (id);
        commands::describe (id, info);

        if (info.categoryName == name)
            add (id);
    }

    if (name == "Audio")
    {
        m.addSeparator();
        m.addItem ("Plugins...", [this] { showPluginManager(); });
    }

    if (name == "Window" && app.windowNames && app.showWindow)
    {
        auto names = app.windowNames();
        auto here = session != nullptr ? session->folder().name() : juce::String();

        for (int i = 0; i < names.size(); ++i)
            m.addItem (juce::PopupMenu::Item (names[i]).setTicked (names[i] == here)
                                                       .setAction ([this, i] { app.showWindow (i); }));
    }

    return m;
}

void MainComponent::menuItemSelected (int, int) {}

//==============================================================================
MainWindow::MainWindow (AppContext& a)
    : DocumentWindow ("Tracksmith", colours::background, DocumentWindow::allButtons), app (a)
{
    mainComponent = new MainComponent (app);
    setUsingNativeTitleBar (true);
    setContentOwned (mainComponent, true);
    setResizable (true, true);
    setResizeLimits (900, 560, 10000, 10000);
    centreWithSize (1280, 800);

    mainComponent->setApplicationCommandManagerToWatch (&mainComponent->getCommandManager());
    addKeyListener (mainComponent->getCommandManager().getKeyMappings());

   #if ! JUCE_MAC
    setMenuBar (mainComponent);
   #endif
}

MainWindow::~MainWindow()
{
   #if JUCE_MAC
    if (juce::MenuBarModel::getMacMainMenu() == mainComponent)
        juce::MenuBarModel::setMacMainMenu (nullptr);
   #else
    setMenuBar (nullptr);
   #endif
}

void MainWindow::activeWindowStatusChanged()
{
    if (! isActiveWindow())
        return;

   #if JUCE_MAC
    // The Mac menu bar belongs to the window in front.
    juce::MenuBarModel::setMacMainMenu (mainComponent);
   #endif

    mainComponent->windowActivated();
}

void MainWindow::closeButtonPressed()
{
    if (app.closeWindow)
        app.closeWindow (*mainComponent);
    else
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
}
}
