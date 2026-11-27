#include "TestHelpers.h"
#include "plugins/MachO.h"

namespace ts
{
struct MachOTests : juce::UnitTest
{
    MachOTests() : juce::UnitTest ("MachO", "Tracksmith") {}

    static constexpr juce::uint32 cpuX86_64 = 0x01000007, cpuArm64 = 0x0100000c;

    static juce::File thin (const juce::File& f, juce::uint32 cpu)
    {
        juce::MemoryOutputStream m;
        m.writeInt ((int) 0xfeedfacf);   // 64-bit Mach-O, little-endian
        m.writeInt ((int) cpu);
        m.writeInt (0); m.writeInt (6); m.writeInt (0); m.writeInt (0); m.writeInt (0); m.writeInt (0);
        f.replaceWithData (m.getData(), m.getDataSize());
        return f;
    }

    static juce::File fat (const juce::File& f, std::initializer_list<juce::uint32> cpus)
    {
        juce::MemoryOutputStream m;
        m.writeIntBigEndian ((int) 0xcafebabe);
        m.writeIntBigEndian ((int) cpus.size());
        for (auto cpu : cpus)
        {
            m.writeIntBigEndian ((int) cpu);
            for (int i = 0; i < 4; ++i) m.writeIntBigEndian (0);   // subtype, offset, size, align
        }
        f.replaceWithData (m.getData(), m.getDataSize());
        return f;
    }

    /** A plugin bundle with Contents/MacOS/<name>. */
    static juce::File bundle (const juce::File& dir, const juce::String& name, std::function<void (const juce::File&)> writeBinary)
    {
        auto b = dir.getChildFile (name);
        auto bin = b.getChildFile ("Contents").getChildFile ("MacOS").getChildFile (b.getFileNameWithoutExtension());
        bin.getParentDirectory().createDirectory();
        writeBinary (bin);
        return b;
    }

    void runTest() override
    {
        auto dir = test::tempDir();

        beginTest ("reads thin and universal binaries");
        {
            auto arm = architecturesOf (thin (dir.getChildFile ("arm"), cpuArm64));
            expect (arm.size() == 1 && arm[0] == CpuArch::arm64);
            auto intel = architecturesOf (thin (dir.getChildFile ("intel"), cpuX86_64));
            expect (intel.size() == 1 && intel[0] == CpuArch::x86_64);
            auto both = architecturesOf (fat (dir.getChildFile ("both"), { cpuX86_64, cpuArm64 }));
            expectEquals ((int) both.size(), 2);
            expect (architecturesOf (dir.getChildFile ("nothing")).empty());
            dir.getChildFile ("text").replaceWithText ("not a binary at all");
            expect (architecturesOf (dir.getChildFile ("text")).empty());
        }

        beginTest ("a hostile fat header with a huge count does not run away");
        {
            juce::MemoryOutputStream m;
            m.writeIntBigEndian ((int) 0xcafebabe);
            m.writeIntBigEndian (0x7fffffff);
            dir.getChildFile ("huge").replaceWithData (m.getData(), m.getDataSize());
            expect (architecturesOf (dir.getChildFile ("huge")).empty());
        }

        beginTest ("finds a bundle's executable and decides if it runs here");
        {
            auto intelOnly = bundle (dir, "Old.vst3", [] (const juce::File& f) { thin (f, cpuX86_64); });
            auto universal = bundle (dir, "New.component", [] (const juce::File& f) { fat (f, { cpuX86_64, cpuArm64 }); });
            auto native = bundle (dir, "Native.vst3", [] (const juce::File& f) { thin (f, thisMachine() == CpuArch::arm64 ? cpuArm64 : cpuX86_64); });

            expect (bundleExecutable (intelOnly).existsAsFile());
            expect (runsOnThisMac (universal));
            expect (runsOnThisMac (native));
            expect (runsOnThisMac (intelOnly) == (thisMachine() == CpuArch::x86_64));

            // If it can't be told, let the scanner try.
            expect (runsOnThisMac (dir.getChildFile ("Unknown.vst3")));
        }
    }
};

static MachOTests machOTests;
}
