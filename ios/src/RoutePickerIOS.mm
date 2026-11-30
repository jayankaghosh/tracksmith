#import <AVKit/AVKit.h>
#include "RoutePickerIOS.h"
#include "ui/Theme.h"

namespace ts::ios
{
namespace
{
    UIColor* toUI (juce::Colour c)
    {
        return [UIColor colorWithRed: c.getFloatRed() green: c.getFloatGreen() blue: c.getFloatBlue() alpha: c.getFloatAlpha()];
    }
}

RoutePicker::RoutePicker()
{
    auto* picker = [[AVRoutePickerView alloc] initWithFrame: CGRectMake (0, 0, 44, 44)];
    picker.tintColor = toUI (colours::text);
    picker.activeTintColor = toUI (colours::accent);
    picker.prioritizesVideoDevices = NO;
    setView (picker);
    [picker release];   // the component keeps its own reference
}

RoutePicker::~RoutePicker()
{
    setView (nullptr);
}
}
