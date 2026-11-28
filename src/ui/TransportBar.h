#pragma once

#include "Widgets.h"
#include "core/Session.h"

namespace ts
{
/** Top bar: logo and song, transport, position display, tempo, device status, CPU, settings. */
class TransportBar : public juce::Component,
                     public juce::SettableTooltipClient,
                     private juce::Timer
{
public:
    explicit TransportBar (Session&);

    std::function<void()> onRecordPressed, onSettingsPressed;
    /** The song name was clicked (to rename it). */
    std::function<void()> onSongNamePressed;
    std::function<void (bool)> onHearYourselfChanged;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr int height = 56;

private:
    void timerCallback() override;

    Session& session;
    IconButton toStart { "Return to start (Home)", icons::toStart() },
               stopButton { "Stop", icons::stop() },
               playButton { "Play / pause (Space)", icons::play(), IconButton::Style::primary },
               recordButton { "Record on armed tracks (R)", icons::record(), IconButton::Style::record },
               settingsButton { "Audio settings", icons::gear() },
               loopButton { "Loop (L). Drag across the ruler to set the loop.", icons::loop() },
               punchButton { "Punch in/out (P): record only inside the loop region", icons::punch() };
    PillToggle hearYourself { "Hear yourself", icons::headphones() };
    PillToggle clickPill { "Click", icons::metronome() };
    juce::TextButton tapButton { "TAP" };
    LevelMeter outputMeter { LevelMeter::Orientation::vertical, 2 };
    juce::Array<double> tapTimes;
    double dragStartBpm = 0.0;
    bool draggingTempo = false;

    juce::String getTooltip() override;
    void showTimeSignatureMenu();
    void showClickMenu();
    void editTempoAsText();

    juce::Rectangle<int> brandArea, transportGroup, displayArea, barCell, clockCell, tempoArea, timeSigArea, statusArea, lufsArea;
    juce::String bars, clock, tempo, timeSig, songName, songInfo, deviceText, deviceName, latencyText;
    float cpu = 0.0f;
    int pausedCount = 0;
    LiveLoudness loudness;
    juce::String lufsTooltip;
    bool unsaved = false, countingIn = false;
};
}
