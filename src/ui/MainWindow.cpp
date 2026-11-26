#include "MainWindow.h"
#include "AudioSettingsPanel.h"
#include "Theme.h"
#include "core/Permissions.h"
#include "core/Recovery.h"

namespace ts
{
namespace
{
    constexpr const char* lastSongKey = "lastSong";
    constexpr int browserWidth = 220, bottomHeight = 170;

    enum MenuIds { newSong = 1, openSong, save, reveal, settings, addTrack };
}

MainComponent::MainComponent (te::Engine& e, juce::ApplicationProperties& p)
    : engine (e), properties (p)
{
    setWantsKeyboardFocus (true);

    for (auto* l : { &browserPlaceholder, &bottomPlaceholder })
    {
        addAndMakeVisible (l);
        l->setJustificationType (juce::Justification::centred);
        l->setColour (juce::Label::textColourId, colours::textDim);
        l->setFont (juce::FontOptions (13.0f));
    }

    browserPlaceholder.setText ("Effects, plugins and drum styles\nwill appear here.", juce::dontSendNotification);
    bottomPlaceholder.setText ("Mixer, effect chains and the drum editor will appear here.", juce::dontSendNotification);

    addChildComponent (banner);

    deviceWatcher = std::make_unique<DeviceWatcher> (engine.getDeviceManager().deviceManager,
        [this] (const juce::String& lost)
        {
            // Any take in progress was already ended (and kept) when the device stopped.
            if (session != nullptr)
                session->stop();

            auto* now = engine.getDeviceManager().deviceManager.getCurrentAudioDevice();
            banner.show (lost + " was disconnected. "
                         + (now != nullptr ? "Now using " + now->getName() + "." : juce::String ("No audio device is available."))
                         + " Plug it back in and Tracksmith will switch back.");
        },
        [this] (const juce::String& returned)
        {
            if (session != nullptr && session->isRecording())
                return;

            auto& dm = engine.getDeviceManager().deviceManager;
            auto setup = dm.getAudioDeviceSetup();
            setup.inputDeviceName = returned;
            setup.outputDeviceName = returned;

            if (dm.setAudioDeviceSetup (setup, true).isEmpty())
                banner.show (returned + " is back.");
        });

    setSize (1280, 800);
}

MainComponent::~MainComponent()
{
    if (session != nullptr)
        session->stop();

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
                "Allow it in System Settings > Privacy & Security > Microphone, then try again.");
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
    if (session != nullptr)
    {
        session->stop();
        saveSong (true);
    }

    arrange = nullptr;
    transport = nullptr;
    autosaver = nullptr;
    session = nullptr;

    session = Session::open (engine, folder);

    if (session == nullptr)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't open song",
                                                "Tracksmith couldn't read " + folder.root.getFullPathName());
        return;
    }

    autosaver = std::make_unique<Autosaver> (*session);
    session->onRecordingStopped = [this] { if (autosaver) autosaver->saveNow(); };

    transport = std::make_unique<TransportBar> (*session);
    transport->onRecordPressed = [this] { record(); };
    transport->onSettingsPressed = [this] { showAudioSettings(); };
    addAndMakeVisible (*transport);

    arrange = std::make_unique<ArrangeView> (*session);
    arrange->onArmWithoutInput = [this] (int)
    {
        banner.show ("Pick an input for this track first (the box under its name).");
    };
    addAndMakeVisible (*arrange);

    properties.getUserSettings()->setValue (lastSongKey, folder.root.getFullPathName());
    properties.saveIfNeeded();

    if (auto recovered = recoverOrphanedTakes (*session); recovered > 0)
    {
        autosaver->saveNow();
        banner.show ("Recovered " + juce::String (recovered) + " take(s) from an interrupted session.");
    }

    if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
        w->setName ("Tracksmith - " + folder.name());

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

void MainComponent::newSongDialog()
{
    auto dir = ProjectFolder::defaultSongsDir();
    dir.createDirectory();

    auto* w = new juce::AlertWindow ("New song", "Name your song:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", ProjectFolder::firstFreeName (dir, "New Song"));
    w->addButton ("Create", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MainComponent> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, dir] (int result)
    {
        if (safe == nullptr || result != 1)
            return;

        ProjectFolder folder;
        auto name = ProjectFolder::firstFreeName (dir, w->getTextEditorContents ("name"));

        if (auto r = ProjectFolder::create (dir, name, folder); r.wasOk())
            safe->openSong (folder);
        else
            safe->banner.show (r.getErrorMessage());
    }), true);
}

