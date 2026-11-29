#import <AVFoundation/AVFoundation.h>
#include "Permissions.h"
#include <JuceHeader.h>

namespace ts
{
bool hasMicrophonePermission()
{
    return [AVCaptureDevice authorizationStatusForMediaType: AVMediaTypeAudio] == AVAuthorizationStatusAuthorized;
}

void requestMicrophonePermission (std::function<void (bool)> callback)
{
    [AVCaptureDevice requestAccessForMediaType: AVMediaTypeAudio
                             completionHandler: ^(BOOL granted)
    {
        juce::MessageManager::callAsync ([callback, granted] { if (callback) callback (granted); });
    }];
}

juce::String microphoneAccessAdvice()
{
    return "Turn Tracksmith on in System Settings > Privacy & Security > Microphone.";
}

void openMicrophoneSettings()
{
    juce::URL ("x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone").launchInDefaultBrowser();
}
}
