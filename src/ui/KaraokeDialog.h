#pragma once

#include "Widgets.h"
#include "karaoke/VocalSeparator.h"

namespace ts
{
/** Separates a song into backing and vocals on a background thread, with progress and Cancel,
    after downloading it first when it's given as a link. When it ends it calls onFinished on the
    message thread. Closing the window returns at once: the worker stops at the next chance and
    removes its own files. */
class KaraokeDialog : public juce::Component,
                      private juce::Timer
{
public:
    /** A song file; backing and vocals go in audioDir. */
    KaraokeDialog (juce::File song, juce::File audioDir);
    /** A song link (recogniseLink knows it): downloaded into downloadFolder first. */
    KaraokeDialog (juce::String link, juce::File downloadFolder, juce::File audioDir);
    ~KaraokeDialog() override;

    /** The result, the song (as downloaded, for a link) and the two files made from it. */
    std::function<void (const SeparationResult&, const juce::File& song, const juce::File& backing, const juce::File& vocals)> onFinished;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct State
    {
        std::atomic<float> fraction { 0.0f };
        std::atomic<bool> cancelled { false }, done { false };
        std::atomic<int> stage { 0 };   // -1 downloading, 0 loading the model, 1 separating
        SeparationResult result;
        juce::File song, backing, vocals;   // read only once done
    };

    void start (juce::String link, juce::File downloadFolder, juce::File song, juce::File audioDir);
    void timerCallback() override;

    juce::String title;
    std::shared_ptr<State> state = std::make_shared<State>();
    juce::TextButton cancelButton { "Cancel" };
    double progress = 0.0;
    juce::ProgressBar bar { progress };
};
}
