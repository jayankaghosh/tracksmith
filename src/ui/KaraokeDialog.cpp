#include "KaraokeDialog.h"

#if JUCE_MAC
 #include <pthread/qos.h>
#endif

namespace ts
{
KaraokeDialog::KaraokeDialog (juce::File s, juce::File backing, juce::File vocals) : song (std::move (s))
{
    addAndMakeVisible (bar);
    bar.setColour (juce::ProgressBar::foregroundColourId, colours::accent);
    bar.setColour (juce::ProgressBar::backgroundColourId, colours::raised);
    addAndMakeVisible (cancelButton);
    cancelButton.onClick = [st = state, this] { st->cancelled = true; cancelButton.setEnabled (false); };
    setSize (460, 170);

    // The worker owns its state, so the window can close without waiting for it.
    std::thread ([st = state, file = song, backing, vocals]
    {
       #if JUCE_MAC
        pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);   // below the audio engine, always
       #endif

        try
        {
            juce::String error;
            auto model = VocalSeparator::loadModel (VocalSeparator::modelFile(), error);

            if (model == nullptr)
            {
                st->result = { false, error.isNotEmpty() ? error : juce::String ("The vocal model couldn't be loaded.") };
            }
            else if (! st->cancelled)
            {
                st->stage = 1;
                st->result = separateSongFile (file, backing, vocals, model, [st] (float p)
                {
                    st->fraction = p;
                    return ! st->cancelled.load();
                });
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
            backing.deleteFile();
            vocals.deleteFile();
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
    repaint();

    if (! state->done)
        return;

    stopTimer();

    if (onFinished)
        onFinished (state->result);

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
    g.drawText ("Taking the vocals out of " + song.getFileNameWithoutExtension(), r.removeFromTop (22), juce::Justification::centredLeft, true);
    g.setColour (colours::dim);
    g.setFont (fonts::ui (12.0f));
    g.drawFittedText (state->stage == 0 ? juce::String ("Loading the vocal model...")
                                        : juce::String ("Separating: roughly a quarter to half of the song's length. ")
                                              + juce::String (juce::roundToInt (state->fraction.load() * 100.0f)) + "%",
                      r.removeFromTop (40), juce::Justification::topLeft, 2);
}
}