void MainComponent::openSongDialog()
{
    chooser = std::make_unique<juce::FileChooser> ("Open a song", ProjectFolder::defaultSongsDir(), "*.tracksmith");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();

        if (f == juce::File())
            return;

        ProjectFolder folder;

        if (auto r = ProjectFolder::open (f, folder); r.wasOk())
            openSong (folder);
        else
            banner.show ("That folder isn't a Tracksmith song (it should end in .tracksmith).");
    });
}

void MainComponent::showAudioSettings()
{
    if (session != nullptr && session->isRecording())
    {
        banner.show ("Stop recording before changing audio settings.");
        return;
    }

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new AudioSettingsPanel (engine));
    o.dialogTitle = "Audio Settings";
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

    bool anyArmed = false;

    for (int i = 0; i < session->numTracks(); ++i)
        anyArmed = anyArmed || session->isArmed (i);

    if (! anyArmed)
    {
        banner.show ("Arm a track first: pick its input, then press its red R button.");
        return;
    }

    session->toggleRecord();
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    g.setColour (colours::panel);
    g.fillRect (getLocalBounds().removeFromRight (browserWidth));
    g.fillRect (getLocalBounds().removeFromBottom (bottomHeight));
    g.setColour (colours::outline);
    g.drawVerticalLine (getWidth() - browserWidth, (float) TransportBar::height, (float) getHeight() - bottomHeight);
    g.drawHorizontalLine (getHeight() - bottomHeight, 0.0f, (float) getWidth());
}

void MainComponent::resized()
{
    auto r = getLocalBounds();

    if (transport != nullptr)
        transport->setBounds (r.removeFromTop (TransportBar::height));

    banner.setBounds (getLocalBounds().withTop (TransportBar::height).withHeight (DeviceBanner::height));
    bottomPlaceholder.setBounds (r.removeFromBottom (bottomHeight));
    browserPlaceholder.setBounds (r.removeFromRight (browserWidth));

    if (arrange != nullptr)
        arrange->setBounds (r);
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (session == nullptr)
        return false;

    auto cmd = juce::ModifierKeys::commandModifier;

    if (key == juce::KeyPress::spaceKey)                         { session->togglePlay(); return true; }
    if (key == juce::KeyPress ('r') || key == juce::KeyPress ('R')) { record(); return true; }
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        return arrange->deleteSelection();
    if (key == juce::KeyPress::homeKey)                          { session->setPosition ({}); return true; }
    if (key == juce::KeyPress ('s', cmd, 0))                     { saveSong (true); return true; }
    if (key == juce::KeyPress ('t', cmd, 0))                     { arrange->addTrack(); return true; }
    if (key == juce::KeyPress ('n', cmd, 0))                     { newSongDialog(); return true; }
    if (key == juce::KeyPress ('o', cmd, 0))                     { openSongDialog(); return true; }

    return false;
}

//==============================================================================
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Track" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
{
    juce::PopupMenu m;

    if (index == 0)
    {
        m.addItem (juce::PopupMenu::Item ("New Song...").setAction ([this] { newSongDialog(); }));
        m.addItem (juce::PopupMenu::Item ("Open Song...").setAction ([this] { openSongDialog(); }));
        m.addSeparator();
        m.addItem (juce::PopupMenu::Item ("Save").setAction ([this] { saveSong (true); }));
        m.addItem (juce::PopupMenu::Item ("Show Song in Finder").setAction ([this]
        {
            if (session != nullptr)
                session->folder().root.revealToUser();
        }));
        m.addSeparator();
        m.addItem (juce::PopupMenu::Item ("Audio Settings...").setAction ([this] { showAudioSettings(); }));
    }
    else if (index == 1)
    {
        m.addItem (juce::PopupMenu::Item ("Add Track").setAction ([this] { if (arrange) arrange->addTrack(); }));
    }

    return m;
}

//==============================================================================
MainWindow::MainWindow (te::Engine& engine, juce::ApplicationProperties& props)
    : DocumentWindow ("Tracksmith", colours::background, DocumentWindow::allButtons)
{
    mainComponent = new MainComponent (engine, props);
    setUsingNativeTitleBar (true);
    setContentOwned (mainComponent, true);
    setResizable (true, true);
    setResizeLimits (900, 560, 10000, 10000);
    centreWithSize (1280, 800);
    setVisible (true);

   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (mainComponent);
   #else
    setMenuBar (mainComponent);
   #endif

    mainComponent->openStartupSong();
}

MainWindow::~MainWindow()
{
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #else
    setMenuBar (nullptr);
   #endif
}

void MainWindow::closeButtonPressed()
{
    juce::JUCEApplication::getInstance()->systemRequestedQuit();
}
}
