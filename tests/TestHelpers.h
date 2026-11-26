#pragma once

#include <JuceHeader.h>
#include "core/EngineSetup.h"

namespace ts::test
{
/** A fresh, empty directory that is deleted when the test program exits. */
inline juce::File tempDir()
{
    struct Cleaner
    {
        juce::Array<juce::File> dirs;
        ~Cleaner() { for (auto& d : dirs) d.deleteRecursively(); }
    };
    static Cleaner cleaner;

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile ("tracksmith-tests")
                   .getNonexistentChildFile ("run", {}, false);
    dir.createDirectory();
    cleaner.dirs.add (dir);
    return dir;
}

/** Writes a mono 24-bit sine WAV and returns the file. */
inline juce::File writeSineWav (const juce::File& dest, double seconds, double hz,
                                double sampleRate, float gain = 0.5f, int numChannels = 1)
{
    dest.deleteFile();
    auto numSamples = (int) std::lround (seconds * sampleRate);
    juce::AudioBuffer<float> buffer (numChannels, numSamples);

    for (int ch = 0; ch < numChannels; ++ch)
        for (int i = 0; i < numSamples; ++i)
            buffer.setSample (ch, i, gain * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sampleRate));

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (new juce::FileOutputStream (dest),
                                                                          sampleRate, (unsigned int) numChannels,
                                                                          24, {}, 0));
    jassert (writer != nullptr);
    writer->writeFromAudioSampleBuffer (buffer, 0, numSamples);
    return dest;
}

/** Length in seconds and absolute peak of an audio file. */
struct AudioInfo { double seconds = 0; float peak = 0; double sampleRate = 0; juce::int64 numSamples = 0; };

inline AudioInfo readInfo (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));

    if (reader == nullptr)
        return {};

    AudioInfo info;
    info.sampleRate = reader->sampleRate;
    info.numSamples = reader->lengthInSamples;
    info.seconds = (double) reader->lengthInSamples / reader->sampleRate;

    juce::Range<float> ranges[8];
    auto nch = juce::jmin (8, (int) reader->numChannels);
    reader->readMaxLevels (0, reader->lengthInSamples, ranges, nch);

    for (int i = 0; i < nch; ++i)
        info.peak = juce::jmax (info.peak, std::abs (ranges[i].getStart()), std::abs (ranges[i].getEnd()));

    return info;
}

/** Cuts a file down to the given number of bytes. */
inline void truncateFile (const juce::File& f, juce::int64 newSize)
{
    juce::FileOutputStream out (f);
    out.setPosition (newSize);
    out.truncate();
}

/** One engine shared by all tests (creating many engines is slow). */
inline std::unique_ptr<tracktion::Engine>& engineHolder()
{
    static std::unique_ptr<tracktion::Engine> e;
    return e;
}

inline tracktion::Engine& engine()
{
    auto& e = engineHolder();

    if (e == nullptr)
        e = ts::createEngine ("TracksmithTests", false); // never the real interface

    return *e;
}
}
