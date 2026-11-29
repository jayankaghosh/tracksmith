#pragma once

#include "MainWindow.h"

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

    /** Brings a song window forward, opening the songs from last time if none is showing. */
    void toFront();

    /** At quit: saves and closes every song. */
    void closeAll();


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
    bool closingAll = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
}
