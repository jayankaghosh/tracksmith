#pragma once

#include "MainWindow.h"
#include "core/DeviceWatcher.h"

namespace ts
{
/** Every open song has its own window. Opening a song that is already open brings its window forward;
    an untouched new song is simply replaced. The open songs are reopened at the next launch. */
class SongWindows
{
public:
    explicit SongWindows (AppContext&);
    ~SongWindows();

    /** At launch: the songs open last time, or a new untitled one. */
    void openStartupSongs();

    void open (const ProjectFolder&, MainComponent* from = nullptr);
    void newSong();
    void close (MainComponent&);

    /** At quit: saves and closes every song. */
    void closeAll();

    /** Closes the audio interface and opens it again, as restarting the app would. */
    void restartAudio();

    /** How many windows are showing a song. */
    int size() const
    {
        return (int) std::count_if (windows.begin(), windows.end(), [] (auto& w) { return w->isVisible(); });
    }

private:
    MainWindow* windowFor (const juce::File& root) const;
    MainWindow* windowOf (const MainComponent&) const;
    MainWindow& createWindow();
    void remember();

    AppContext& app;
    std::vector<std::unique_ptr<MainWindow>> windows;
    std::unique_ptr<DeviceWatcher> deviceWatcher;
    bool closingAll = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
}
