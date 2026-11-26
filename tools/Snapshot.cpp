// Renders the main window off-screen to a PNG, for checking the interface without
// launching (or disturbing) the app. Usage: TracksmithSnapshot <song.tracksmith> <out.png> [width height]

#include <JuceHeader.h>
#include "core/EngineSetup.h"
#include "ui/MainWindow.h"
#include "ui/ExportDialog.h"
#include "ui/Theme.h"

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::cerr << "usage: TracksmithSnapshot <song.tracksmith> <out.png> [width height]" << std::endl;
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
    properties.getUserSettings()->setValue ("lastSong", juce::File (argv[1]).getFullPathName());

    auto engine = ts::createEngine ("TracksmithSnapshot", false); // never the real interface (microphone permission)
    int width = argc > 4 ? juce::String (argv[3]).getIntValue() : 1280;
    int height = argc > 4 ? juce::String (argv[4]).getIntValue() : 800;

    {
        auto content = std::make_unique<ts::MainComponent> (*engine, properties);
        content->setSize (width, height);
        content->openStartupSong();

        if (juce::SystemStats::getEnvironmentVariable ("TRACKSMITH_SNAPSHOT_EFFECTS", {}).isNotEmpty())
            content->showEffectsFor (0);

        for (int i = 0; i < 30; ++i)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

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
