#pragma once

#include "App.h"

namespace ts::mobile
{
/** The whole app: one screen at a time (home or a song), a sheet over it, and the progress ring
    over everything while a job runs. */
class MainComponent : public juce::Component, public Host
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Android's back button. False when there's nothing left to go back from. */
    bool back();
    void suspend();
    void resume();

    // Host
    AudioEngine& engine() override      { return engine_; }
    Song& song() override;
    void songChanged (bool reload) override;
    juce::String finishTake() override;
    void showHome() override;
    void openSong (const juce::File&) override;
    void newKaraoke() override;
    void newStudio() override;
    void runJob (const juce::String&, Job::Work, std::function<void (const juce::String&)>) override;
    void showSheet (const juce::String&, std::unique_ptr<juce::Component>, float share) override;
    void closeSheet() override;
    void toast (const juce::String& text) override { toaster.show (text); }
    void withMic (std::function<void()>) override;

private:
    class Working;

    void setScreen (std::unique_ptr<juce::Component>);

    MobileLook look;
    AudioEngine engine_;
    std::optional<Song> current;
    std::unique_ptr<juce::Component> screen;
    std::unique_ptr<Sheet> sheet;
    std::unique_ptr<Working> working;
    std::unique_ptr<juce::FileChooser> chooser;
    Toast toaster;
};
}
