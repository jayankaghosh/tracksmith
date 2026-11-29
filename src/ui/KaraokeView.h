#pragma once

#include "AppContext.h"
#include "Widgets.h"
#include "core/Session.h"
#include "karaoke/Lyrics.h"

namespace ts
{
/** Karaoke mode: pick a song, the vocals are taken out, the lyrics scroll in time, you sing and
    record, your voice is made to sound like the record, and you export. Nothing else. */
class KaraokeView : public juce::Component,
                    public juce::FileDragAndDropTarget,
                    private juce::Timer
{
public:
    explicit KaraokeView (AppContext&);
    ~KaraokeView() override;

    /** A song file to sing (vocals are removed first), or a karaoke song made before. */
    void openSong (const juce::File&);
    void chooseSong();
    /** A YouTube link: a one-time personal-use agreement, then yt-dlp downloads the audio. */
    void pasteLink();
    void exportSong();
    /** Moves to a moment in the song (not while recording). */
    void setPosition (double seconds);

    std::function<void()> onSwitchToStudio;

    /** Where karaoke songs are kept: ~/Music/Tracksmith/Karaoke */
    static juce::File karaokeDir();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    class LyricsView;
    struct Job;

    void timerCallback() override;
    void showRecent();
    void askForLink();
    void startDownload (const juce::String& link);
    void closeSong();
    void openPrepared (const ProjectFolder&, const juce::File& backing, const juce::File& vocals, bool setUp);
    void findLyrics (const juce::String& query);
    void pasteLyrics();
    void searchLyricsDialog();
    void setLyrics (std::vector<LyricLine>, const juce::String& note);
    void togglePlay();
    void record();
    void matchToRecord();
    void setStatus (const juce::String&);
    void refreshInputs();
    void setGuideLevel (double percent);
    void runJob (std::shared_ptr<Job>, std::function<void (Job&)> work, std::function<void (Job&)> done);

    AppContext& app;
    std::unique_ptr<Session> session;
    ProjectFolder folder;
    juce::String songName, searchQuery;
    juce::File backingFile, vocalsFile;
    int vocalTrack = -1, guideTrack = -1;
    std::vector<LyricLine> lyrics;

    enum class Stage { empty, preparing, ready } stage = Stage::empty;
    std::vector<std::shared_ptr<Job>> jobs;
    std::shared_ptr<Job> preparing, lyricsJob;
    double prepareProgress = 0.0;
    juce::String prepareText, status;

    juce::TextButton chooseButton { "Choose song..." }, linkButton { "YouTube link..." }, studioButton { "Studio" }, cancelButton { "Cancel" };
    juce::TextButton playButton { "Play" }, recordButton { "Record" }, exportButton { "Export" };
    juce::TextButton searchLyricsButton { "Find lyrics..." }, pasteLyricsButton { "Paste lyrics..." },
                     earlierButton { "Lyrics earlier" }, laterButton { "Lyrics later" }, matchButton { "Sound like the record" };
    juce::ToggleButton hearYourself { "Hear yourself" };
    juce::ComboBox micBox;
    juce::Slider position { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox },
                 guide { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label timeLabel, guideLabel;
    juce::ProgressBar bar { prepareProgress };
    juce::OwnedArray<juce::TextButton> recentButtons, newButtons;
    int framesSinceDownloadsCheck = 0;
    std::unique_ptr<LyricsView> lyricsView;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastExport;
    juce::Rectangle<int> lightArea;
    float inputPeak = 0.0f;
    double clipUntil = 0.0;
    bool draggingOver = false, wasRecording = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

/** The karaoke mode window, with its own small menu. */
class KaraokeWindow : public juce::DocumentWindow,
                      private juce::MenuBarModel
{
public:
    explicit KaraokeWindow (AppContext&);
    ~KaraokeWindow() override;

    KaraokeView& view() { return *content; }
    std::function<void()> onSwitchToStudio;

    void closeButtonPressed() override;

private:
    juce::StringArray getMenuBarNames() override { return { "Karaoke" }; }
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    void menuItemSelected (int, int) override {}

    AppContext& app;
    KaraokeView* content;
};
}
