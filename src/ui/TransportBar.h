#pragma once

#include "core/Session.h"

namespace ts
{
/** Play, stop, record, position readout and the audio settings button. */
class TransportBar : public juce::Component,
                     private juce::Timer
{
public:
    explicit TransportBar (Session&);

    std::function<void()> onRecordPressed, onSettingsPressed;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int height = 52;

private:
    void timerCallback() override;

    Session& session;
    juce::TextButton toStartButton { "|<" }, playButton { "Play" }, stopButton { "Stop" },
                     recordButton { "Rec" }, settingsButton { "Audio Settings" };
    juce::Label barsLabel, clockLabel, tempoLabel, songLabel;
};
}
