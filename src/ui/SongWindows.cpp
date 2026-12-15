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

    // Device messages reach every window.
    app.notify = [this] (const juce::String& message)
    {
        for (auto& w : windows)
            w->content().notify (message);
    };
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
    app.notify = nullptr;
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

    // The last window closing quits (unless Karaoke or Video is open), which keeps it in the list to reopen next time.
    auto last = size() == 1 && ! closingAll;

    if (last && ! (app.karaokeOpen && app.karaokeOpen()) && ! (app.videoOpen && app.videoOpen()))
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
        return;
    }

    content.closeSongDiscardingIfBlank();
    w->setVisible (false);

    if (! last)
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

void SongWindows::toFront()
{
    for (auto& w : windows)
        if (w->isVisible())
        {
            w->toFront (true);
            return;
        }

    openStartupSongs();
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
