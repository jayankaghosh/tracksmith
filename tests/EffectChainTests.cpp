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

    static juce::File writeImpulse (const juce::File& dest, double atSeconds, float gain)
    {
        juce::AudioBuffer<float> b (1, 96000);
        b.clear();
        b.setSample (0, (int) (atSeconds * 48000.0), gain);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (new juce::FileOutputStream (dest), 48000.0, 1, 24, {}, 0));
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return dest;
    }

    void runTest() override
    {
        auto& engine = test::engine();

        beginTest ("every effect in the library can be added to a track");
        {
            auto s = Session::open (engine, newFolder());
            for (auto& info : effects::catalogue())
            {
                s->addTrack (info.name);
                auto* p = s->addEffect (s->numTracks() - 1, info.id);
                expect (p != nullptr, info.id + " can't be added");
                expect (dynamic_cast<Effect*> (p) != nullptr && dynamic_cast<Effect*> (p)->info().id == info.id, info.id);
            }
        }

        beginTest ("bypass is the effect's own undoable switch, not Tracktion's");
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            auto* comp = s->addEffect (0, "compressor");
            s->edit().getUndoManager().clearUndoHistory();
            expect (s->setEffectBypassed (*comp, true));
            expect (s->isEffectBypassed (*comp));
            expect (comp->isEnabled(), "Tracktion keeps processing it, so its timing never changes");
            s->undo();
            expect (! s->isEffectBypassed (*comp));
        }

        beginTest ("a bypassed lookahead effect keeps its track in time");
        {
            auto s = Session::open (engine, newFolder());
            for (auto* p : s->effectsOn (-1))
                s->removeEffect (*p);

            auto impulse = writeImpulse (test::tempDir().getChildFile ("click.wav"), 1.0, 0.25f);
            s->addTrack ("A");
            s->addTrack ("B");
            s->importAudio (0, impulse, {});
            s->importAudio (1, impulse, {});
            auto* limiter = s->addEffect (0, "limiter");
            s->setEffectBypassed (*limiter, true);

            auto out = test::tempDir().getChildFile ("aligned.wav");
            expect (s->renderTo (out, 48000.0));
            std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (new juce::FileInputStream (out), true));
            juce::AudioBuffer<float> b ((int) reader->numChannels, (int) reader->lengthInSamples);
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);

            int loud = 0;
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (std::abs (b.getSample (0, i)) > 0.3f)
                    ++loud;

            expectEquals (loud, 1, "both clicks land on the same sample");
        }

        beginTest ("effects are never freed twice when a song closes");
        for (int round = 0; round < 5; ++round)
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            for (auto id : { "eq", "compressor", "reverb", "pitch", "convolution" })
                s->addEffect (0, id);
        }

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
            expect (s->isEffectBypassed (*comp));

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
            expect (! s->isEffectBypassed (*eq));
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
            expect (s->isEffectBypassed (*eq), "bypass is saved");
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

        beginTest ("sending to the reverb bus adds a tail; no send means dry");
        {
            auto render = [&] (float sendDb)
            {
                auto s = Session::open (engine, newFolder());
                s->addTrack ("Vocal");
                s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("v.wav"), 0.5, 440.0, 48000.0), {});
                s->setSendLevel (0, 0, sendDb);
                auto out = test::tempDir().getChildFile ("mix.wav");
                expect (s->renderTo (out, 48000.0, te::TimeDuration::fromSeconds (1.0)));
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
                juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
                r->read (&b, 0, b.getNumSamples(), 0, true, true);
                // Level 200-400 ms after the dry clip ended
                return juce::Decibels::gainToDecibels (b.getRMSLevel (0, 33600, 9600), -200.0f);
            };

            auto dryTail = render (-100.0f), wetTail = render (0.0f);
            expect (dryTail < -80.0f, "no send: " + juce::String (dryTail));
            expect (wetTail > -60.0f, "send: " + juce::String (wetTail));
        }

        beginTest ("send levels save and reopen, return tracks stay hidden");
        {
            auto folder = newFolder();
            {
                auto s = Session::open (engine, folder);
                s->addTrack ("Vocal");
                s->setSendLevel (0, 1, -6.0f);
                s->save();
            }
            auto s = Session::open (engine, folder);
            expectEquals (s->numTracks(), 1, "the Reverb and Delay returns don't count as tracks");
            expectWithinAbsoluteError (s->sendLevel (0, 1), -6.0f, 0.1f);
            expect (s->sendLevel (0, 0) < -60.0f);
            s->addTrack ("Guitar");
            expectEquals (s->track (1)->getName(), juce::String ("Guitar"));
        }

        beginTest ("new songs start with the master fader at 0 dB");
        {
            auto s = Session::open (engine, newFolder());
            expectWithinAbsoluteError (s->edit().getMasterVolumePlugin()->getVolumeDb(), 0.0f, 0.01f);
        }

        beginTest ("new songs get a master limiter; existing songs are left alone");
        {
            auto s = Session::open (engine, newFolder());
            bool hasLimiter = false;
            for (auto* p : s->effectsOn (-1))
                if (auto* fx = dynamic_cast<Effect*> (p)) hasLimiter = hasLimiter || fx->info().id == "limiter";
            expect (hasLimiter);

            // A song saved before this feature (no limiter) is not changed on open.
            auto folder = newFolder();
            {
                auto old = Session::open (engine, folder);
                for (auto* p : old->effectsOn (-1)) old->removeEffect (*p);
                old->save();
            }
            auto reopened = Session::open (engine, folder);
            expect (reopened->effectsOn (-1).isEmpty());
        }

        beginTest ("every ready-made chain names real effects and presets");
        {
            expect (effects::chains().size() >= 6, juce::String ((int) effects::chains().size()));

            for (auto& chain : effects::chains())
                for (auto& [effectId, presetName] : chain.steps)
                {
                    auto* info = effects::find (effectId);
                    expect (info != nullptr, chain.name + ": no effect " + effectId);

                    auto found = false;
                    if (info != nullptr)
                        for (auto& preset : info->presets)
                            found = found || preset.name == presetName;

                    expect (found, chain.name + ": no preset " + effectId + " / " + presetName);
                }
        }

        beginTest ("a chain adds its effects in order with their presets, as one undo step");
        for (auto& chain : effects::chains())
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Take");
            s->edit().getUndoManager().clearUndoHistory();
            expect (s->applyChain (0, chain.name), chain.name);

            juce::StringArray wanted, presets;
            for (auto& [effectId, presetName] : chain.steps)
            {
                wanted.add (effectId);
                presets.add (presetName);
            }

            expect (ids (*s, 0) == wanted, chain.name + ": " + ids (*s, 0).joinIntoString (","));

            juce::StringArray applied;
            for (auto* p : s->effectsOn (0))
                if (auto* fx = dynamic_cast<Effect*> (p))
                    applied.add (fx->presetName());
            expect (applied == presets, chain.name + ": " + applied.joinIntoString (","));

            s->undo();
            expect (s->effectsOn (0).isEmpty(), chain.name + " undoes in one step");
        }

        beginTest ("a chain goes on the master too, and unknown chains do nothing");
        {
            auto s = Session::open (engine, newFolder());
            auto before = s->effectsOn (-1).size();
            expect (s->applyChain (-1, "Master Bus"));
            expect (s->effectsOn (-1).size() == before + 3);
            expect (! s->applyChain (-1, "No Such Chain"));
        }

        beginTest ("a full chain refuses more effects cleanly");
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            int added = 0;
            for (int i = 0; i < 60; ++i)
                if (s->addEffect (0, "utility") != nullptr)
                    ++added;
            expect (added >= 16, "room for a real chain: " + juce::String (added));
            expectEquals (s->effectsOn (0).size(), added, "every effect that was reported added is really there");

            int onMaster = 0;
            for (int i = 0; i < 60; ++i)
                if (s->addEffect (-1, "utility") != nullptr)
                    ++onMaster;
            expect (onMaster >= 8, "room on the master: " + juce::String (onMaster));
            expectEquals (s->effectsOn (-1).size(), onMaster + 1, "plus the master limiter");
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
            expect (! s->applyChain (0, "Vocal"));
            expect (ids (*s, 0) == juce::StringArray { "eq" });
            expect (s->isRecording());

            s->toggleRecord();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }
    }
};

static EffectChainTests effectChainTests;
}
