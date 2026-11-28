// Renders the main window off-screen to a PNG, for checking the interface without
// launching (or disturbing) the app. Usage: TracksmithSnapshot <song.tracksmith> <out.png> [width height]

#include <JuceHeader.h>
#include "core/EngineSetup.h"
#include "ui/MainWindow.h"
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
