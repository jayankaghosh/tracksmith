#pragma once

#include "Widgets.h"
#include "karaoke/VocalSeparator.h"

namespace ts
{
/** Separates a song into backing and vocals on a background thread, with progress and Cancel.
    When it ends it calls onFinished on the message thread with the result. Closing the window
    returns at once: the worker stops at the next chance and removes its own files. */
class KaraokeDialog : public juce::Component,
                      private juce::Timer
{
public:
    KaraokeDialog (juce::File song, juce::File backingOut, juce::File vocalsOut);
    ~KaraokeDialog() override;

    std::function<void (const SeparationResult&)> onFinished;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct State
    {
        std::atomic<float> fraction { 0.0f };
        std::atomic<bool> cancelled { false }, done { false };
        std::atomic<int> stage { 0 };   // 0 loading the model, 1 separating
        SeparationResult result;
    };

    void timerCallback() override;

    juce::File song;
    std::shared_ptr<State> state = std::make_shared<State>();
    juce::TextButton cancelButton { "Cancel" };
    double progress = 0.0;
    juce::ProgressBar bar { progress };
};
}
