#pragma once

#include "AppContext.h"
#include "Widgets.h"
#include "core/Session.h"
#include "karaoke/Lyrics.h"
#include "karaoke/KaraokeLibrary.h"
#include "Sheet.h"
#include "TakesPanel.h"
#include "EffectsSheet.h"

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
    /** A link to a song (recogniseLink knows which kinds): a one-time personal-use agreement, then yt-dlp downloads the audio. */
    void pasteLink();
    void exportSong();
    /** The effects on your live voice (heard as you sing, kept on the next take). */
    void openVoiceEffects() { openEffects (vocalTrack); }
    /** Moves to a moment in the song (not while recording). */
    void setPosition (double seconds);

    std::function<void()> onSwitchToStudio;

    /** The window came to the front: its song gets the audio interface. */
    void windowActivated();
    bool isRecording() const { return session != nullptr && session->isRecording(); }

    /** Where karaoke songs are kept: ~/Music/Tracksmith/Karaoke */
    static juce::File karaokeDir();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;

private:
    class LyricsView;
    class LibraryList;
    struct Job;

    void timerCallback() override;
    /** The home screen's lists: songs new in Downloads, and the library of songs prepared before. */
    void refreshHome();
    void askForLink();
    void startDownload (const juce::String& link);
    void closeSong();
    void showLibrary();
    void openPrepared (const ProjectFolder&, const juce::File& backing, const juce::File& vocals, bool setUp);
    void findLyrics (const juce::String& query);
    void pasteLyrics();
    /** Shows a question over the view; the answer goes to its onResult, then it closes. */
    void showSheet (std::unique_ptr<stage::Sheet>);
    void searchLyricsDialog();
    void setLyrics (std::vector<LyricLine>, const juce::String& note);
    void togglePlay();
    void record();
    /** After a take is recorded: a fresh live take to sing on, with the same effects and level. */
    void makeLiveTake();
    void setHearYourself (bool);
    void openEffects (int track);
    void refreshTakes();
    void renameTakeAsk (int track);
    void deleteTakeAsk (int track);
    /** Sets a take's effects to sound like the original singer. */
    void matchToRecord (int track);
    void setStatus (const juce::String&);
    void refreshInputs();
    /** The audio devices for the microphone and for the sound out, in their menus. */
    void refreshDevices();
    void useDevice (bool input, const juce::String& name);
    void setGuideLevel (double percent);
    void runJob (std::shared_ptr<Job>, std::function<void (Job&)> work, std::function<void (Job&)> done);
    juce::Rectangle<int> dockArea() const;

    AppContext& app;
    stage::StageLook look;
    std::unique_ptr<Session> session;
    ProjectFolder folder;
    juce::String songName, searchQuery, lyricsSource;
    juce::File backingFile, vocalsFile;
    int vocalTrack = -1, guideTrack = -1, backingTrack = -1;   // vocalTrack: the live take, sung into next
    std::vector<LyricLine> lyrics;
    // What's shown: the lyrics, in English letters when they're in Bengali or Hindi script and that's on.
    std::vector<LyricLine> shownLyrics;
    juce::String shownKey;
    bool englishLetters = false;   // the song's own script until English letters is chosen

    enum class Stage { empty, preparing, ready } stage = Stage::empty;
    std::vector<std::shared_ptr<Job>> jobs;
    std::shared_ptr<Job> preparing, lyricsJob;
    double prepareProgress = 0.0;
    juce::String prepareText, status;
    double statusAt = 0.0;

    // Header
    juce::TextButton newSongButton { "New song" }, studioButton { "Studio" };
    // Home
    juce::TextButton chooseCard { "Choose a song" }, linkCard { "From a link" }, cancelButton { "Cancel" };
    juce::TextEditor librarySearch;
    std::unique_ptr<LibraryList> library;
    juce::Viewport libraryView;
    juce::OwnedArray<juce::TextButton> newButtons;
    int framesSinceDownloadsCheck = 0;
    // Singing
    stage::RoundButton playButton { stage::RoundButton::Kind::play }, recordButton { stage::RoundButton::Kind::record };
    juce::TextButton exportButton { "Export" }, matchButton { "Sound like the record" };
    juce::TextButton searchLyricsButton { "Find lyrics" }, pasteLyricsButton { "Paste lyrics" }, earlierButton { "Earlier" }, laterButton { "Later" },
                     scriptButton { "English letters" };
    juce::ToggleButton hearYourself { "Hear yourself" };
    juce::ComboBox inputDevice, micBox, outputDevice;
    juce::Slider position { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox },
                 guide { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox },
                 music { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label timeLabel, lengthLabel, guideLabel, musicLabel;
    std::unique_ptr<LyricsView> lyricsView;
    TakesPanel takesPanel;
    double recordStartedAt = 0.0;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<stage::Sheet> sheet;
    std::unique_ptr<EffectsSheet> effectsSheet;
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
    void activeWindowStatusChanged() override;
    /** The close button: Main decides whether that quits or just closes Karaoke. */
    std::function<void()> onClose;

private:
    juce::StringArray getMenuBarNames() override { return { "Karaoke" }; }
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    void menuItemSelected (int, int) override {}

    AppContext& app;
    KaraokeView* content;
};
}
