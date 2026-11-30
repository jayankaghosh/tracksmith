#pragma once

#include <JuceHeader.h>

namespace ts::mobile
{
/** Where sound can go in or come from, as Android's AudioManager lists them (AudioDeviceInfo types). */
namespace routes
{
    enum Type
    {
        speaker = 2, wiredHeadset = 3, wiredHeadphones = 4, bluetoothCall = 7, bluetooth = 8,
        usbDevice = 11, usbAccessory = 12, builtInMic = 15, usbHeadset = 22, hearingAid = 23,
        bleHeadset = 26, bleSpeaker = 27
    };

    /** A device in JUCE's Oboe list, read back from its name ("<product> <type words>"). type 0: not one we offer. */
    struct Parsed { int type = 0; juce::String product; };
    Parsed parse (const juce::String& juceName);

    /** "Phone mic", "Galaxy Buds (Bluetooth)". */
    juce::String label (const Parsed&);

    bool isBluetooth (int type);
    /** A Bluetooth mic only works as a phone call does (SCO, or LE audio's voice link). */
    bool needsCallMode (int type, bool asInput);

    /** The ids of everything plugged in or paired now; changes when something comes or goes. */
    juce::String connectedSignature();
    /** Whether a device of this type and product is connected now. */
    bool isConnected (const Parsed&, bool asInput);

    /** Puts the phone's call audio on a Bluetooth headset of this type (so its mic works), or back to normal (type 0). */
    void setCallDevice (int type);
}
}
