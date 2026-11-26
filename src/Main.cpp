#include <JuceHeader.h>
#include "core/EngineSetup.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

namespace ts
{
class TracksmithApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Tracksmith"; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "Tracksmith";
        options.filenameSuffix = "settings";
        options.folderName = "Tracksmith";
        options.osxLibrarySubFolder = "Application Support";
        properties.setStorageParameters (options);

        juce::LookAndFeel::setDefaultLookAndFeel (&theme);
        engine = createEngine ("Tracksmith");
        window = std::make_unique<MainWindow> (*engine, properties);
    }

    void shutdown() override
    {
        if (window != nullptr)
            window->content().saveSong (true);

        window = nullptr;
        engine = nullptr;
        properties.closeFiles();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override { quit(); }

private:
    Theme theme;
    juce::ApplicationProperties properties;
    std::unique_ptr<te::Engine> engine;
    std::unique_ptr<MainWindow> window;
};
}

START_JUCE_APPLICATION (ts::TracksmithApplication)
