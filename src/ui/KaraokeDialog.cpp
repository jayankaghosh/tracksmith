#include "KaraokeDialog.h"

#include "core/ThreadPriority.h"
#include "core/ProjectFolder.h"
#include "karaoke/SongDownload.h"

namespace ts
{
KaraokeDialog::KaraokeDialog (juce::File song, juce::File audioDir)
    : title ("Taking the vocals out of " + song.getFileNameWithoutExtension())
{
    start ({}, {}, song, audioDir);
}

KaraokeDialog::KaraokeDialog (juce::String link, juce::File downloadFolder, juce::File audioDir)
    : title ("Getting the song from " + (recogniseLink (link) ? recogniseLink (link)->source : juce::String ("the link")))
{
    state->stage = -1;
    start (link, downloadFolder, {}, audioDir);
}

void KaraokeDialog::start (juce::String link, juce::File downloadFolder, juce::File song, juce::File audioDir)
{
    addAndMakeVisible (bar);
    bar.setColour (juce::ProgressBar::foregroundColourId, colours::accent);
    bar.setColour (juce::ProgressBar::backgroundColourId, colours::raised);
    addAndMakeVisible (cancelButton);
    cancelButton.onClick = [st = state, this] { st->cancelled = true; cancelButton.setEnabled (false); };
    setSize (460, 170);
    state->song = song;   // set before the worker starts: the timer reads it

    // The worker owns its state, so the window can close without waiting for it.
    std::thread ([st = state, link, downloadFolder, song, audioDir]
    {
        runBelowAudio();   // below the audio engine, always

        try
        {
            if (link.isNotEmpty())
            {
                auto got = downloadSong (link, downloadFolder, [st] (float p) { st->fraction = p; return ! st->cancelled.load(); });
                st->song = got.file;

                if (! got.file.existsAsFile())
                    st->result = { false, got.error.isNotEmpty() ? "Couldn't get the song: " + got.error : juce::String ("Couldn't get the song.") };

                st->fraction = 0.0f;
                st->stage = 0;
            }

            if (st->song.existsAsFile() && ! st->cancelled)
            {
                auto name = ProjectFolder::sanitiseName (st->song.getFileNameWithoutExtension()).substring (0, 80);
                st->backing = audioDir.getNonexistentChildFile (name + " (backing)", ".wav", false);
                st->vocals = audioDir.getNonexistentChildFile (name + " (vocals)", ".wav", false);

                juce::String error;
                auto model = VocalSeparator::loadModel (VocalSeparator::modelFile(), error);

                if (model == nullptr)
                {
                    st->result = { false, error.isNotEmpty() ? error : juce::String ("The vocal model couldn't be loaded.") };
                }
                else if (! st->cancelled)
                {
                    st->stage = 1;
                    st->result = separateSongFile (st->song, st->backing, st->vocals, model, [st] (float p)
                    {
                        st->fraction = p;
                        return ! st->cancelled.load();
                    });
                }
            }
        }
        catch (...)
        {
            st->result = { false, "Something went wrong while separating the song." };
        }

        if (st->cancelled)
            st->result = { false, "Stopped." };

        if (! st->result.ok)
        {
            st->backing.deleteFile();
            st->vocals.deleteFile();
        }

        st->done = true;
    }).detach();

    startTimerHz (10);
}

KaraokeDialog::~KaraokeDialog()
{
    state->cancelled = true;   // the worker notices at its next chunk and tidies up after itself
}

void KaraokeDialog::timerCallback()
{
    progress = state->stage == 0 ? -1.0 : (double) state->fraction.load();   // -1: a busy bar while the model loads
    if (state->stage >= 0 && state->song.existsAsFile())
        title = "Taking the vocals out of " + state->song.getFileNameWithoutExtension();
    repaint();

    if (! state->done)
        return;

    stopTimer();

    if (onFinished)
        onFinished (state->result, state->song, state->backing, state->vocals);

    if (auto* window = findParentComponentOfClass<juce::DialogWindow>())
        window->exitModalState (0);
}

void KaraokeDialog::resized()
{
    auto r = getLocalBounds().reduced (20);
    cancelButton.setBounds (r.removeFromBottom (28).removeFromRight (90));
    r.removeFromBottom (12);
    bar.setBounds (r.removeFromBottom (16));
}

void KaraokeDialog::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    auto r = getLocalBounds().reduced (20);
    g.setColour (colours::text);
    g.setFont (fonts::ui (14.0f, fonts::Weight::semibold));
    g.drawText (title, r.removeFromTop (22), juce::Justification::centredLeft, true);
    g.setColour (colours::dim);
    g.setFont (fonts::ui (12.0f));
    g.drawFittedText (state->stage < 0 ? "Downloading the audio... " + juce::String (juce::roundToInt (state->fraction.load() * 100.0f)) + "%"
                      : state->stage == 0 ? juce::String ("Loading the vocal model...")
                                        : juce::String ("Separating: roughly a quarter to half of the song's length. ")
                                              + juce::String (juce::roundToInt (state->fraction.load() * 100.0f)) + "%",
                      r.removeFromTop (40), juce::Justification::topLeft, 2);
}
}
