#include "LinuxAudio.h"

#include <grp.h>
#include <sys/resource.h>
#include <unistd.h>

namespace ts
{
void requestLowPipeWireLatency()
{
    ::setenv ("PIPEWIRE_LATENCY", "128/48000", 0);
}

void preferJackOnce (juce::AudioDeviceManager& dm, juce::PropertySet& settings)
{
    if (settings.getBoolValue ("jackPreferred"))
        return;

    for (auto* type : dm.getAvailableDeviceTypes())
    {
        if (type->getTypeName() != "JACK")
            continue;

        type->scanForDevices();

        // JACK lists devices only while its server runs; without one, ALSA stays and this is tried again next launch.
        if (type->getDeviceNames().isEmpty())
            return;

        if (dm.getCurrentAudioDeviceType() != "JACK")
            dm.setCurrentAudioDeviceType ("JACK", true);

        settings.setValue ("jackPreferred", true);
        return;
    }
}

juce::String realtimeAudioProblem (bool inAudioGroup, bool realtimeAllowed)
{
    if (realtimeAllowed)
        return {};

    if (! inAudioGroup)
        return "Audio can't run in real time, so low-latency recording may crackle. Run: sudo usermod -aG audio $USER, then log out and in.";

    return "The audio group has no real-time rights yet. Run: sudo dpkg-reconfigure -p high jackd2 (say Yes), then log out and in.";
}

juce::String realtimeAudioProblem()
{
    bool inAudioGroup = false;

    if (auto* audio = ::getgrnam ("audio"))
    {
        std::vector<gid_t> groups ((size_t) juce::jmax (1, ::getgroups (0, nullptr)));
        auto count = ::getgroups ((int) groups.size(), groups.data());

        for (int i = 0; i < count; ++i)
            inAudioGroup = inAudioGroup || groups[(size_t) i] == audio->gr_gid;
    }

    rlimit rt {};
    auto realtimeAllowed = ::geteuid() == 0 || (::getrlimit (RLIMIT_RTPRIO, &rt) == 0 && rt.rlim_cur > 0);
    return realtimeAudioProblem (inAudioGroup, realtimeAllowed);
}
}
