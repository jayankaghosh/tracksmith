#include "FakePluginFormat.h"
#include "plugins/PluginCatalogue.h"
#include "plugins/MachO.h"

namespace ts
{
struct PluginCatalogueTests : juce::UnitTest
{
    PluginCatalogueTests() : juce::UnitTest ("PluginCatalogue", "Tracksmith") {}

    juce::File plugins;

    /** Names of the plugins from this test's folder (other tests register fake plugins too). */
    juce::StringArray names (const juce::Array<juce::PluginDescription>& list) const
    {
        juce::StringArray out;
        for (auto& d : list)
            if (juce::File (d.fileOrIdentifier).isAChildOf (plugins))
                out.add (d.name);
        return out;
    }

    /** A thin Mach-O header for the other kind of Mac (an Intel-only plugin, on Apple Silicon). */
    static void writeOtherArchBinary (const juce::File& f)
    {
        juce::MemoryOutputStream m;
        m.writeInt ((int) 0xfeedfacf);
        m.writeInt (thisMachine() == CpuArch::arm64 ? 0x01000007 : 0x0100000c);
        for (int i = 0; i < 6; ++i) m.writeInt (0);
        f.replaceWithData (m.getData(), m.getDataSize());
    }

    void runTest() override
    {
        test::useFakePlugins();
        auto& engine = test::engine();
        plugins = test::tempDir().getChildFile ("Plugins");
        plugins.createDirectory();
        plugins.getChildFile ("Good.fakeplugin").replaceWithText ("effect Fake Delay 512\neffect Fake Gain 0\n");
        plugins.getChildFile ("Synth.fakeplugin").replaceWithText ("instrument Fake Synth\n");
        plugins.getChildFile ("Broken.fakeplugin").replaceWithText ("fail\n");
        writeOtherArchBinary (plugins.getChildFile ("Old.fakeplugin"));
        auto settings = test::tempDir().getChildFile ("Plugins.settings");

        beginTest ("a scan finds effects and instruments, skips what fails and what can't run here");
        {
            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            cat.addFolder (plugins);
            auto result = cat.scan (false);

            expect (! result.cancelled);
            expect (names (cat.usableEffects()) == juce::StringArray ({ "Fake Delay", "Fake Gain" }), names (cat.usableEffects()).joinIntoString (","));
            expect (names (cat.allFound()).contains ("Fake Synth"), "instruments are found");
            expect (cat.skippedFiles().contains (plugins.getChildFile ("Broken.fakeplugin").getFullPathName()));
            expect (cat.intelOnlyFiles().contains (plugins.getChildFile ("Old.fakeplugin").getFullPathName()));
            expectEquals (test::FakePluginFormat::scansOf[plugins.getChildFile ("Old.fakeplugin").getFullPathName()], 0, "never loaded");
        }

        beginTest ("skipped plugins are not tried again unless asked");
        {
            auto broken = plugins.getChildFile ("Broken.fakeplugin").getFullPathName();
            auto before = test::FakePluginFormat::scansOf[broken];
            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            cat.scan (false);
            expectEquals (test::FakePluginFormat::scansOf[broken], before);
            expect (cat.skippedFiles().contains (broken), "remembered across restarts");

            plugins.getChildFile ("Broken.fakeplugin").replaceWithText ("effect Fixed Now 0\n");
            cat.scan (true);
            expectEquals (test::FakePluginFormat::scansOf[broken], before + 1);
            expect (! cat.skippedFiles().contains (broken));
            expect (names (cat.usableEffects()).contains ("Fixed Now"));
        }

        beginTest ("a plugin that took the app down mid-scan is skipped next time");
        {
            auto gain = plugins.getChildFile ("Crashy.fakeplugin");
            gain.replaceWithText ("effect Crashy 0\n");
            PluginCatalogue::scanInProgressFile (settings).replaceWithText (gain.getFullPathName());
            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            cat.scan (false);
            expect (cat.skippedFiles().contains (gain.getFullPathName()));
            expect (! names (cat.usableEffects()).contains ("Crashy"));
            expect (! PluginCatalogue::scanInProgressFile (settings).existsAsFile());
        }

        beginTest ("hidden plugins leave the effect list and stay hidden");
        {
            {
                PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
                auto list = cat.usableEffects();
                for (auto& d : list)
                    if (d.name == "Fake Gain")
                        cat.setHidden (d, true);
                expect (! names (cat.usableEffects()).contains ("Fake Gain"));
                expect (names (cat.allFound()).contains ("Fake Gain"));
            }

            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            expect (! names (cat.usableEffects()).contains ("Fake Gain"));
            auto all = cat.allFound();
            for (auto& d : all)
                if (d.name == "Fake Gain")
                {
                    expect (cat.isHidden (d));
                    cat.setHidden (d, false);
                }
            expect (names (cat.usableEffects()).contains ("Fake Gain"));
        }

        beginTest ("plugins that were removed disappear after a scan; folders are not listed twice");
        {
            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            cat.addFolder (plugins);
            expectEquals (cat.extraFolders().size(), 1);
            plugins.getChildFile ("Good.fakeplugin").deleteFile();
            cat.scan (false);
            expect (! names (cat.usableEffects()).contains ("Fake Delay"));
            expect (cat.find ("nonsense") == nullptr);
        }

        beginTest ("a scan can be stopped");
        {
            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            auto result = cat.scan (true, [] { return true; });
            expect (result.cancelled);
        }
    }
};

static PluginCatalogueTests pluginCatalogueTests;
}
