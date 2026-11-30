#pragma once

#include "MobileContext.h"
#include "MobileLook.h"
#include "PickersIOS.h"
#include "RoutePickerIOS.h"
#include "core/ProjectFolder.h"
#include "karaoke/Lyrics.h"
#include "karaoke/KaraokeLibrary.h"

namespace ts::ios
{
/** Karaoke on the phone: pick a song (Files or the music library), the vocals come out on the phone, the
    lyrics scroll big in time, you sing with headphones and record takes, make your voice sound like the
    record, and share an MP3. */
class KaraokeScreen : public juce::Component,
                      private juce::Timer
{
public:
    explicit KaraokeScreen (MobileContext&);
    ~KaraokeScreen() override;

    Session* song() const { return session.get(); }

    /** The app is going to the background, or the audio was taken (a call): the take so far is kept and saved. */
    void keepEverythingSafe (bool stopRecording);
    void routeChanged (const Route&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class LyricsView;
    class LibraryList;
    class VoicesSheet;

    void timerCallback() override;
    void refreshHome();
    void open (const PickedSong&);
    void openPrepared (const ProjectFolder&, bool setUp);
    void closeSong();
    void findLyrics();
    void listenForLyrics();
    void transcribe();
    void setLyrics (std::vector<LyricLine>, const juce::String& note);
    void shiftLyrics (double seconds);
    void togglePlay();
    void record();
    void makeLiveTake();
    void setHearYourself (bool);
    void showMenu();
    void showVoices();
    void exportSong();
    void matchToRecord (int track);
    void setGuideLevel (double percent);
    void say (const juce::String& s) { if (context.toast) context.toast (s); }

    MobileContext& context;
    std::unique_ptr<Session> session;
    ProjectFolder folder;
    juce::String songName, searchQuery;
    juce::File backingFile, vocalsFile;
    int vocalTrack = -1, guideTrack = -1, backingTrack = -1;
    std::vector<LyricLine> lyrics, shownLyrics;
    bool englishLetters = true;
    juce::String lyricsNote;
    Route route;

    enum class Stage { home, preparing, singing } stage = Stage::home;
    std::shared_ptr<Job> preparing, lyricsJob, matching;
    juce::String prepareText;

    // Home
    juce::TextButton fromFiles { "Song from Files" }, fromMusic { "From your Music library" };
    std::unique_ptr<LibraryList> library;
    juce::Viewport libraryView;
    // Preparing
    ProgressRing ring;
    juce::TextButton cancel { "Cancel" };
    // Singing
    juce::TextButton back { juce::String::fromUTF8 ("\xe2\x80\xb9 Songs") }, more { juce::String::fromUTF8 ("\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2") },
                     voices { "Voices" }, share { "Share" }, letters { "Aa" };
    RoundButton play { RoundButton::Kind::play }, rec { RoundButton::Kind::record };
    RoutePicker output;
    juce::Slider position { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::ToggleButton hear { "Hear yourself" };
    std::unique_ptr<LyricsView> lyricsView;
    float inputPeak = 0.0f;
    bool wasRecording = false;
    double recordStartedAt = 0.0;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
}
