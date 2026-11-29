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

        // The test engine keeps its plugin list on disk, and temp folder names repeat between runs.
        engine.getPluginManager().knownPluginList.clear();
        engine.getPluginManager().knownPluginList.clearBlacklistedFiles();
        test::FakePluginFormat::scansOf.clear();
        plugins = test::tempDir().getChildFile ("Plugins");
        plugins.createDirectory();
        plugins.getChildFile ("Good.fakeplugin").replaceWithText ("effect Fake Delay 512\neffect Fake Gain 0\n");
        plugins.getChildFile ("Synth.fakeplugin").replaceWithText ("instrument Fake Synth\n");
        // Like Apple's speech synthesizer: not an instrument, but it takes no audio in, so it can't be an effect.
        plugins.getChildFile ("Speech.fakeplugin").replaceWithText ("generator Fake Speech\n");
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
            expect (names (cat.allFound()).contains ("Fake Speech"), "generators are found, but not offered as effects");
            expect (cat.skippedFiles().contains (plugins.getChildFile ("Broken.fakeplugin").getFullPathName()));
           #if ! JUCE_LINUX   // Linux has no Mach-O check: its plugins are built for the machine they're on
            expect (cat.intelOnlyFiles().contains (plugins.getChildFile ("Old.fakeplugin").getFullPathName()));
            expectEquals (test::FakePluginFormat::scansOf[plugins.getChildFile ("Old.fakeplugin").getFullPathName()], 0, "never loaded");
           #endif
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

        beginTest ("trying skipped plugins again really tries them, even ones Tracktion blacklisted");
        {
            auto flaky = plugins.getChildFile ("Flaky.fakeplugin");
            flaky.replaceWithText ("fail\n");
            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            cat.scan (false);
            expect (cat.skippedFiles().contains (flaky.getFullPathName()));
            engine.getPluginManager().knownPluginList.addToBlacklist (flaky.getFullPathName());

            flaky.replaceWithText ("effect Flaky Fixed 0\n");
            cat.scan (true);
            expect (names (cat.usableEffects()).contains ("Flaky Fixed"));
            expect (! engine.getPluginManager().knownPluginList.getBlacklistedFiles().contains (flaky.getFullPathName()));
        }

        beginTest ("a scan tells Tracktion it finished, so the scan helper is let go");
        {
            bool finished = false;
            engine.getPluginManager().scanCompletedCallback = [&] { finished = true; };
            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            cat.scan (false);
            expect (finished);
            engine.getPluginManager().scanCompletedCallback = nullptr;
        }

        beginTest ("a plugin that crashed the app while a song was loading is turned off until retried");
        {
            auto id = juce::String ("Fake-Crashy-123");
            PluginCatalogue::loadingMarkerFile (settings).replaceWithText (id);
            PluginCatalogue cat (engine, settings);
            expect (cat.isBlockedFromLoading (id));
            expect (! PluginCatalogue::loadingMarkerFile (settings).existsAsFile());

            cat.noteLoading ("Fake-Other-1");
            cat.loadingFinished();
            expect (! PluginCatalogue::loadingMarkerFile (settings).existsAsFile());

            cat.setFormatsToScan ({ "Fake" });
            cat.scan (true);
            expect (! cat.isBlockedFromLoading (id), "trying skipped plugins again also lets it load");
        }

       #if ! JUCE_LINUX
        beginTest ("a stopped scan keeps what it knew about Intel-only plugins");
        {
            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            cat.scan (false);
            auto intel = cat.intelOnlyFiles();
            expect (! intel.isEmpty());
            cat.scan (false, [] { return true; });
            expect (cat.intelOnlyFiles() == intel);
        }
       #endif

        beginTest ("removing a folder removes its plugins from the list");
        {
            auto extra = test::tempDir().getChildFile ("Extra");
            extra.createDirectory();
            extra.getChildFile ("Extra.fakeplugin").replaceWithText ("effect Extra Thing 0\n");
            PluginCatalogue cat (engine, settings);
            cat.setFormatsToScan ({ "Fake" });
            cat.addFolder (extra);
            cat.scan (false);
            expect (names (cat.usableEffects()).size() >= 0);
            bool found = false;
            for (auto& d : cat.usableEffects()) found = found || d.name == "Extra Thing";
            expect (found);
            cat.removeFolder (extra);
            found = false;
            for (auto& d : cat.usableEffects()) found = found || d.name == "Extra Thing";
            expect (! found);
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
