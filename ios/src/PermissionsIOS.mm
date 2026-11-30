#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>
#include "core/Permissions.h"
#include <JuceHeader.h>

namespace ts
{
bool hasMicrophonePermission()
{
    if (@available (iOS 17.0, *))
        return [AVAudioApplication sharedInstance].recordPermission == AVAudioApplicationRecordPermissionGranted;

    return [AVAudioSession sharedInstance].recordPermission == AVAudioSessionRecordPermissionGranted;
}

void requestMicrophonePermission (std::function<void (bool)> callback)
{
    auto done = [callback] (BOOL granted)
    {
        juce::MessageManager::callAsync ([callback, granted] { if (callback) callback (granted == YES); });
    };

    if (@available (iOS 17.0, *))
        [AVAudioApplication requestRecordPermissionWithCompletionHandler: ^(BOOL granted) { done (granted); }];
    else
        [[AVAudioSession sharedInstance] requestRecordPermission: ^(BOOL granted) { done (granted); }];
}
}

namespace ts
{
juce::String microphoneAccessAdvice()
{
    return "Allow the microphone for Tracksmith in Settings > Privacy & Security > Microphone.";
}

void openMicrophoneSettings()
{
    [[UIApplication sharedApplication] openURL: [NSURL URLWithString: UIApplicationOpenSettingsURLString] options: @{} completionHandler: nil];
}
}
