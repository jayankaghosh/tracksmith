#define JUCE_CORE_INCLUDE_JNI_HELPERS 1
#include "AudioRoutes.h"

namespace ts::mobile::routes
{
namespace
{
    // The words JUCE's Oboe device list puts after the product name, for the types offered here.
    const std::pair<int, const char*> typeWords[] {
        { speaker,         "built-in speaker" },
        { wiredHeadset,    "wired headset" },
        { wiredHeadphones, "wired headphones" },
        { bluetoothCall,   "Bluetooth device typically used for telephony" },
        { bluetooth,       "Bluetooth device supporting the A2DP profile" },
        { usbDevice,       "USB device" },
        { usbAccessory,    "USB accessory" },
        { builtInMic,      "built-in microphone" },
        { usbHeadset,      "USB headset" },
        { hearingAid,      "hearing aid" },
        { bleHeadset,      "BLE headset" },
        { bleSpeaker,      "BLE speaker" },
    };

    using namespace juce;

    LocalRef<jobject> audioManager (JNIEnv* env)
    {
        LocalRef<jclass> contextClass { env->FindClass ("android/content/Context") };
        static auto getSystemService = env->GetMethodID (contextClass, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
        return LocalRef<jobject> (env->CallObjectMethod (getAppContext().get(), getSystemService, javaString ("audio").get()));
    }

    struct Device { int id = 0, type = 0; juce::String product; bool input = false; };

    std::vector<Device> connected()
    {
        auto* env = getEnv();
        LocalRef<jclass> managerClass { env->FindClass ("android/media/AudioManager") };
        LocalRef<jclass> infoClass { env->FindClass ("android/media/AudioDeviceInfo") };
        auto manager = audioManager (env);

        if (managerClass == nullptr || infoClass == nullptr || manager == nullptr)
            return {};

        static auto getDevices = env->GetMethodID (managerClass, "getDevices", "(I)[Landroid/media/AudioDeviceInfo;");
        static auto getId = env->GetMethodID (infoClass, "getId", "()I");
        static auto getType = env->GetMethodID (infoClass, "getType", "()I");
        static auto isSource = env->GetMethodID (infoClass, "isSource", "()Z");
        static auto getProductName = env->GetMethodID (infoClass, "getProductName", "()Ljava/lang/CharSequence;");
        static auto toString = env->GetMethodID (LocalRef<jclass> (env->FindClass ("java/lang/Object")), "toString", "()Ljava/lang/String;");

        LocalRef<jobjectArray> array ((jobjectArray) env->CallObjectMethod (manager, getDevices, 3));   // inputs and outputs
        std::vector<Device> found;

        for (int i = 0; array != nullptr && i < env->GetArrayLength (array); ++i)
        {
            LocalRef<jobject> info (env->GetObjectArrayElement (array, i));
            LocalRef<jobject> name (env->CallObjectMethod (info, getProductName));
            auto product = name != nullptr ? juceString (LocalRef<jstring> ((jstring) env->CallObjectMethod (name, toString))) : juce::String();
            found.push_back ({ env->CallIntMethod (info, getId), env->CallIntMethod (info, getType), product,
                               env->CallBooleanMethod (info, isSource) != 0 });
        }

        return found;
    }
}

Parsed parse (const juce::String& juceName)
{
    for (auto& [type, words] : typeWords)
        if (juceName.endsWith (juce::String (" ") + words))
            return { type, juceName.dropLastCharacters ((int) strlen (words) + 1).trim() };

    return {};
}

juce::String label (const Parsed& p)
{
    switch (p.type)
    {
        case speaker:         return "Phone speaker";
        case builtInMic:      return "Phone mic";
        case wiredHeadset:    return "Wired headset";
        case wiredHeadphones: return "Wired headphones";
        default:              break;
    }

    auto kind = p.type == bluetoothCall ? "Bluetooth, call quality"
              : isBluetooth (p.type)    ? "Bluetooth"
              : p.type == hearingAid    ? "hearing aid"
                                        : "USB";
    return (p.product.isNotEmpty() ? p.product : juce::String ("Device")) + " (" + kind + ")";
}

bool isBluetooth (int type)
{
    return type == bluetooth || type == bluetoothCall || type == bleHeadset || type == bleSpeaker || type == hearingAid;
}

bool needsCallMode (int type, bool asInput)
{
    return type == bluetoothCall || (asInput && type == bleHeadset);
}

juce::String connectedSignature()
{
    juce::StringArray ids;

    for (auto& d : connected())
        ids.add (juce::String (d.id));

    ids.sort (false);
    return ids.joinIntoString (",");
}

bool isConnected (const Parsed& p, bool asInput)
{
    auto list = connected();
    return std::any_of (list.begin(), list.end(), [&] (const Device& d) { return d.type == p.type && d.product == p.product && d.input == asInput; });
}

void setCallDevice (int type)
{
    auto* env = getEnv();
    LocalRef<jclass> managerClass { env->FindClass ("android/media/AudioManager") };
    auto manager = audioManager (env);

    if (managerClass == nullptr || manager == nullptr)
        return;

    if (getAndroidSDKVersion() >= 31)
    {
        // Android 12 on: name the device; the system brings up its voice link.
        static auto clear = env->GetMethodID (managerClass, "clearCommunicationDevice", "()V");

        if (type == 0)
        {
            env->CallVoidMethod (manager, clear);
            return;
        }

        static auto available = env->GetMethodID (managerClass, "getAvailableCommunicationDevices", "()Ljava/util/List;");
        static auto setDevice = env->GetMethodID (managerClass, "setCommunicationDevice", "(Landroid/media/AudioDeviceInfo;)Z");
        LocalRef<jclass> listClass { env->FindClass ("java/util/List") };
        LocalRef<jclass> infoClass { env->FindClass ("android/media/AudioDeviceInfo") };
        static auto size = env->GetMethodID (listClass, "size", "()I");
        static auto get = env->GetMethodID (listClass, "get", "(I)Ljava/lang/Object;");
        static auto getType = env->GetMethodID (infoClass, "getType", "()I");

        LocalRef<jobject> list (env->CallObjectMethod (manager, available));

        for (int i = 0; list != nullptr && i < env->CallIntMethod (list, size); ++i)
        {
            LocalRef<jobject> info (env->CallObjectMethod (list, get, i));

            // A headset lists its call side as SCO even when its mic was picked as an LE headset, and the other way round.
            if (auto t = env->CallIntMethod (info, getType); t == bluetoothCall || t == bleHeadset)
            {
                env->CallBooleanMethod (manager, setDevice, info.get());
                return;
            }
        }

        return;
    }

    // Android 10 and 11: the older SCO switch.
    static auto setMode = env->GetMethodID (managerClass, "setMode", "(I)V");
    static auto startSco = env->GetMethodID (managerClass, "startBluetoothSco", "()V");
    static auto stopSco = env->GetMethodID (managerClass, "stopBluetoothSco", "()V");
    static auto setScoOn = env->GetMethodID (managerClass, "setBluetoothScoOn", "(Z)V");
    env->CallVoidMethod (manager, setMode, type != 0 ? 3 : 0);   // MODE_IN_COMMUNICATION, MODE_NORMAL
    env->CallVoidMethod (manager, type != 0 ? startSco : stopSco);
    env->CallVoidMethod (manager, setScoOn, (jboolean) (type != 0));
}
}
