#include "TestHelpers.h"
#include "core/DirectMonitor.h"

namespace ts
{
struct DirectMonitorTests : juce::UnitTest
{
    DirectMonitorTests() : juce::UnitTest ("DirectMonitor", "Tracksmith") {}

    void runTest() override
    {
        // Device with inputs 0 and 2 active (so they arrive packed as positions 0 and 1) and two outputs.
        juce::BigInteger activeIn;
        activeIn.setBit (0);
        activeIn.setBit (2);
        juce::BigInteger activeOut;
        activeOut.setRange (0, 2, true);

        std::vector<float> in0 (64, 0.25f), in2 (64, -0.5f), out0 (64, 9.0f), out1 (64, 9.0f);
        const float* inputs[] = { in0.data(), in2.data() };
        float* outputs[] = { out0.data(), out1.data() };

        beginTest ("built-in speakers are recognised (a mic into them would howl)");
        {
            expect (DirectMonitor::isBuiltInSpeaker ("MacBook Pro Speakers"));
            expect (DirectMonitor::isBuiltInSpeaker ("Mac mini Speakers"));
            expect (! DirectMonitor::isBuiltInSpeaker ("Scarlett 2i2 USB"));
            expect (! DirectMonitor::isBuiltInSpeaker ("External Headphones"));

            // Windows: every output is "Speakers (...)"; only the PC's own sound chip counts.
            expect (DirectMonitor::isBuiltInSpeaker ("Speakers (Realtek(R) Audio)"));
            expect (DirectMonitor::isBuiltInSpeaker ("Speakers (Conexant SmartAudio HD)"));
            expect (DirectMonitor::isBuiltInSpeaker ("Speakers (Intel Smart Sound Technology for MIPI SoundWire Audio)"));
            expect (DirectMonitor::isBuiltInSpeaker ("Speakers (High Definition Audio Device)"));
            expect (! DirectMonitor::isBuiltInSpeaker ("Speakers (Focusrite USB Audio)"));
            expect (! DirectMonitor::isBuiltInSpeaker ("Speakers (2- Scarlett 2i2 USB)"));
            expect (! DirectMonitor::isBuiltInSpeaker ("Focusrite USB ASIO"));
            expect (! DirectMonitor::isBuiltInSpeaker ("Headphones (Realtek(R) Audio)"));
        }

        beginTest ("nothing is heard until an input is chosen");
        {
            DirectMonitor m;
            m.setActiveChannels (activeIn, activeOut);
            m.audioDeviceIOCallbackWithContext (inputs, 2, outputs, 2, 64, {});
            expectEquals (out0[10], 0.0f);
            expectEquals (out1[10], 0.0f);
        }

        beginTest ("a chosen input is heard in both speakers");
        {
            DirectMonitor m;
            m.setActiveChannels (activeIn, activeOut);
            juce::BigInteger heard;
            heard.setBit (2);
            m.setHeardInputs (heard);
            m.audioDeviceIOCallbackWithContext (inputs, 2, outputs, 2, 64, {});
            expectEquals (out0[10], -0.5f);
            expectEquals (out1[10], -0.5f);
        }

        beginTest ("several inputs are mixed");
        {
            DirectMonitor m;
            m.setActiveChannels (activeIn, activeOut);
            juce::BigInteger heard;
            heard.setBit (0);
            heard.setBit (2);
            m.setHeardInputs (heard);
            m.audioDeviceIOCallbackWithContext (inputs, 2, outputs, 2, 64, {});
            expectWithinAbsoluteError (out0[10], -0.25f, 1.0e-6f);
        }

        beginTest ("an input the device isn't delivering is ignored");
        {
            DirectMonitor m;
            m.setActiveChannels (activeIn, activeOut);
            juce::BigInteger heard;
            heard.setBit (1);
            m.setHeardInputs (heard);
            m.audioDeviceIOCallbackWithContext (inputs, 2, outputs, 2, 64, {});
            expectEquals (out0[10], 0.0f);
        }
    }
};

static DirectMonitorTests directMonitorTests;
}
