#pragma once

#include "Widgets.h"
#include "karaoke/VocalSeparator.h"

namespace ts
{
/** Separates a song into backing and vocals on a background thread, with progress and Cancel.
    When it ends it calls onFinished on the message thread with the two files (or an error). */
class KaraokeDialog : public juce::Component,
                      private juce::Timer
{
public:
    KaraokeDialog (juce::File song, juce::File workFolder);
    ~KaraokeDialog() override;

    std::function<void (const SeparationResult&, const juce::File& backing, const juce::File& vocals)> onFinished;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    juce::File song, backing, vocals;
    juce::TextButton cancelButton { "Cancel" };
    double progress = 0.0;
    juce::ProgressBar bar { progress };
    std::atomic<float> fraction { 0.0f };
    std::atomic<bool> cancelled { false }, done { false };
    std::atomic<int> stage { 0 };   // 0 loading the model, 1 separating
    SeparationResult result;
    std::thread worker;
};
}
