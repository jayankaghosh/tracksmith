#include "SongWindows.h"

namespace ts
{
namespace
{
    constexpr const char* openSongsKey = "openSongs";
    constexpr const char* lastSongKey = "lastSong";
}

SongWindows::SongWindows (AppContext& a) : app (a)
{
    app.openInWindow = [this] (const ProjectFolder& f, MainComponent& from) { open (f, &from); };
    app.newWindow = [this] { newSong(); };
    app.closeWindow = [this] (MainComponent& c) { close (c); };
    app.songsChanged = [this] { remember(); };
    app.windowNames = [this]
    {
        juce::StringArray names;

        for (auto& w : windows)
            if (auto* s = w->content().currentSession(); s != nullptr && w->isVisible())
                names.add (s->folder().name());

        return names;
    };
    app.showWindow = [this] (int index)
    {
        for (auto& w : windows)
            if (w->isVisible() && w->content().currentSession() != nullptr && index-- == 0)
                w->toFront (true);
    };

    // An interface unplugged or plugged back in matters to every open song.
    deviceWatcher = std::make_unique<DeviceWatcher> (app.engine.getDeviceManager().deviceManager,
        [this] (const juce::String& lost)
        {
            // Any take in progress was already ended (and kept) when the device stopped.
            auto* now = app.engine.getDeviceManager().deviceManager.getCurrentAudioDevice();
            auto message = lost + " was disconnected. "
                         + (now != nullptr ? "Now using " + now->getName() + "." : juce::String ("No audio device is available."))
                         + " Plug it back in and Tracksmith will switch back.";

            for (auto& w : windows)
            {
                if (auto* s = w->content().currentSession())
                    s->stop();

                w->content().notify (message);
            }

            // The replacement is opened while macOS is still switching devices (headphones out, speakers in),
            // which can leave the sound garbled until the audio is opened again. So open it again once
            // things have settled, as restarting the app would.
            juce::Timer::callAfterDelay (1500, [this, alive = std::weak_ptr<bool> (alive)]
            {
                if (! alive.expired())
                    restartAudio();
            });
        },
        [this] (const DeviceWatcher::Roles& back)
        {
            if (auto* live = app.activeSong.current(); live != nullptr && live->isRecording())
                return;

            auto& dm = app.engine.getDeviceManager().deviceManager;
            auto setup = dm.getAudioDeviceSetup();
            setup.inputDeviceName = back.input;
            setup.outputDeviceName = back.output;

            if (dm.setAudioDeviceSetup (setup, true).isEmpty())
                for (auto& w : windows)
                    w->content().notify ("Switched back to " + (back.input == back.output || back.input.isEmpty()
                                                                    ? back.output : back.input + " and " + back.output) + ".");
        });

    app.restartAudio = [this] { restartAudio(); };
}

void SongWindows::restartAudio()
{
    if (auto* live = app.activeSong.current(); live != nullptr && live->isRecording())
        return;   // never cut a take short; it's tried again from the menu

    for (auto& w : windows)
        if (auto* s = w->content().currentSession())
            s->stop();

    // A fresh open, exactly as at launch: close the device, then open the same input and output again.
    auto& dm = app.engine.getDeviceManager().deviceManager;
    auto setup = dm.getAudioDeviceSetup();
    dm.closeAudioDevice();

    if (dm.setAudioDeviceSetup (setup, true).isNotEmpty())
        dm.restartLastAudioDevice();
}

SongWindows::~SongWindows()
{
    if (! windows.empty())
        closeAll();

    app.openInWindow = nullptr;
    app.newWindow = nullptr;
    app.closeWindow = nullptr;
    app.songsChanged = nullptr;
    app.windowNames = nullptr;
    app.showWindow = nullptr;
    app.restartAudio = nullptr;
}

void SongWindows::openStartupSongs()
{
    auto* settings = app.properties.getUserSettings();
    auto saved = juce::StringArray::fromLines (settings->getValue (openSongsKey));
    saved.removeEmptyStrings();

    // Older versions remembered just one song.
    if (saved.isEmpty() && settings->getValue (lastSongKey).isNotEmpty())
        saved.add (settings->getValue (lastSongKey));

    auto front = juce::File (settings->getValue (lastSongKey));
    MainWindow* frontWindow = nullptr;

    for (auto& path : saved)
    {
        ProjectFolder folder;

        if (ProjectFolder::open (juce::File (path), folder).failed() || windowFor (folder.root) != nullptr)
            continue;

        auto& w = createWindow();
        w.content().openSong (folder);

        if (folder.root == front)
            frontWindow = &w;
    }

    if (windows.empty())
        newSong();
    else if (frontWindow != nullptr)
        frontWindow->toFront (true);

    remember();
}

void SongWindows::open (const ProjectFolder& folder, MainComponent* from)
{
    if (auto* existing = windowFor (folder.root))
    {
        existing->toFront (true);
        return;
    }

    // An untouched new song in the window asking is replaced rather than left open beside it.
    if (from != nullptr && from->isBlank())
    {
        from->closeSongDiscardingIfBlank();
        from->openSong (folder);
        return;
    }

    auto& w = createWindow();
    w.content().openSong (folder);
    w.toFront (true);
}

void SongWindows::newSong()
{
    auto dir = ProjectFolder::defaultSongsDir();
    dir.createDirectory();

    ProjectFolder folder;

    if (auto r = ProjectFolder::create (dir, ProjectFolder::firstFreeName (dir, "Untitled"), folder); r.failed())
    {
        if (! windows.empty())
            windows.back()->content().notify (r.getErrorMessage());

        return;
    }

    open (folder);

    if (auto* w = windowFor (folder.root))
        w->content().markNewSong();
}

void SongWindows::close (MainComponent& content)
{
    auto* w = windowOf (content);

    if (w == nullptr)
        return;

    if (auto* s = content.currentSession(); s != nullptr && s->isRecording())
    {
        content.notify ("Stop recording before closing this song.");
        return;
    }

    // The last window closing quits, which keeps it in the list to reopen next time.
    if (size() == 1 && ! closingAll)
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
        return;
    }

