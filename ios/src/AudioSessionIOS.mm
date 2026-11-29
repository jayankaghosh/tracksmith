#import <AVFoundation/AVFoundation.h>
#include "AudioSessionIOS.h"

namespace
{
    juce::String toJuce (NSString* s)          { return juce::String::fromUTF8 (s != nil ? [s UTF8String] : ""); }
}

namespace ts::ios
{
namespace
{
    bool isBluetooth (AVAudioSessionPort port)
    {
        return [port isEqualToString: AVAudioSessionPortBluetoothA2DP]
            || [port isEqualToString: AVAudioSessionPortBluetoothHFP]
            || [port isEqualToString: AVAudioSessionPortBluetoothLE];
    }

    /** Hands-free Bluetooth is telephone sound (8-16 kHz). With the built-in mic preferred, iOS sends
        the output to the headphones' music profile (A2DP) instead: full quality, more delay. */
    void avoidHandsFreeMic()
    {
        auto* session = [AVAudioSession sharedInstance];

        for (AVAudioSessionPortDescription* in in session.currentRoute.inputs)
        {
            if (! [in.portType isEqualToString: AVAudioSessionPortBluetoothHFP])
                continue;

            for (AVAudioSessionPortDescription* available in session.availableInputs)
                if ([available.portType isEqualToString: AVAudioSessionPortBuiltInMic])
                    [session setPreferredInput: available error: nil];
        }
    }
}

struct AudioSession::Impl
{
    AudioSession& owner;
    std::vector<id> tokens;

    explicit Impl (AudioSession& o) : owner (o)
    {
        auto* centre = [NSNotificationCenter defaultCenter];
        auto* queue = [NSOperationQueue mainQueue];
        auto* session = [AVAudioSession sharedInstance];

        tokens.push_back ([centre addObserverForName: AVAudioSessionInterruptionNotification object: session queue: queue
                                          usingBlock: ^(NSNotification* n)
        {
            auto type = (AVAudioSessionInterruptionType) [n.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue];

            if (owner.onInterruption)
                owner.onInterruption (type == AVAudioSessionInterruptionTypeBegan);
        }]);

        tokens.push_back ([centre addObserverForName: AVAudioSessionRouteChangeNotification object: session queue: queue
                                          usingBlock: ^(NSNotification*)
        {
            avoidHandsFreeMic();

            // JUCE reopens the audio unit on a route change; report once things have settled.
            juce::Timer::callAfterDelay (300, [this]
            {
                owner.applyRecordingSettings();

                if (owner.onRouteChanged)
                    owner.onRouteChanged (owner.currentRoute());
            });
        }]);

        tokens.push_back ([centre addObserverForName: AVAudioSessionMediaServicesWereResetNotification object: session queue: queue
                                          usingBlock: ^(NSNotification*)
        {
            if (owner.onMediaServicesReset)
                owner.onMediaServicesReset();
        }]);
    }

    ~Impl()
    {
        for (auto t : tokens)
            [[NSNotificationCenter defaultCenter] removeObserver: t];
    }
};

AudioSession::AudioSession() : impl (std::make_unique<Impl> (*this)) {}
AudioSession::~AudioSession() = default;

void AudioSession::applyRecordingSettings()
{
    auto* session = [AVAudioSession sharedInstance];
    // With headphones, measurement mode turns off the processing iOS adds to the mic (gain control,
    // EQ): the voice as it is, by the shortest path. On the speaker it would also make the music very quiet.
    [session setMode: currentRoute().headphones ? AVAudioSessionModeMeasurement : AVAudioSessionModeDefault error: nil];
    [session setPreferredIOBufferDuration: 128.0 / 48000.0 error: nil];
    avoidHandsFreeMic();
}

Route AudioSession::currentRoute() const
{
    auto* session = [AVAudioSession sharedInstance];
    Route r;

    for (AVAudioSessionPortDescription* out in session.currentRoute.outputs)
    {
        r.outputName = toJuce (out.portName);
        r.bluetooth = r.bluetooth || isBluetooth (out.portType);
        r.builtInSpeaker = r.builtInSpeaker || [out.portType isEqualToString: AVAudioSessionPortBuiltInSpeaker];
        r.headphones = r.headphones || isBluetooth (out.portType)
                    || [out.portType isEqualToString: AVAudioSessionPortHeadphones]
                    || [out.portType isEqualToString: AVAudioSessionPortUSBAudio];
    }

    for (AVAudioSessionPortDescription* in in session.currentRoute.inputs)
        r.inputName = toJuce (in.portName);

    r.outputLatencyMs = session.outputLatency * 1000.0;
    r.inputLatencyMs = session.inputLatency * 1000.0;
    r.bufferMs = session.IOBufferDuration * 1000.0;
    r.sampleRate = session.sampleRate;
    return r;
}
}
