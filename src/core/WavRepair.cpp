#include "WavRepair.h"

namespace ts
{
WavRepairResult repairWavHeader (const juce::File& file)
{
    auto fileSize = file.getSize();

    if (fileSize < 12)
        return WavRepairResult::notWav;

    juce::int64 dataSizeFieldPos = -1, dataStart = -1;
    juce::uint32 declaredDataSize = 0, declaredRiffSize = 0;
    int blockAlign = 0;

    {
        juce::FileInputStream in (file);

        if (! in.openedOk())
            return WavRepairResult::failed;

        char id[4];
        in.read (id, 4);

        if (std::memcmp (id, "RIFF", 4) != 0)
            return WavRepairResult::notWav;

        declaredRiffSize = (juce::uint32) in.readInt();
        in.read (id, 4);

        if (std::memcmp (id, "WAVE", 4) != 0)
            return WavRepairResult::notWav;

        while (in.getPosition() + 8 <= fileSize)
        {
            in.read (id, 4);
            auto sizeFieldPos = in.getPosition();
            auto size = (juce::uint32) in.readInt();

            if (std::memcmp (id, "fmt ", 4) == 0)
            {
                auto fmtStart = in.getPosition();
                in.setPosition (fmtStart + 12);
                blockAlign = (int) (juce::uint16) in.readShort();
                in.setPosition (fmtStart + size + (size & 1));
            }
            else if (std::memcmp (id, "data", 4) == 0)
            {
                dataSizeFieldPos = sizeFieldPos;
                dataStart = in.getPosition();
                declaredDataSize = size;
                break;
            }
            else
            {
                in.setPosition (in.getPosition() + size + (size & 1));
            }
        }
    }

    if (dataStart < 0 || blockAlign <= 0)
        return WavRepairResult::notWav;

    auto available = fileSize - dataStart;
    auto headerFits = declaredDataSize > 0
                      && (juce::int64) declaredDataSize <= available
                      && (juce::int64) declaredRiffSize + 8 <= fileSize + 1;

    if (headerFits)
        return WavRepairResult::ok;

    auto frames = available / blockAlign;
    auto newDataSize = (juce::uint32) (frames * blockAlign);
    auto newFileSize = dataStart + (juce::int64) newDataSize;

    {
        juce::FileOutputStream out (file);

        if (! out.openedOk())
            return WavRepairResult::failed;

        out.setPosition (4);
        out.writeInt ((int) (newFileSize - 8));
        out.setPosition (dataSizeFieldPos);
        out.writeInt ((int) newDataSize);

        if (newFileSize < fileSize)
        {
            out.setPosition (newFileSize);
            out.truncate();
        }

        out.flush();

        if (out.getStatus().failed())
            return WavRepairResult::failed;
    }

    return WavRepairResult::repaired;
}
}
