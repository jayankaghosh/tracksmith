#include "EffectTestHelpers.h"
#include "core/Exporter.h"
#include <tracktion_engine/testing/tracktion_EnginePlayer.h>

namespace te = tracktion;

namespace ts
{
struct ExportTests : juce::UnitTest
{
    ExportTests() : juce::UnitTest ("Export", "Tracksmith") {}

    static std::unique_ptr<Session> songWith (std::initializer_list<std::pair<const char*, double>> tracks)
    {
        ProjectFolder folder;
        ProjectFolder::create (test::tempDir(), "Song", folder);
        auto s = Session::open (test::engine(), folder);

        int i = 0;
        for (auto& [name, hz] : tracks)
        {
            s->addTrack (name);
            s->importAudio (i++, test::writeSineWav (test::tempDir().getNonexistentChildFile ("src", ".wav"), 4.0, hz, 48000.0, 0.05f), {});
        }

        return s;
    }

    static juce::AudioBuffer<float> read (const juce::File& f, double& rate, int& bits)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        juce::AudioBuffer<float> b;
        if (r == nullptr) { rate = 0; bits = 0; return b; }
        rate = r->sampleRate;
        bits = (int) r->bitsPerSample;
        b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, b.getNumSamples(), 0, true, true);
        return b;
    }

    /** A quiet mix with sharp hits, like a home recording of a strummed guitar. */
    static juce::AudioBuffer<float> quietMix()
    {
        juce::AudioBuffer<float> b (2, 48000 * 10);
        juce::Random rng (11);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            auto hit = (i % 24000) < 60 ? 0.5f : 0.0f;
            auto x = 0.02f * std::sin ((float) i * 0.05f) + hit * (rng.nextFloat() * 2.0f - 1.0f);
            b.setSample (0, i, x);
            b.setSample (1, i, x * 0.9f);
        }
        return b;
    }

    void runTest() override
    {
        beginTest ("normalising a quiet mix reaches -14 LUFS without clipping");
        {
            auto before = measureLoudness (quietMix(), 48000.0);
            expect (before.integratedLufs < -24.0, juce::String (before.integratedLufs));
            auto out = normaliseLoudness (quietMix(), 48000.0, -14.0, -1.0);
            auto after = measureLoudness (out, 48000.0);
            expectWithinAbsoluteError (after.integratedLufs, -14.0, 0.5);
            expect (after.truePeakDb <= -1.0, "true peak " + juce::String (after.truePeakDb));
            expectEquals (out.getNumSamples(), 48000 * 10, "same length: the limiter's lookahead is compensated");
        }

        beginTest ("the true-peak ceiling holds even when pushed hard with peaks between samples");
        {
            // A quarter-rate sine sampled 45 degrees off its crest: sample peaks sit 3 dB under the true peak.
            juce::AudioBuffer<float> b (2, 48000 * 6);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < b.getNumSamples(); ++i)
                    b.setSample (ch, i, 0.2f * (float) std::sin (juce::MathConstants<double>::halfPi * i + juce::MathConstants<double>::pi / 4.0));
            auto out = normaliseLoudness (b, 48000.0, -6.0, -1.0);
            auto r = measureLoudness (out, 48000.0);
            expect (r.truePeakDb <= -1.0, "true peak " + juce::String (r.truePeakDb));
        }

        beginTest ("normalising silence leaves silence");
        {
            juce::AudioBuffer<float> b (2, 48000);
            b.clear();
            auto out = normaliseLoudness (b, 48000.0, -14.0, -1.0);
            expect (test::allFinite (out) && out.getMagnitude (0, out.getNumSamples()) == 0.0f);
        }

        beginTest ("presets cover video, sharing, mastering and archiving");
        {
            auto& presets = exportPresets();
            expectEquals ((int) presets.size(), 4);
            if (presets.size() == 4)
            {
                auto& video = presets[0].settings;
                expect (presets[0].name.containsIgnoreCase ("Instagram"));
                expect (video.format == ExportSettings::Format::wav && video.bitDepth == 24 && video.sampleRate == 48000.0 && video.normalise);
                auto& share = presets[1].settings;
                expect (share.format == ExportSettings::Format::mp3 && share.mp3Kbps == 320 && share.normalise);
                auto& master = presets[2].settings;
                expect (master.format == ExportSettings::Format::wav && ! master.normalise);
                auto& lossless = presets[3].settings;
                expect (lossless.format == ExportSettings::Format::flac && lossless.bitDepth == 24);
                for (auto& p : presets)
                    expectEquals (p.settings.targetLufs, -14.0);
            }

            auto s = songWith ({ { "Guitar", 220.0 } });
            auto d = defaultExportSettings (*s);
            // Exports go next to the songs, not inside one (Finder shows a song as a single document).
            auto exports = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Tracksmith Exports");
            expect (d.destination == exports.getChildFile (s->folder().name() + ".wav"), d.destination.getFullPathName());
            expect (! d.destination.isAChildOf (s->folder().root));
        }

        beginTest ("file names are made safe");
        expectEquals (safeFileName ("Verse 1: take/2"), juce::String ("Verse 1- take-2"));
        expectEquals (safeFileName ("  ..hidden?  "), juce::String ("hidden-"));
        expectEquals (safeFileName (""), juce::String ("Untitled"));

        beginTest ("WAV and FLAC are written at the chosen depth and rate");
        {
            auto s = songWith ({ { "Guitar", 220.0 } });
            struct Case { ExportSettings::Format f; int bits; double rate; };
            for (auto c : { Case { ExportSettings::Format::wav, 16, 44100.0 }, Case { ExportSettings::Format::wav, 24, 48000.0 },
                            Case { ExportSettings::Format::wav, 32, 48000.0 }, Case { ExportSettings::Format::flac, 24, 44100.0 },
                            Case { ExportSettings::Format::flac, 16, 48000.0 } })
            {
                ExportSettings st;
                st.format = c.f; st.bitDepth = c.bits; st.sampleRate = c.rate; st.normalise = false;
                st.destination = test::tempDir().getChildFile ("out").getNonexistentChildFile ("mix", ExportSettings::extensionFor (c.f));
                auto r = exportSong (*s, st);
                expect (r.ok, r.error);
                double rate = 0; int bits = 0;
                auto b = read (r.files[0], rate, bits);
                expectEquals (rate, c.rate);
                expectEquals (bits, c.bits);
                expectEquals (b.getNumChannels(), 2);
                expect (b.getNumSamples() >= (int) (4.0 * c.rate) && b.getNumSamples() < (int) (8.5 * c.rate),
                        "song plus at most the tail: " + juce::String (b.getNumSamples()));
            }
        }

        beginTest ("MP3 export decodes to the song's length");
        {
            auto s = songWith ({ { "Guitar", 220.0 } });
            ExportSettings st;
            st.format = ExportSettings::Format::mp3;
            st.mp3Kbps = 320;
            st.destination = test::tempDir().getChildFile ("song.mp3");
            auto r = exportSong (*s, st);
            expect (r.ok, r.error);
            expect (r.files[0].getSize() > 4 * 320 * 1000 / 8 / 2, "about 320 kbps: " + juce::String (r.files[0].getSize()));
            double rate = 0; int bits = 0;
            auto b = read (r.files[0], rate, bits);
            expectEquals (rate, 48000.0);
            expect (b.getNumSamples() >= 4 * 48000, juce::String (b.getNumSamples()));
            expect (b.getMagnitude (0, b.getNumSamples()) > 0.01f, "not silent");
        }

        beginTest ("whole-song export trims trailing silence; loop export is exact");
        {
            auto s = songWith ({ { "Guitar", 220.0 } });
            ExportSettings st;
            st.normalise = false;
            st.destination = test::tempDir().getChildFile ("whole.wav");
            auto r = exportSong (*s, st);
            double rate = 0; int bits = 0;
            auto b = read (r.files[0], rate, bits);
            expect (b.getNumSamples() < (int) (4.2 * 48000), "no silent tail: " + juce::String (b.getNumSamples()));

            s->setLoopRange ({ te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (2.5) });
            st.loopRegionOnly = true;
            st.destination = test::tempDir().getChildFile ("loop.wav");
            r = exportSong (*s, st);
            expect (r.ok, r.error);
            b = read (r.files[0], rate, bits);
            expectEquals (b.getNumSamples(), (int) (1.5 * 48000));
        }

        beginTest ("normalised export measures -14 LUFS and stays under -1 dBTP");
        {
            auto s = songWith ({ { "Guitar", 220.0 } });
            ExportSettings st;
            st.destination = test::tempDir().getChildFile ("loud.wav");
            auto r = exportSong (*s, st);
            expect (r.ok, r.error);
            expectWithinAbsoluteError (r.loudness.integratedLufs, -14.0, 0.5);
            expect (r.loudness.truePeakDb <= -1.0);
        }

        beginTest ("stems give one file per track, named after it, in a folder that's created");
        {
            auto s = songWith ({ { "Lead: Vocal", 330.0 }, { "Guitar", 220.0 } });
            ExportSettings st;
            st.stems = true;
            st.destination = test::tempDir().getChildFile ("not yet").getChildFile ("My Song.wav");
            auto r = exportSong (*s, st);
            expect (r.ok, r.error);
            expectEquals (r.files.size(), 3);
            auto stems = st.destination.getParentDirectory().getChildFile ("My Song stems");
            expect (stems.getChildFile ("Lead- Vocal.wav").existsAsFile());
            expect (stems.getChildFile ("Guitar.wav").existsAsFile());
        }

        beginTest ("an export without normalising never clips; it says so when it had to step in");
        {
            auto s = songWith ({ { "Guitar", 220.0 }, { "Bass", 110.0 } });
            for (auto* p : s->effectsOn (-1))
                s->removeEffect (*p);
            for (int t = 0; t < 2; ++t)
                s->importAudio (t, test::writeSineWav (test::tempDir().getNonexistentChildFile ("loud", ".wav"), 4.0, 220.0 / (t + 1), 48000.0, 0.95f), {});
            ExportSettings st;
            st.normalise = false;
            st.bitDepth = 24;
            st.destination = test::tempDir().getChildFile ("hot.wav");
            auto r = exportSong (*s, st);
            expect (r.ok, r.error);
            expect (r.warning.isNotEmpty(), "the user is told the mix was too hot");
            double rate = 0; int bits = 0;
            auto b = read (r.files[0], rate, bits);
            expect (b.getMagnitude (0, b.getNumSamples()) <= 1.0f, juce::String (b.getMagnitude (0, b.getNumSamples())));
            expect (r.loudness.truePeakDb <= 0.0, juce::String (r.loudness.truePeakDb));
        }

        beginTest ("stems: same-named tracks don't overwrite each other, and an empty track gives a silent stem");
        {
            auto s = songWith ({ { "Guitar", 220.0 }, { "Guitar", 330.0 } });
            s->addTrack ("Ideas");   // no recordings yet
            ExportSettings st;
            st.stems = true;
            st.destination = test::tempDir().getChildFile ("dupes").getChildFile ("Song.wav");
            auto r = exportSong (*s, st);
            expect (r.ok, r.error);
            expectEquals (r.files.size(), 4);
            auto stems = st.destination.getParentDirectory().getChildFile ("Song stems");
            expect (stems.getChildFile ("Guitar.wav").existsAsFile() && stems.getChildFile ("Guitar 2.wav").existsAsFile());
            double rate = 0; int bits = 0;
            auto mix = read (r.files[0], rate, bits);
            auto empty = read (stems.getChildFile ("Ideas.wav"), rate, bits);
            expectEquals (empty.getNumSamples(), mix.getNumSamples(), "every stem lines up with the mix");
            expect (empty.getMagnitude (0, empty.getNumSamples()) < 0.001f);
        }

        beginTest ("an empty song or a recording session refuses to export");
        {
            ProjectFolder folder;
            ProjectFolder::create (test::tempDir(), "Empty", folder);
            auto s = Session::open (test::engine(), folder);
            ExportSettings st;
            st.destination = test::tempDir().getChildFile ("empty.wav");
            auto r = exportSong (*s, st);
            expect (! r.ok && r.error.isNotEmpty());

            te::test_utilities::EnginePlayer player (test::engine(), { .sampleRate = 48000.0, .blockSize = 256,
                                                                       .inputChannels = 2, .outputChannels = 2,
                                                                       .inputNames = {}, .outputNames = {} });
            auto rec = songWith ({ { "Guitar", 220.0 } });
            rec->addTrack ("Vocal");
            rec->setTrackInput (1, rec->availableInputs()[0]);
            rec->setArmed (1, true);
            rec->toggleRecord();
            player.process (4800);
            r = exportSong (*rec, st);
            expect (! r.ok && r.error.containsIgnoreCase ("recording"), r.error);
            rec->toggleRecord();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        }
    }
};

static ExportTests exportTests;
}
