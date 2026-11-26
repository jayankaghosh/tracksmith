#include "DemoSong.h"
#include "core/Session.h"
#include "core/ProjectFolder.h"
#include "ui/Theme.h"

namespace ts
{
namespace
{
    constexpr double sampleRate = 48000.0, bpm = 118.0;
    constexpr double beat = 60.0 / bpm, bar = beat * 4.0;

    using Voice = std::function<float (double t)>;

    bool writeWav (const juce::File& file, double seconds, const Voice& voice)
    {
        auto n = (int) (seconds * sampleRate);
        juce::AudioBuffer<float> buffer (1, n);

        for (int i = 0; i < n; ++i)
            buffer.setSample (0, i, juce::jlimit (-1.0f, 1.0f, voice (i / sampleRate)));

        file.deleteFile();
        std::unique_ptr<juce::OutputStream> out (file.createOutputStream());

        if (out == nullptr)
            return false;

        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                                                                .withNumChannels (1)
                                                                                .withBitsPerSample (24));
        return writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, n);
    }

    float noise (double t)
    {
        auto x = std::sin (t * 12345.678 * 91.7) * 43758.5453;
        return (float) (2.0 * (x - std::floor (x)) - 1.0);
    }

    float drums (double t)
    {
        auto inBeat = std::fmod (t, beat), inEighth = std::fmod (t, beat * 0.5);
        auto beatIndex = (int) (t / beat) % 4;
        float s = 0.0f;

        if (beatIndex == 0 || beatIndex == 2)    // kick
            s += 0.9f * (float) (std::exp (-inBeat * 18.0) * std::sin (2.0 * juce::MathConstants<double>::pi * (50.0 + 90.0 * std::exp (-inBeat * 30.0)) * inBeat));
        else                                      // snare
            s += 0.55f * (float) std::exp (-inBeat * 22.0) * noise (t);

        s += 0.18f * (float) std::exp (-inEighth * 60.0) * noise (t + 1.0); // hats
        return s;
    }

    float bass (double t)
    {
        static const double notes[] = { 55.0, 55.0, 65.4, 49.0 };
        auto f = notes[(int) (t / bar) % 4];
        auto inBeat = std::fmod (t, beat);
        auto env = 0.55 + 0.35 * std::exp (-inBeat * 6.0);
        auto ph = 2.0 * juce::MathConstants<double>::pi * f * t;
        return (float) (0.6 * env * (std::sin (ph) + 0.3 * std::sin (2.0 * ph)));
    }

    float guitar (double t)
    {
        auto inHalf = std::fmod (t, beat * 0.5);
        auto f = 110.0 * (((int) (t / bar) % 2) == 0 ? 1.0 : 1.335);
        auto ph = std::fmod (f * t, 1.0);
        auto saw = (float) (2.0 * ph - 1.0) + 0.6f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * f * 1.5 * t);
        return 0.42f * (float) (0.25 + 0.75 * std::exp (-inHalf * 9.0)) * saw;
    }

    Voice singer (double baseHz, double phraseBeats, double restBeats)
    {
        return [=] (double t)
        {
            auto cycle = (phraseBeats + restBeats) * beat;
            auto pos = std::fmod (t, cycle);

            if (pos > phraseBeats * beat)
                return 0.0f;

            auto shape = std::sin (juce::MathConstants<double>::pi * pos / (phraseBeats * beat));
            auto syllable = 0.65 + 0.35 * std::abs (std::sin (juce::MathConstants<double>::pi * pos / (beat * 0.5)));
            auto vib = 1.0 + 0.012 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t);
            auto ph = 2.0 * juce::MathConstants<double>::pi * baseHz * vib * t;
            auto tone = std::sin (ph) + 0.5 * std::sin (2.0 * ph) + 0.25 * std::sin (3.0 * ph);
            return (float) (0.45 * std::pow (shape, 0.6) * syllable * tone);
        };
    }
}

