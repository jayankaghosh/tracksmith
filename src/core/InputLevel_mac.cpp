// CoreAudio's input level control. Kept apart from JUCE's headers.
#include <CoreAudio/CoreAudio.h>
#include <optional>
#include <string>
#include <vector>

namespace ts::coreaudio
{
static AudioObjectID deviceNamed (const std::string& name)
{
    AudioObjectPropertyAddress addr { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    UInt32 size = 0;

    if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &addr, 0, nullptr, &size) != noErr)
        return kAudioObjectUnknown;

    std::vector<AudioObjectID> ids (size / sizeof (AudioObjectID));

    if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &addr, 0, nullptr, &size, ids.data()) != noErr)
        return kAudioObjectUnknown;

    for (auto id : ids)
    {
        AudioObjectPropertyAddress nameAddr { kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        CFStringRef cf = nullptr;
        UInt32 cfSize = sizeof (cf);

        if (AudioObjectGetPropertyData (id, &nameAddr, 0, nullptr, &cfSize, &cf) != noErr || cf == nullptr)
            continue;

        char buffer[512] = {};
        CFStringGetCString (cf, buffer, sizeof (buffer), kCFStringEncodingUTF8);
        CFRelease (cf);

        if (name == buffer)
            return id;
    }

    return kAudioObjectUnknown;
}

/** The main input volume element if there is one, otherwise the per-channel ones. */
static std::vector<AudioObjectPropertyAddress> volumeElements (AudioObjectID id)
{
    std::vector<AudioObjectPropertyAddress> found;

    for (UInt32 element = 0; element <= 8; ++element)
    {
        AudioObjectPropertyAddress addr { kAudioDevicePropertyVolumeScalar, kAudioDevicePropertyScopeInput, element };

        if (AudioObjectHasProperty (id, &addr))
        {
            found.push_back (addr);

            if (element == 0)
                break;
        }
    }

    return found;
}

std::optional<float> inputVolume (const std::string& deviceName)
{
    auto id = deviceNamed (deviceName);

    if (id == kAudioObjectUnknown)
        return std::nullopt;

    float total = 0.0f;
    int count = 0;

    for (auto& addr : volumeElements (id))
    {
        Float32 v = 0.0f;
        UInt32 size = sizeof (v);

        if (AudioObjectGetPropertyData (id, &addr, 0, nullptr, &size, &v) == noErr)
        {
            total += v;
            ++count;
        }
    }

    if (count == 0)
        return std::nullopt;

    return total / (float) count;
}

bool setInputVolume (const std::string& deviceName, float level)
{
    auto id = deviceNamed (deviceName);

    if (id == kAudioObjectUnknown)
        return false;

    Float32 v = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
    bool any = false;

    for (auto& addr : volumeElements (id))
    {
        Boolean settable = false;

        if (AudioObjectIsPropertySettable (id, &addr, &settable) == noErr && settable
             && AudioObjectSetPropertyData (id, &addr, 0, nullptr, sizeof (v), &v) == noErr)
            any = true;
    }

    return any;
}
}
