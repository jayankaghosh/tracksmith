#include "TestHelpers.h"
#include "karaoke/Transcriber.h"

namespace ts
{
/** Lyrics by listening: Whisper writes down what is sung, with times, when no lyrics are found. */
struct TranscriberTests : juce::UnitTest
{
    TranscriberTests() : juce::UnitTest ("Transcriber", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("the words of a voice are written down, line by line, in time");
        {
            auto model = juce::File (TS_WHISPER_TEST_MODEL);

            if (! Transcriber::isBuiltIn() || ! model.existsAsFile())
            {
                logMessage ("Whisper isn't in this build or its model isn't downloaded: skipped");
                return;
            }

            auto speech = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tracksmith-whisper-voice.wav");
            juce::ChildProcess say;

            if (! say.start (juce::StringArray { "/usr/bin/say", "-o", speech.getFullPathName(), "--file-format=WAVE", "--data-format=LEI16@44100",
                                                 "The quick brown fox jumps over the lazy dog. Wise men say only fools rush in." })
                || ! say.waitForProcessToFinish (30000) || ! speech.existsAsFile())
            {
                logMessage ("no speech voice on this Mac: skipped");
                return;
            }

            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (speech));
            juce::AudioBuffer<float> voice (1, (int) reader->lengthInSamples + 44100 * 2);
            voice.clear();
            reader->read (&voice, 0, (int) reader->lengthInSamples, 0, true, false);
            reader = nullptr;
            speech.deleteFile();

            // Two seconds into the "song", the singing starts.
            juce::AudioBuffer<float> song (1, voice.getNumSamples() + 88200);
            song.clear();
            song.copyFrom (0, 88200, voice, 0, 0, voice.getNumSamples());

            juce::String error, language;
            auto lines = Transcriber::transcribe (song, 44100.0, model, {}, [] (float) { return true; }, language, error);
            expect (lines.has_value(), error);

            if (! lines)
                return;

            juce::String all;
            for (auto& l : *lines) all << l.text << " ";
            logMessage ("heard (" + language + "): " + all);

            expect (all.containsIgnoreCase ("quick brown fox"), all);
            expect (all.containsIgnoreCase ("fools rush in"), all);
            expectEquals (language, juce::String ("en"));
            expect (lines->front().time > 1.5 && lines->front().time < 3.0, "starts where the voice does: " + juce::String (lines->front().time));

            for (size_t i = 1; i < lines->size(); ++i)
                expect ((*lines)[i].time >= (*lines)[i - 1].time, "in order");

            // Stopping part-way gives nothing.
            auto stopped = Transcriber::transcribe (song, 44100.0, model, {}, [] (float) { return false; }, language, error);
            expect (! stopped.has_value());
        }
    }
};

static TranscriberTests transcriberTests;
}
