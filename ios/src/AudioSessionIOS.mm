#import <AVFoundation/AVFoundation.h>
#include "AudioSessionIOS.h"

namespace
{
    juce::String toJuce (NSString* s)          { return juce::String::fromUTF8 (s != nil ? [s UTF8String] : ""); }
    NSString* toNS (const juce::String& s)     { return [NSString stringWithUTF8String: s.toRawUTF8()]; }
}

namespace ts::ios
{
namespace
{
    NSString* const chosenKey = @"tracksmith.microphone";
    const juce::String bluetoothMic = "bluetooth";   // the id for "the Bluetooth headphones' mic", whichever they are

    bool isBluetooth (AVAudioSessionPort port)
    {
        return [port isEqualToString: AVAudioSessionPortBluetoothA2DP]
            || [port isEqualToString: AVAudioSessionPortBluetoothHFP]
            || [port isEqualToString: AVAudioSessionPortBluetoothLE];
    }

    bool isExternalOutput (AVAudioSessionPort port)
    {
        return ! [port isEqualToString: AVAudioSessionPortBuiltInSpeaker]
            && ! [port isEqualToString: AVAudioSessionPortBuiltInReceiver];
    }

    AVAudioSessionCategoryOptions handsFreeOption()
    {
       #if defined (__IPHONE_26_0)
        if (@available (iOS 26.0, *))
            return AVAudioSessionCategoryOptionAllowBluetoothHFP;
       #endif
        JUCE_BEGIN_IGNORE_DEPRECATION_WARNINGS
        return AVAudioSessionCategoryOptionAllowBluetooth;
        JUCE_END_IGNORE_DEPRECATION_WARNINGS
    }

    juce::String chosen()
    {
        return toJuce ([[NSUserDefaults standardUserDefaults] stringForKey: chosenKey]);
    }

    /** The Bluetooth headphones connected for music, if any (their name, for the mic menu). */
    juce::String bluetoothHeadphones()
    {
        auto* session = [AVAudioSession sharedInstance];

        for (AVAudioSessionPortDescription* out in session.currentRoute.outputs)
            if (isBluetooth (out.portType))
                return toJuce (out.portName);

        for (AVAudioSessionPortDescription* in in session.availableInputs)
            if (isBluetooth (in.portType))
                return toJuce (in.portName);

        return {};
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
            // JUCE reopens the audio unit (and sets its own category) on a route change; once that has
            // settled the session is put back, then the screens hear about the new route.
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
    if (isRecording && isRecording())
        return;

    auto* session = [AVAudioSession sharedInstance];
    auto mic = chosen();

    // Music goes to Bluetooth headphones over A2DP (full quality). The hands-free profile is allowed only
    // when its mic is chosen: with it allowed, iOS pairs the headphones with it and sends the music back to
    // the iPhone's speaker as soon as another mic is used.
    AVAudioSessionCategoryOptions options = AVAudioSessionCategoryOptionAllowBluetoothA2DP | AVAudioSessionCategoryOptionAllowAirPlay;

    if (mic == bluetoothMic)
        options |= handsFreeOption();

    bool somethingConnected = false;
    for (AVAudioSessionPortDescription* out in session.currentRoute.outputs)
        somethingConnected = somethingConnected || isExternalOutput (out.portType);

    if (! somethingConnected && bluetoothHeadphones().isEmpty())
        options |= AVAudioSessionCategoryOptionDefaultToSpeaker;   // the loudspeaker, not the earpiece

    // Only when it differs: setting it is itself a route change, which would bring us back here.
    if (! [session.category isEqualToString: AVAudioSessionCategoryPlayAndRecord] || session.categoryOptions != options)
        [session setCategory: AVAudioSessionCategoryPlayAndRecord withOptions: options error: nil];

    // The chosen mic when it is there; otherwise never the hands-free one unless it was chosen.
    AVAudioSessionPortDescription* preferred = nil;

    for (AVAudioSessionPortDescription* in in session.availableInputs)
    {
        if (mic == bluetoothMic ? [in.portType isEqualToString: AVAudioSessionPortBluetoothHFP]
                                : toJuce (in.UID) == mic)
            preferred = in;
    }

    if (preferred == nil && mic != bluetoothMic)
        for (AVAudioSessionPortDescription* in in session.currentRoute.inputs)
            if ([in.portType isEqualToString: AVAudioSessionPortBluetoothHFP])
                for (AVAudioSessionPortDescription* available in session.availableInputs)
                    if ([available.portType isEqualToString: AVAudioSessionPortBuiltInMic])
                        preferred = available;

    auto same = preferred == nil ? session.preferredInput == nil : [session.preferredInput.UID isEqualToString: preferred.UID];

    if (! same && (preferred != nil || mic.isEmpty()))
        [session setPreferredInput: preferred error: nil];   // nil: iOS picks, as with nothing chosen

    // With wired headphones, measurement mode turns off the processing iOS adds to the mic (gain control,
    // EQ): the voice as it is, by the shortest path. On the speaker it would make the music very quiet,
    // and Bluetooth is left in the default mode it is tuned for.
    auto route = currentRoute();
    auto measure = route.headphones && ! route.bluetooth && ! route.bluetoothMic;
    auto* mode = measure ? AVAudioSessionModeMeasurement : AVAudioSessionModeDefault;

    if (! [session.mode isEqualToString: mode])
        [session setMode: mode error: nil];

    [session setPreferredIOBufferDuration: 128.0 / 48000.0 error: nil];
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
    {
        r.inputName = toJuce (in.portName);
        r.bluetoothMic = r.bluetoothMic || [in.portType isEqualToString: AVAudioSessionPortBluetoothHFP];
    }

    r.outputLatencyMs = session.outputLatency * 1000.0;
    r.inputLatencyMs = session.inputLatency * 1000.0;
    r.bufferMs = session.IOBufferDuration * 1000.0;
    r.sampleRate = session.sampleRate;
    return r;
}

std::vector<MicChoice> AudioSession::microphones() const
{
    std::vector<MicChoice> mics { { {}, "Automatic", false } };

    for (AVAudioSessionPortDescription* in in [AVAudioSession sharedInstance].availableInputs)
        if (! isBluetooth (in.portType))
            mics.push_back ({ toJuce (in.UID), toJuce (in.portName), false });

    // Listed while the headphones are connected for music, even though iOS only lists their mic once allowed.
    if (auto name = bluetoothHeadphones(); name.isNotEmpty())
        mics.push_back ({ bluetoothMic, name, true });

    return mics;
}

juce::String AudioSession::chosenMicrophone() const
{
    return chosen();
}

void AudioSession::chooseMicrophone (const juce::String& id)
{
    [[NSUserDefaults standardUserDefaults] setObject: toNS (id) forKey: chosenKey];
    applyRecordingSettings();
}
}
