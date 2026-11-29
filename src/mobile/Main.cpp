#include <JuceHeader.h>
#include "ui/Theme.h"
#include "effects/Registry.h"

class TracksmithMobileApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Tracksmith"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }

    void initialise (const juce::String&) override
    {
        window = std::make_unique<juce::DocumentWindow> ("Tracksmith", ts::colours::base, 0);
        auto* label = new juce::Label ({}, "Tracksmith: " + juce::String ((int) ts::effects::catalogue().size()) + " effects");
        window->setContentOwned (label, false);
        window->setFullScreen (true);
        window->setVisible (true);
    }

    void shutdown() override { window = nullptr; }

private:
    std::unique_ptr<juce::DocumentWindow> window;
};

START_JUCE_APPLICATION (TracksmithMobileApp)
