#include "MachO.h"

namespace ts
{
namespace
{
    constexpr juce::uint32 cpuX86_64 = 0x01000007, cpuArm64 = 0x0100000c;

    std::optional<CpuArch> archFor (juce::uint32 cpu)
    {
        if (cpu == cpuX86_64) return CpuArch::x86_64;
        if (cpu == cpuArm64)  return CpuArch::arm64;
        return std::nullopt;
    }
}

CpuArch thisMachine()
{
   #if defined (__arm64__) || defined (__aarch64__)
    return CpuArch::arm64;
   #else
    return CpuArch::x86_64;
   #endif
}

std::vector<CpuArch> architecturesOf (const juce::File& binary)
{
    std::vector<CpuArch> out;
    juce::FileInputStream in (binary);

    if (! in.openedOk() || in.getTotalLength() < 8)
        return out;

    auto magicLE = (juce::uint32) in.readInt();
    in.setPosition (0);
    auto magicBE = (juce::uint32) in.readIntBigEndian();

    if (magicLE == 0xfeedfacf || magicLE == 0xfeedface)   // thin, little-endian
    {
        if (auto a = archFor ((juce::uint32) in.readInt()))
            out.push_back (*a);
        return out;
    }

    if (magicBE == 0xcafebabe || magicBE == 0xcafebabf)   // universal (fat), big-endian header
    {
        auto count = (juce::uint32) in.readIntBigEndian();
        auto entrySize = magicBE == 0xcafebabf ? 32 : 20;

        // Real universal binaries have a handful of slices; anything else is not one.
        if (count == 0 || count > 16 || in.getTotalLength() < 8 + (juce::int64) count * entrySize)
            return out;

        for (juce::uint32 i = 0; i < count; ++i)
        {
            in.setPosition (8 + (juce::int64) i * entrySize);

            if (auto a = archFor ((juce::uint32) in.readIntBigEndian()))
                out.push_back (*a);
        }
    }

    return out;
}

juce::File bundleExecutable (const juce::File& bundle)
{
    auto macos = bundle.getChildFile ("Contents").getChildFile ("MacOS");
    auto named = macos.getChildFile (bundle.getFileNameWithoutExtension());

    if (named.existsAsFile())
        return named;

    auto files = macos.findChildFiles (juce::File::findFiles, false);
    return files.isEmpty() ? juce::File() : files.getFirst();
}

bool runsOnThisMac (const juce::File& bundleOrBinary)
{
    auto binary = bundleOrBinary.isDirectory() ? bundleExecutable (bundleOrBinary) : bundleOrBinary;
    auto archs = architecturesOf (binary);

    if (archs.empty())
        return true;

    return std::find (archs.begin(), archs.end(), thisMachine()) != archs.end();
}
}
