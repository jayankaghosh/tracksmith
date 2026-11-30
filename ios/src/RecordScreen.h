#pragma once

#include "MobileContext.h"
#include "MobileLook.h"
#include "core/ProjectFolder.h"
#include "RoutePickerIOS.h"

namespace ts::ios
{
/** Simple recording: a few tracks, a backing from Files or the music library, record over it, the built-in
    effects on any track, and share the mix. The desktop's arranger stays on the desktop: a phone screen is for
    capturing ideas and takes, not editing them clip by clip. */
class RecordScreen : public juce::Component,
                     private juce::Timer
{
public:
    explicit RecordScreen (MobileContext&);
    ~RecordScreen() override;

    Session* song() const { return session.get(); }
    void keepEverythingSafe (bool stopRecording);
    void routeChanged (const Route&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class SongList;
    class TrackRow;

    void timerCallback() override;
    void refreshSongs();
    void newSong();
    void openSong (const juce::File&);
    void closeSong();
    void rebuildTracks();
    void addTrack();
    void addBacking (bool fromLibrary);
    void showMenu();
    void exportMix();
    void setHearYourself (bool);
    void say (const juce::String& s) { if (context.toast) context.toast (s); }

    MobileContext& context;
    std::unique_ptr<Session> session;
    ProjectFolder folder;
    Route route;

    juce::TextButton newButton { "New song" };
    std::unique_ptr<SongList> songs;
    juce::Viewport songsView;

    juce::TextButton back { juce::String::fromUTF8 ("\xe2\x80\xb9 Songs") }, more { juce::String::fromUTF8 ("\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2") },
                     addTrackButton { "+ Track" }, toStart { "|<" }, share { "Share" };
    RoundButton play { RoundButton::Kind::play }, rec { RoundButton::Kind::record };
    RoutePicker output;
    juce::ToggleButton hear { "Hear yourself" }, click { "Click" };
    juce::Slider position { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Viewport tracksView;
    juce::Component trackList;
    juce::OwnedArray<TrackRow> rows;
    double recordStartedAt = 0.0;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
}
