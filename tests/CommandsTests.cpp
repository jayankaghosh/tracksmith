#include "TestHelpers.h"
#include "ui/Commands.h"

namespace ts
{
struct CommandsTests : juce::UnitTest
{
    CommandsTests() : juce::UnitTest ("Commands", "Tracksmith") {}

    static bool hasKey (juce::CommandID id, const juce::KeyPress& key)
    {
        juce::ApplicationCommandInfo info (id);
        commands::describe (id, info);
        return info.defaultKeypresses.contains (key);
    }

    void runTest() override
    {
        using KP = juce::KeyPress;
        auto cmd = juce::ModifierKeys::commandModifier;

        beginTest ("start and end of the song have keys, including on laptops without Home and End");
        expect (hasKey (commands::toStart, KP (KP::homeKey, 0, 0)));
        expect (hasKey (commands::toStart, KP (KP::leftKey, cmd, 0)));
        expect (hasKey (commands::toEnd, KP (KP::endKey, 0, 0)));
        expect (hasKey (commands::toEnd, KP (KP::rightKey, cmd, 0)));

        beginTest ("Cmd+E exports");
        expect (hasKey (commands::exportSong, KP ('e', cmd, 0)));
        expect (hasKey (commands::karaoke, KP ('k', cmd | juce::ModifierKeys::shiftModifier, 0)));

        beginTest ("no two commands share a key");
        juce::Array<KP> seen;
        for (auto id : commands::all())
        {
            juce::ApplicationCommandInfo info (id);
            commands::describe (id, info);
            for (auto& k : info.defaultKeypresses)
            {
                expect (! seen.contains (k), info.shortName + " reuses " + k.getTextDescription());
                seen.add (k);
            }
        }
    }
};

static CommandsTests commandsTests;
}
