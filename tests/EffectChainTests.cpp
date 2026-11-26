#include "TestHelpers.h"
#include "core/Session.h"
#include "effects/Registry.h"
#include "effects/Effect.h"
#include <tracktion_engine/testing/tracktion_EnginePlayer.h>

namespace te = tracktion;

namespace ts
{
struct EffectChainTests : juce::UnitTest
{
    EffectChainTests() : juce::UnitTest ("EffectChain", "Tracksmith") {}

    static ProjectFolder newFolder()
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        return f;
    }

    static juce::StringArray ids (Session& s, int track)
    {
        juce::StringArray out;
        for (auto* p : s.effectsOn (track))
            out.add (dynamic_cast<Effect*> (p) != nullptr ? dynamic_cast<Effect*> (p)->info().id : p->getPluginType());
        return out;
    }

    void runTest() override
    {
        auto& engine = test::engine();

        beginTest ("catalogue lists the core effects, each with a preset");
        {
            juce::StringArray core { "reverb", "delay", "eq", "compressor", "limiter", "gate", "deesser",
                                     "chorus", "overdrive", "amp", "tape", "utility" };
            for (auto& id : core)
            {
                auto* info = effects::find (id);
                expect (info != nullptr, id);
                if (info != nullptr)
                {
                    expect (! info->presets.empty(), id + " has presets");
                    expect (! info->params.empty(), id + " has parameters");
                }
            }
        }

        beginTest ("add, reorder, bypass and remove");
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            auto* eq = s->addEffect (0, "eq");
            auto* comp = s->addEffect (0, "compressor");
            expect (eq != nullptr && comp != nullptr);
            expect (ids (*s, 0) == juce::StringArray { "eq", "compressor" });

            expect (s->moveEffect (*comp, 0));
            expect (ids (*s, 0) == juce::StringArray { "compressor", "eq" });

            expect (s->setEffectBypassed (*comp, true));
            expect (! comp->isEnabled());

            expect (s->removeEffect (*comp));
            expect (ids (*s, 0) == juce::StringArray { "eq" });

            // Effects sit before the track's volume and meter so the fader and meter see their output.
            auto& list = s->track (0)->pluginList;
            expect (list.indexOf (eq) < list.indexOf (s->track (0)->getVolumePlugin()));
        }

        beginTest ("each chain change is one undo step");
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            s->edit().getUndoManager().clearUndoHistory();
            auto* eq = s->addEffect (0, "eq");
            s->addEffect (0, "compressor");
            s->undo();
            expect (ids (*s, 0) == juce::StringArray { "eq" });
            s->setEffectBypassed (*eq, true);
            s->undo();
            expect (eq->isEnabled());
        }

        beginTest ("presets set parameter values");
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Vocal");
            auto* comp = s->addEffect (0, "compressor");
            expect (s->applyPreset (*comp, "Vocal Leveler"));
            expectWithinAbsoluteError (comp->getAutomatableParameterByID ("ratio")->getCurrentValue(), 3.0f, 0.01f);
            expectWithinAbsoluteError (comp->getAutomatableParameterByID ("threshold")->getCurrentValue(), -18.0f, 0.01f);
            expect (! s->applyPreset (*comp, "No Such Preset"));
        }

        beginTest ("the chain survives save and reopen");
        {
            auto folder = newFolder();
            {
                auto s = Session::open (engine, folder);
                s->addTrack ("Guitar");
                s->addEffect (0, "overdrive");
                auto* eq = s->addEffect (0, "eq");
                s->setEffectBypassed (*eq, true);
                eq->getAutomatableParameterByID ("lowcut")->setParameter (120.0f, juce::sendNotification);
                s->save();
            }
            auto s = Session::open (engine, folder);
            expect (ids (*s, 0) == juce::StringArray { "overdrive", "eq" });
            auto* eq = s->effectsOn (0)[1];
            expect (! eq->isEnabled());
            expectWithinAbsoluteError (eq->getAutomatableParameterByID ("lowcut")->getCurrentValue(), 120.0f, 0.5f);
        }

        beginTest ("master chain");
        {
            auto s = Session::open (engine, newFolder());
            auto* lim = s->addEffect (-1, "limiter");
            expect (lim != nullptr);
            expect (s->edit().getMasterPluginList().indexOf (lim) >= 0);
            expect (ids (*s, -1).contains ("limiter"));
        }

        beginTest ("chain changes are refused while recording");
        {
            te::test_utilities::EnginePlayer player (engine, { .sampleRate = 48000.0, .blockSize = 256,
                                                               .inputChannels = 2, .outputChannels = 2,
                                                               .inputNames = {}, .outputNames = {} });
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            auto* eq = s->addEffect (0, "eq");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);
            s->toggleRecord();
            player.process (4800);

            expect (s->addEffect (0, "compressor") == nullptr);
            expect (! s->removeEffect (*eq));
            expect (! s->setEffectBypassed (*eq, true));
            expect (s->isRecording());

            s->toggleRecord();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }
    }
};

static EffectChainTests effectChainTests;
}
