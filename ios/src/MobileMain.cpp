#include <JuceHeader.h>
#include "core/EngineSetup.h"

namespace ts::ios
{
class MobileApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Tracksmith"; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }

    void initialise (const juce::String&) override
    {
        engine = createEngine ("Tracksmith");
        window = std::make_unique<juce::DocumentWindow> ("Tracksmith", juce::Colours::black, 0);
        window->setUsingNativeTitleBar (true);
        window->setFullScreen (true);
        window->setVisible (true);
    }

    void shutdown() override { window = nullptr; engine = nullptr; }

private:
    std::unique_ptr<te::Engine> engine;
    std::unique_ptr<juce::DocumentWindow> window;
};
}

START_JUCE_APPLICATION (ts::ios::MobileApp)
