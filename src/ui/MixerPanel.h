#pragma once

#include "Widgets.h"
#include "core/Session.h"

namespace ts
{
/** Bottom mixer: one strip per track (pan, fader with dB scale, stereo meter, arm) and the master. */
class MixerPanel : public juce::Component,
                   private juce::Timer
{
public:
    explicit MixerPanel (Session&);
    ~MixerPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int height = 228;

private:
    class Strip;

    void timerCallback() override;
    void rebuild();

    Session& session;
    juce::OwnedArray<Strip> strips, returns;
    std::unique_ptr<Strip> master;
    juce::Viewport viewport;
    juce::Component stripHolder;
};
}
