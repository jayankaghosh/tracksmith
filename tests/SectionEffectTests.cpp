#include "TestHelpers.h"
#include "core/Session.h"

namespace te = tracktion;

namespace ts
{
/** An effect on just part of a recording: the part becomes its own clip carrying the effect. */
struct SectionEffectTests : juce::UnitTest
{
    SectionEffectTests() : juce::UnitTest ("SectionEffects", "Tracksmith") {}

    static te::TimePosition at (double s)        { return te::TimePosition::fromSeconds (s); }
    static te::TimeRange range (double a, double b) { return { at (a), at (b) }; }

    /** A song with one track holding one recording: a tone for `toneSeconds`, then silence, `seconds` long. */
    std::unique_ptr<Session> songWithTake (double seconds = 4.0, double toneSeconds = 4.0)
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        auto s = Session::open (test::engine(), f);
        s->addTrack ("Vocal");

        juce::AudioBuffer<float> b (1, (int) (seconds * 48000));
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, i < toneSeconds * 48000 ? 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 330.0 * i / 48000.0) : 0.0f);

        auto file = f.audioDir().getChildFile ("take.wav");
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (file.createOutputStream().release(), 48000.0, 1, 24, {}, 0));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        w = nullptr;
        expect (s->importAudio (0, file, {}) != nullptr);
        return s;
    }

    static te::Clip* clipAt (Session& s, double time)
    {
        for (auto* c : s.track (0)->getClips())
            if (c->getPosition().time.contains (at (time)))
                return c;

        return nullptr;
    }

    static float levelDb (const juce::AudioBuffer<float>& b, double from, double to)
    {
        return juce::Decibels::gainToDecibels (b.getRMSLevel (0, (int) (from * 48000), (int) ((to - from) * 48000)), -200.0f);
    }

    void runTest() override
    {
        auto addFx = [] (Session& s, const juce::String& id) { return [&s, id] (Session::ChainRef c) { return s.addEffect (c, id) != nullptr; }; };

        beginTest ("an effect on a selected part splits the recording there and goes only on that part");
        {
            auto s = songWithTake();
            auto* section = s->addToSection (*s->track (0)->getClips().getFirst(), range (1.0, 2.5), addFx (*s, "utility"));
            expect (section != nullptr);
            expectEquals (s->track (0)->getClips().size(), 3);
            expect (clipAt (*s, 1.5) == section);
            expectWithinAbsoluteError (section->getPosition().getStart().inSeconds(), 1.0, 1.0e-6);
            expectWithinAbsoluteError (section->getPosition().getEnd().inSeconds(), 2.5, 1.0e-6);
            expectEquals (s->effectsOn (Session::ChainRef::section (section->itemID)).size(), 1);
            expectEquals (s->effectsOn (Session::ChainRef::section (clipAt (*s, 0.5)->itemID)).size(), 0);
            expectEquals (s->effectsOn (Session::ChainRef::section (clipAt (*s, 3.0)->itemID)).size(), 0);
            expectEquals (s->effectsOn (0).size(), 0, "the track's own chain is untouched");

            s->edit().getUndoManager().undo();
            expectEquals (s->track (0)->getClips().size(), 1, "one undo puts it all back");
        }

        beginTest ("a part reaching the start or end of the recording doesn't leave a sliver");
        {
            auto s = songWithTake();
            s->addToSection (*s->track (0)->getClips().getFirst(), range (0.004, 1.0), addFx (*s, "utility"));
            expectEquals (s->track (0)->getClips().size(), 2);
            expectWithinAbsoluteError (clipAt (*s, 0.5)->getPosition().getStart().inSeconds(), 0.0, 1.0e-6);

            auto t = songWithTake();
            auto* whole = t->track (0)->getClips().getFirst();
            expect (t->addToSection (*whole, range (-1.0, 9.0), addFx (*t, "utility")) == whole, "the whole recording: no split");
            expectEquals (t->track (0)->getClips().size(), 1);
        }

        beginTest ("the effect is heard only in that part");
        {
            auto s = songWithTake();
            auto* section = s->addToSection (*s->track (0)->getClips().getFirst(), range (1.0, 2.5), addFx (*s, "utility"));
            auto fx = s->effectsOn (Session::ChainRef::section (section->itemID));
            fx.getFirst()->getAutomatableParameterByID ("gain")->setParameter (-20.0f, juce::sendNotificationSync);

            juce::AudioBuffer<float> out;
            expect (s->renderRange (range (0.0, 4.0), 48000.0, out, nullptr, false));
            auto before = levelDb (out, 0.2, 0.8), inside = levelDb (out, 1.2, 2.3), after = levelDb (out, 2.7, 3.8);
            expectWithinAbsoluteError (inside - before, -20.0f, 1.0f);
            expectWithinAbsoluteError (after - before, 0.0f, 0.5f);
        }

        beginTest ("reverb on a part rings on after it instead of stopping dead");
        {
            // Tone until 1.5 s, then silence; reverb on 0.5 to 1.5 s.
            auto s = songWithTake (4.0, 1.5);
            auto* section = s->addToSection (*s->track (0)->getClips().getFirst(), range (0.5, 1.5), addFx (*s, "reverb"));
            expect (section != nullptr);

            juce::AudioBuffer<float> out;
            expect (s->renderRange (range (0.0, 4.0), 48000.0, out, nullptr, false));
            expect (levelDb (out, 1.6, 2.2) > -60.0f, "the tail: " + juce::String (levelDb (out, 1.6, 2.2)) + " dB");
        }

        beginTest ("if the effect can't be added, the recording isn't split either");
        {
            auto s = songWithTake();
            auto* clip = s->track (0)->getClips().getFirst();
            expect (s->addToSection (*clip, range (1.0, 2.0), [] (Session::ChainRef) { return false; }) == nullptr);
            expectEquals (s->track (0)->getClips().size(), 1);
        }

        beginTest ("a part's effects survive saving and opening the song");
        {
            auto s = songWithTake();
            s->addToSection (*s->track (0)->getClips().getFirst(), range (1.0, 2.0), addFx (*s, "autotune"));
            expect (s->save());
            auto folder = s->folder();
            s = nullptr;
            auto again = Session::open (test::engine(), folder);
            auto* section = clipAt (*again, 1.5);
            expect (section != nullptr && again->effectsOn (Session::ChainRef::section (section->itemID)).size() == 1);
        }
    }
};

static SectionEffectTests sectionEffectTests;
}
