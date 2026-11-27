#include "FakePluginFormat.h"
#include "core/Session.h"
#include "core/EngineSetup.h"

namespace te = tracktion;

namespace ts
{
struct PluginHostTests : juce::UnitTest
{
    PluginHostTests() : juce::UnitTest ("PluginHost", "Tracksmith") {}

    juce::File pluginFile;

    static std::unique_ptr<Session> newSession (ProjectFolder* out = nullptr)
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        if (out != nullptr) *out = f;
        return Session::open (test::engine(), f);
    }

    /** Scans the fake plugin file into the engine's plugin list and returns one by name. */
    juce::PluginDescription describe (const juce::String& name)
    {
        auto& known = test::engine().getPluginManager().knownPluginList;
        juce::OwnedArray<juce::PluginDescription> found;
        test::FakePluginFormat format;
        known.scanAndAddFile (pluginFile.getFullPathName(), false, found, format);

        for (auto& d : known.getTypes())
            if (d.name == name && d.fileOrIdentifier == pluginFile.getFullPathName())
                return d;

        jassertfalse;
        return {};
    }

    static test::FakePluginInstance* instanceOf (te::Plugin* p)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
            return dynamic_cast<test::FakePluginInstance*> (ext->getAudioPluginInstance());
        return nullptr;
    }

    static juce::File impulseWav (const juce::String& name)
    {
        auto f = test::tempDir().getChildFile (name);
        juce::AudioBuffer<float> b (1, 48000);
        b.clear();
        b.setSample (0, 24000, 0.8f);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 48000.0, 1, 24, {}, 0));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    }

    void runTest() override
    {
        test::useFakePlugins();
        pluginFile = test::tempDir().getChildFile ("Host.fakeplugin");
        pluginFile.replaceWithText ("effect Host Delay 512\neffect Host Gain 0\n");

        beginTest ("a plugin goes on a track like an effect, after a drum kit and before the fader");
        {
            auto s = newSession();
            s->addDrumTrack();
            auto* p = s->addPlugin (0, describe ("Host Gain"));
            expect (dynamic_cast<te::ExternalPlugin*> (p) != nullptr);
            expect (s->effectsOn (0).contains (p));
            auto& list = s->track (0)->pluginList;
            expect (list.indexOf (p) > list.indexOf (s->drumKit (0)));
            expect (list.indexOf (p) < list.indexOf (s->track (0)->getVolumePlugin()));
            expect (! Session::isPluginMissing (*p));

            auto* master = s->addPlugin (-1, describe ("Host Gain"));
            expect (s->effectsOn (-1).contains (master));
            s->undo();
            expect (! s->effectsOn (-1).contains (master));
        }

        beginTest ("its settings are saved with the song");
        {
            ProjectFolder f;
            {
                auto s = newSession (&f);
                s->addTrack ("Guitar");
                auto* p = s->addPlugin (0, describe ("Host Gain"));
                expect (instanceOf (p) != nullptr);
                instanceOf (p)->gain = 0.25f;
                expect (s->save());
            }

            auto s = Session::open (test::engine(), f);
            auto fx = s->effectsOn (0);
            expectEquals (fx.size(), 1);
            expect (instanceOf (fx[0]) != nullptr && std::abs (instanceOf (fx[0])->gain.load() - 0.25f) < 1.0e-6f);
        }

        beginTest ("its delay is compensated: two tracks stay in time");
        {
            auto s = newSession();
            s->addTrack ("Dry");
            s->addTrack ("Delayed");
            s->importAudio (0, impulseWav ("a.wav"), {});
            s->importAudio (1, impulseWav ("b.wav"), {});
            s->addPlugin (1, describe ("Host Delay"));

            juce::AudioBuffer<float> out;
            expect (s->renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, 48000.0, out, nullptr, false));
            int first = -1, last = -1;
            for (int i = 0; i < out.getNumSamples(); ++i)
                if (std::abs (out.getSample (0, i)) > 0.05f) { if (first < 0) first = i; last = i; }

            expect (first >= 0);
            expectLessOrEqual (last - first, 2, "both impulses land together");
            expectWithinAbsoluteError (first, 24000, 2);
        }

        beginTest ("a plugin turned off after a crash is not loaded: the song opens and plays through");
        {
            ProjectFolder f;
            auto desc = describe ("Host Gain");
            {
                auto s = newSession (&f);
                s->addTrack ("Guitar");
                s->importAudio (0, impulseWav ("d.wav"), {});
                instanceOf (s->addPlugin (0, desc))->gain = 0.0f;
                s->save();
            }

            auto& behaviour = dynamic_cast<TracksmithBehaviour&> (test::engine().getEngineBehaviour());
            behaviour.isPluginBlocked = [id = desc.createIdentifierString()] (const juce::String& i) { return i == id; };
            auto s = Session::open (test::engine(), f);

            auto fx = s->effectsOn (0);
            expectEquals (fx.size(), 1);
            expect (instanceOf (fx[0]) == nullptr, "not loaded");
            expect (Session::pluginProblem (*fx[0]).containsIgnoreCase ("crash"));
            juce::AudioBuffer<float> out;
            s->renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, 48000.0, out, nullptr, false);
            expectGreaterThan (out.getMagnitude (0, 0, out.getNumSamples()), 0.3f);
            behaviour.isPluginBlocked = nullptr;
        }

        beginTest ("a song whose plugin is no longer installed still opens, plays through and keeps the settings");
        {
            ProjectFolder f;
            auto gone = test::tempDir().getChildFile ("Gone.fakeplugin");
            gone.replaceWithText ("effect Gone Gain 0\n");
            auto saved = pluginFile;
            pluginFile = gone;
            auto desc = describe ("Gone Gain");
            pluginFile = saved;

            {
                auto s = newSession (&f);
                s->addTrack ("Guitar");
                s->importAudio (0, impulseWav ("c.wav"), {});
                auto* p = s->addPlugin (0, desc);
                instanceOf (p)->gain = 0.0f;   // silences it while installed
                s->save();
            }

            gone.deleteFile();
            test::engine().getPluginManager().knownPluginList.removeType (desc);

            auto s = Session::open (test::engine(), f);
            auto fx = s->effectsOn (0);
            expectEquals (fx.size(), 1);
            expect (Session::isPluginMissing (*fx[0]));
            expect (Session::pluginProblem (*fx[0]).containsIgnoreCase ("installed"));
            expect (fx[0]->state.toXmlString().contains ("state"), "the plugin's saved settings are kept");

            juce::AudioBuffer<float> out;
            s->renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, 48000.0, out, nullptr, false);
            expectGreaterThan (out.getMagnitude (0, 0, out.getNumSamples()), 0.3f, "audio passes through");
        }
    }
};

static PluginHostTests pluginHostTests;
}
