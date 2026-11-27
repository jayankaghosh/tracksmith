#include "TestHelpers.h"
#include "core/Session.h"
#include "plugins/PluginCatalogue.h"

namespace te = tracktion;

namespace ts
{
/** Opt-in ("PluginsLive" category): scans this Mac's real Audio Units through the child process and
    uses one. Not part of the normal run: it depends on what is installed and takes a while. */
struct PluginLiveTests : juce::UnitTest
{
    PluginLiveTests() : juce::UnitTest ("PluginLive", "PluginsLive") {}

    void runTest() override
    {
        auto& engine = test::engine();
        auto settings = test::tempDir().getChildFile ("Live.settings");

        beginTest ("scanning the system's Audio Units in a separate process");
        PluginCatalogue cat (engine, settings);
        cat.setFormatsToScan ({ "AudioUnit" });
        expect (engine.getPluginManager().usesSeparateProcessForScanning());
        auto start = juce::Time::getMillisecondCounterHiRes();
        auto result = cat.scan (false);
        logMessage ("found " + juce::String (result.found) + " plugins, skipped " + juce::String (result.skipped.size())
                    + ", Intel-only " + juce::String (result.intelOnly.size()) + " in "
                    + juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / 1000.0, 1) + " s");
        expectGreaterThan (result.found, 0);

        std::unique_ptr<juce::PluginDescription> delay;
        for (auto& d : cat.usableEffects())
            if (d.name == "AUDelay")
                delay = std::make_unique<juce::PluginDescription> (d);

        expect (delay != nullptr, "Apple's AUDelay is found");
        if (delay == nullptr) return;

        beginTest ("the app itself answers as the scan helper");
        {
            auto app = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getParentDirectory()
                           .getParentDirectory().getChildFile ("Tracksmith_artefacts/Debug/Tracksmith.app/Contents/MacOS/Tracksmith");

            struct Coordinator : juce::ChildProcessCoordinator
            {
                void handleMessageFromWorker (const juce::MemoryBlock& mb) override { reply = mb.toString(); }
                juce::String reply;
            } coordinator;

            if (! app.existsAsFile())
            {
                logMessage ("app not built, skipped");
            }
            else
            {
                expect (coordinator.launchWorkerProcess (app, "PluginScan", 0, 0), "launches and connects");
                juce::String request ("<SCAN id=\"7\" type=\"AudioUnit\" file=\"AudioUnit:Effects/aufx,dely,appl\"/>");
                coordinator.sendMessageToWorker (juce::MemoryBlock (request.toRawUTF8(), request.getNumBytesAsUTF8()));
                for (int i = 0; i < 200 && coordinator.reply.isEmpty(); ++i)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                expect (coordinator.reply.contains ("FOUND") && coordinator.reply.contains ("AUDelay"), coordinator.reply.substring (0, 200));
            }
        }

        beginTest ("using it on a track, rendering through it and opening its window");
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Live", f);
        auto s = Session::open (engine, f);
        s->addTrack ("Guitar");
        s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("live.wav"), 1.0, 440.0, 48000.0), {});
        auto* p = s->addPlugin (0, *delay);
        expect (p != nullptr && ! Session::isPluginMissing (*p));

        juce::AudioBuffer<float> out;
        expect (s->renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, 48000.0, out));
        expectGreaterThan (out.getMagnitude (0, 0, out.getNumSamples()), 0.1f);

        auto* instance = dynamic_cast<te::ExternalPlugin&> (*p).getAudioPluginInstance();
        std::unique_ptr<juce::AudioProcessorEditor> editor (instance->createEditorIfNeeded());
        logMessage (juce::String ("editor: ") + (editor != nullptr ? "own window" : "generic controls"));
        editor = nullptr;
        expect (s->save());
    }
};

static PluginLiveTests pluginLiveTests;
}