juce::File buildDemoSong (te::Engine& engine, const juce::File& parentDir)
{
    parentDir.createDirectory();
    parentDir.getChildFile (juce::String ("Late Night Demo") + ProjectFolder::folderExtension).deleteRecursively();

    ProjectFolder folder;

    if (! ProjectFolder::create (parentDir, "Late Night Demo", folder).wasOk())
        return {};

    auto audio = folder.audioDir();
    struct Part { const char* file; double seconds; Voice voice; };
    const Part parts[] = { { "drums.wav",   bar * 4.0,  drums },
                           { "bass.wav",    bar * 8.0,  bass },
                           { "guitar.wav",  bar * 12.0, guitar },
                           { "vocal.wav",   bar * 7.5,  singer (220.0, 6.0, 2.0) },
                           { "harmony.wav", bar * 4.0,  singer (277.0, 3.5, 0.5) } };

    for (auto& p : parts)
        if (! writeWav (audio.getChildFile (p.file), p.seconds, p.voice))
            return {};

    auto session = Session::open (engine, folder);

    if (session == nullptr)
        return {};

    session->setTempo (bpm);
    const char* names[] = { "Drums", "Bass DI", "Guitar", "Lead vocal", "Harmony" };
    const int colourIndex[] = { 3, 2, 0, 1, 4 };

    for (int i = 0; i < 5; ++i)
        if (auto* t = session->addTrack (names[i]))
            t->setColour (colours::trackColour (colourIndex[i]));

    auto at = [] (double bars) { return te::TimePosition::fromSeconds (bars * bar); };
    auto place = [&] (int track, const char* file, double startBar, const char* name)
    {
        if (auto* c = session->importAudio (track, audio.getChildFile (file), at (startBar)))
        {
            c->setName (name);
            return (te::Clip*) c;
        }
        return (te::Clip*) nullptr;
    };

    place (0, "drums.wav", 0, "Rock groove");
    place (0, "drums.wav", 4, "Rock groove");
    place (0, "drums.wav", 8, "Rock groove");
    place (0, "drums.wav", 12, "Rock groove fill");
    place (1, "bass.wav", 0, "Bass take 3");
    place (1, "bass.wav", 8, "Bass take 3");

    if (auto* riff = place (2, "guitar.wav", 0, "Riff (crunch)"))
        session->setClipFades (*riff, te::TimeDuration::fromSeconds (bar * 0.6), te::TimeDuration::fromSeconds (beat));

    place (3, "vocal.wav", 0, "Vocal take 5");
    place (3, "vocal.wav", 8, "Vocal take 2");
    place (4, "harmony.wav", 4, "Harmony");
    place (4, "harmony.wav", 12, "Harmony");

    session->applyChain (2, "Electric Crunch");
    session->applyChain (3, "Vocal");
    session->addEffect (4, "reverb");
    session->addEffect (4, "delay");

    const float volumes[] = { -2.6f, -4.6f, -3.6f, -1.9f, -7.8f }, pans[] = { 0.0f, -0.1f, -0.35f, 0.05f, 0.4f };
    const float reverb[] = { -60.0f, -60.0f, -14.0f, -9.0f, -6.0f }, delay[] = { -60.0f, -60.0f, -60.0f, -16.0f, -12.0f };

    for (int i = 0; i < 5; ++i)
    {
        if (auto* v = session->track (i)->getVolumePlugin())
        {
            v->setVolumeDb (volumes[i]);
            v->setPan (pans[i]);
        }

        session->setSendLevel (i, 0, reverb[i]);
        session->setSendLevel (i, 1, delay[i]);
    }

    session->setMetronome (true);
    session->setCountIn (te::Edit::CountIn::oneBar);

    session->addMarker (at (0), "Verse 2");
    session->addMarker (at (4), "Chorus");
    session->addMarker (at (12), "Bridge");
    session->setLoopRange ({ at (4), at (8) });
    session->setLooping (true);
    session->save();
    return folder.root;
}
}
