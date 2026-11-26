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
    std::function<void (bool)> onHearYourselfChanged;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int height = 52;

private:
    void timerCallback() override;

    Session& session;
    IconButton toStart { "Return to start (Home)", icons::toStart() },
               stopButton { "Stop", icons::stop() },
               playButton { "Play / pause (Space)", icons::play(), IconButton::Style::primary },
               recordButton { "Record on armed tracks (R)", icons::record(), IconButton::Style::record },
               settingsButton { "Audio settings", icons::gear() };
    PillToggle hearYourself { "Hear yourself", icons::headphones() };

    juce::Rectangle<int> brandArea, transportGroup, lcdArea, tempoArea, timeSigArea, statusArea, cpuArea;
    juce::String bars, clock, tempo, timeSig, songName, songInfo, deviceText;
    float cpu = 0.0f;
    bool unsaved = false;
};
}
