#pragma once

#include <JuceHeader.h>

namespace ts::ios
{
/** iOS's own output picker (AirPods, Bluetooth speakers, AirPlay, the iPhone): the system's button,
    which opens the system's list. */
class RoutePicker : public juce::UIViewComponent
{
public:
    RoutePicker();
    ~RoutePicker() override;
};
}
