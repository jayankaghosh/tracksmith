// Renders the main window off-screen to a PNG, for checking the interface without
// launching (or disturbing) the app. Usage: TracksmithSnapshot <song.tracksmith> <out.png> [width height]
// Also: --start <out.png> (the start screen), and --karaoke <karaoke song folder, or -> <out.png> [seconds]
// (karaoke mode on that song, at that moment, after its lyrics have been looked up), and
// --video <video project folder, a video file, or -> <out.png> [song|-] [seconds] [portrait] (the Video window;
// a video file is imported into a scratch library first, with the song if given). After those, "small": the window
// at its smallest size; "new": New Video after loading, back to the empty window).

#include <JuceHeader.h>
#include "core/EngineSetup.h"
#include "ui/MainWindow.h"
#include "ui/StartScreen.h"
#include "ui/KaraokeView.h"
#include "ui/VideoView.h"
#include "ui/LyricsFinder.h"
#include "ui/SetupWindow.h"
#include "ui/Sheet.h"
#include "karaoke/Takes.h"
#include "ui/ExportDialog.h"
#include "ui/Theme.h"
#include "DemoSong.h"

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::cerr << "usage: TracksmithSnapshot <song.tracksmith | --demo> <out.png> [width height]" << std::endl;
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI init;
    ts::Theme theme;
    juce::LookAndFeel::setDefaultLookAndFeel (&theme);

    auto settingsDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tracksmith-snapshot");
    settingsDir.createDirectory();

    juce::ApplicationProperties properties;
    juce::PropertiesFile::Options options;
    options.applicationName = "TracksmithSnapshot";
    options.filenameSuffix = "settings";
    options.osxLibrarySubFolder = "Application Support";
    properties.setStorageParameters (options);
    auto engine = ts::createEngine ("TracksmithSnapshot", false); // never the real interface (microphone permission)
    auto write = [] (juce::Component& c, const juce::File& out)
    {
        auto image = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
        out.deleteFile();
        juce::FileOutputStream stream (out);
        juce::PNGImageFormat().writeImageToStream (image, stream);
        std::cout << "wrote " << out.getFullPathName() << std::endl;
    };

    // --finder <out.png> <query>: the Find lyrics panel with real search results; --setup <out.png>: Setup.
    if (juce::String (argv[1]) == "--finder" || juce::String (argv[1]) == "--setup")
    {
        std::unique_ptr<juce::Component> panel;

        if (juce::String (argv[1]) == "--setup")
        {
            panel = std::make_unique<ts::SetupPanel>();
            for (int i = 0; i < 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }
        else
        {
            auto finder = std::make_unique<ts::LyricsFinder> (argc > 3 ? argv[3] : "", true);
            finder->setResults (ts::searchLyricsOnline (argc > 3 ? argv[3] : ""), {});
            panel = std::move (finder);
        }

        write (*panel, juce::File (argv[2]));
        panel = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return 0;
    }

    // --sheet <out.png> link|paste: a question over a stage backdrop.
    if (juce::String (argv[1]) == "--sheet" && argc > 3)
    {
        struct Backdrop : juce::Component { void paint (juce::Graphics& g) override { ts::stage::paintBackdrop (g, getLocalBounds()); } } back;
        back.setSize (980, 680);
        auto paste = juce::String (argv[3]) == "paste";
        ts::stage::Sheet sheet ("link", paste ? "Paste lyrics" : "Sing a song from a link",
                                paste ? "One line per sung line. Tracksmith times them to the singing."
                                      : "Paste the link to the song. Its audio is downloaded, then the vocals are taken out.",
                                paste ? "Use these" : "Get song", paste ? "check" : "download");
        sheet.addEditor (paste ? "Wise men say\nOnly fools rush in" : "", "https://youtu.be/...", paste);
        back.addAndMakeVisible (sheet);
        write (back, juce::File (argv[2]));
        back.removeAllChildren();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return 0;
    }

    if (juce::String (argv[1]) == "--start")
    {
        ts::StartScreen screen;
        write (screen, juce::File (argv[2]));
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return 0;
    }

    // --add-take <karaoke song folder> <audio file> <start seconds> <name>: a take, for pictures with several singers.
    if (juce::String (argv[1]) == "--add-take" && argc > 5)
    {
        {
            ts::ProjectFolder f;
            if (ts::ProjectFolder::open (juce::File (argv[2]), f).failed()) return 1;
            auto s = ts::Session::open (*engine, f);
            auto take = s != nullptr ? ts::startNewTake (*s) : -1;
            if (take < 0) return 1;
            s->importAudio (take, juce::File (argv[3]), tracktion::TimePosition::fromSeconds (juce::String (argv[4]).getDoubleValue()));
            ts::renameTake (*s, take, argv[5]);
            s->save();
        }

        engine = nullptr;
        return 0;
    }

    if (juce::String (argv[1]) == "--video" && argc > 3)
    {
        {
            ts::AppContext app (*engine, properties);
            ts::VideoView view (app, settingsDir.getChildFile ("Video"));
            view.setSize (1440, 900);
            auto arg = [&] (int i) { return argc > i ? juce::String (argv[i]) : juce::String(); };
            auto input = juce::File::getCurrentWorkingDirectory().getChildFile (arg (2));
            auto wait = [] (int ms) { for (int i = 0; i < ms / 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20); };

            if (input.isDirectory())
                view.open (input);
            else if (input.existsAsFile())
                view.importVideo (input, arg (4).isNotEmpty() && arg (4) != "-" ? juce::File::getCurrentWorkingDirectory().getChildFile (arg (4)) : juce::File());

            // The preview copy, the song lined up and the faces found, then the moment to show.
            for (int i = 0; i < 6000 && view.videoController().busy(); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

            // "portrait": the crop that follows the face, zoomed to 1.4x, with a look moved off its preset.
            if (arg (6) == "portrait" && view.videoController().isOpen())
            {
                auto& c = view.videoController();
                c.setOrientation (ts::Orientation::portrait);
                c.setFraming (0.4f);
                auto look = c.project().look;
                look.shadows = 0.25f;
                look.warmth = -0.2f;
                c.setLook (look);
            }

            wait (1500);   // the timeline's pictures, one at a time

            // Without an audio device the transport slips back to 0 soon after a seek: show the moment at once.
            if (view.videoController().isOpen())
                view.seek (arg (5).isNotEmpty() ? arg (5).getDoubleValue() : view.videoController().project().info.duration * 0.4);

            wait (100);

            if (arg (7) == "small")
                view.setSize (1040, 680);

            if (arg (7) == "new")
            {
                view.newVideo();
                wait (200);
            }

            write (view, juce::File::getCurrentWorkingDirectory().getChildFile (arg (3)));
        }

        engine = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return 0;
    }

    if (juce::String (argv[1]) == "--karaoke" && argc > 3)
    {
        {
            ts::AppContext app (*engine, properties);
            properties.getUserSettings()->setValue ("lyricsInEnglishLetters", argc > 5 && juce::String (argv[5]) == "english");
            ts::KaraokeView view (app);
            view.setSize (1100, 720);
            if (juce::String (argv[2]) != "-")   // "-": the empty screen, before a song is chosen
                view.openSong (juce::File (argv[2]));

            // A song file is prepared first (vocals out, then lyrics): wait for that, then for the lyrics.
            // "early" as the moment: capture while a song file is still being prepared.
            auto early = argc > 4 && juce::String (argv[4]) == "early";
            auto waitSeconds = early ? 2 : juce::File (argv[2]).existsAsFile() ? 240 : 8;
            for (int i = 0; i < waitSeconds * 50; ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

            if (argc > 4 && ! early)
                view.setPosition (juce::String (argv[4]).getDoubleValue());

            if (argc > 5 && juce::String (argv[5]) == "effects")
                view.openVoiceEffects();

            for (int i = 0; i < 50; ++i)   // a second for the screen to catch up with the new position
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

            write (view, juce::File (argv[3]));
        }

        engine = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        return 0;
    }

    auto demo = juce::String (argv[1]) == "--demo";
    auto song = demo ? ts::buildDemoSong (*engine, settingsDir.getChildFile ("songs")) : juce::File (argv[1]);
    properties.getUserSettings()->setValue ("lastSong", song.getFullPathName());
    int width = argc > 4 ? juce::String (argv[3]).getIntValue() : 1280;
    int height = argc > 4 ? juce::String (argv[4]).getIntValue() : 800;

    {
        ts::AppContext app (*engine, properties);
        auto content = std::make_unique<ts::MainComponent> (app);
        content->setSize (width, height);
        content->openStartupSong();

        if (demo && content->currentSession() != nullptr)
            content->currentSession()->setPosition (tracktion::TimePosition::fromSeconds (9.35 * 4.0 * 60.0 / 118.0));

        if (auto fx = juce::SystemStats::getEnvironmentVariable ("TRACKSMITH_SNAPSHOT_EFFECTS", {}); fx.isNotEmpty())
            content->showEffectsFor (fx.getIntValue());

        if (juce::SystemStats::getEnvironmentVariable ("TRACKSMITH_SNAPSHOT_DRUMS", {}).isNotEmpty())
        {
            content->showEffectsFor (0);
            content->showDrumEditor();
        }

        // An off-screen window only paints when captured, and waveforms are built on first paint:
        // capture once to start them, then wait for them to finish.
        for (int pass = 0; pass < 2; ++pass)
        {
            for (int i = 0; i < (demo ? 100 : 30); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

            if (pass == 0)
                content->createComponentSnapshot (content->getLocalBounds(), true, 1.0f);
        }

        juce::Component* shot = content.get();
        std::unique_ptr<ts::ExportDialog> exportDialog;

        if (juce::SystemStats::getEnvironmentVariable ("TRACKSMITH_SNAPSHOT_EXPORT", {}).isNotEmpty() && content->currentSession() != nullptr)
        {
            exportDialog = std::make_unique<ts::ExportDialog> (*content->currentSession());
            shot = exportDialog.get();
        }

        auto image = shot->createComponentSnapshot (shot->getLocalBounds(), true, 2.0f);
        juce::File out (argv[2]);
        out.deleteFile();
        juce::FileOutputStream stream (out);
        juce::PNGImageFormat().writeImageToStream (image, stream);
        std::cout << "wrote " << out.getFullPathName() << std::endl;
    }

    engine = nullptr;
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    return 0;
}