    content.closeSongDiscardingIfBlank();
    w->setVisible (false);
    remember();

    // The window may be inside its own click handler right now, so it goes away just after.
    juce::MessageManager::callAsync ([this, w, alive = std::weak_ptr<bool> (alive)]
    {
        if (alive.expired())
            return;

        for (auto it = windows.begin(); it != windows.end(); ++it)
            if (it->get() == w)
            {
                windows.erase (it);
                break;
            }
    });
}

void SongWindows::closeAll()
{
    remember();
    closingAll = true;

    // Blank untitled songs aren't worth reopening (or keeping).
    while (! windows.empty())
    {
        windows.back()->content().closeSongDiscardingIfBlank();
        windows.pop_back();
    }

    closingAll = false;
}

void SongWindows::remember()
{
    if (closingAll)
        return;

    juce::StringArray songs;
    juce::String front;

    for (auto& w : windows)
    {
        if (auto* s = w->content().currentSession(); s != nullptr && w->isVisible() && ! w->content().isBlank())
        {
            songs.add (s->folder().root.getFullPathName());

            if (w->isActiveWindow() || front.isEmpty())
                front = s->folder().root.getFullPathName();
        }
    }

    auto* settings = app.properties.getUserSettings();
    settings->setValue (openSongsKey, songs.joinIntoString ("\n"));

    if (front.isNotEmpty())
        settings->setValue (lastSongKey, front);

    app.properties.saveIfNeeded();
}

MainWindow* SongWindows::windowFor (const juce::File& root) const
{
    for (auto& w : windows)
        if (auto* s = w->content().currentSession(); s != nullptr && w->isVisible() && s->folder().root == root)
            return w.get();

    return nullptr;
}

MainWindow* SongWindows::windowOf (const MainComponent& content) const
{
    for (auto& w : windows)
        if (&w->content() == &content)
            return w.get();

    return nullptr;
}

MainWindow& SongWindows::createWindow()
{
    auto w = std::make_unique<MainWindow> (app);

    // Each new window sits a little down and right of the one before, like other Mac apps.
    if (! windows.empty())
        w->setTopLeftPosition (windows.back()->getPosition() + juce::Point<int> (28, 28));

    w->setVisible (true);
    windows.push_back (std::move (w));
    return *windows.back();
}
}
