#include "MainComponent.h"

namespace ts::mobile
{
class Application : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Tracksmith"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        removeUnfinishedSongs();
        window = std::make_unique<Window>();
    }

    void shutdown() override        { window = nullptr; }
    void suspended() override       { if (window != nullptr) window->main->suspend(); }
    void resumed() override         { if (window != nullptr) window->main->resume(); }
    void systemRequestedQuit() override { quit(); }

    bool backButtonPressed() override
    {
        return window != nullptr && window->main->back();
    }

private:
    struct Window : juce::DocumentWindow
    {
        Window() : juce::DocumentWindow ("Tracksmith", colours::base, 0)
        {
            main = new MainComponent();
            setContentOwned (main, false);
            setUsingNativeTitleBar (true);
            setFullScreen (true);
            setVisible (true);
        }

        MainComponent* main = nullptr;
    };

    std::unique_ptr<Window> window;
};
}

START_JUCE_APPLICATION (ts::mobile::Application)
