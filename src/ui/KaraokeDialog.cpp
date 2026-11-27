#include "KaraokeDialog.h"

namespace ts
{
KaraokeDialog::KaraokeDialog (juce::File s, juce::File workFolder) : song (std::move (s))
{
    workFolder.createDirectory();
    backing = workFolder.getNonexistentChildFile ("karaoke-backing", ".wav", false);
    vocals = workFolder.getNonexistentChildFile ("karaoke-vocals", ".wav", false);

    addAndMakeVisible (bar);
    bar.setColour (juce::ProgressBar::foregroundColourId, colours::accent);
    bar.setColour (juce::ProgressBar::backgroundColourId, colours::raised);
    addAndMakeVisible (cancelButton);
    cancelButton.onClick = [this] { cancelled = true; cancelButton.setEnabled (false); };
    setSize (460, 170);

    worker = std::thread ([this]
    {
        juce::String error;
        auto model = VocalSeparator::loadModel (VocalSeparator::modelFile(), error);

        if (model == nullptr)
        {
            result = { false, error.isNotEmpty() ? error : juce::String ("The vocal model couldn't be loaded.") };
        }
        else
        {
            stage = 1;
            result = separateSongFile (song, backing, vocals, model, [this] (float p)
            {
                fraction = p;
                return ! cancelled.load();
            });

            if (cancelled)
                result = { false, "Stopped." };
        }

        done = true;
    });

    startTimerHz (10);
}

KaraokeDialog::~KaraokeDialog()
{
    cancelled = true;

    if (worker.joinable())
        worker.join();   // the model finishes the chunk it is on (a second or two)
}

void KaraokeDialog::timerCallback()
{
    progress = stage == 0 ? -1.0 : (double) fraction.load();   // -1 shows a busy bar while the model loads
    repaint();

    if (! done)
        return;

    stopTimer();

    if (worker.joinable())
        worker.join();

    if (! result.ok)
    {
        backing.deleteFile();
        vocals.deleteFile();
    }

    if (onFinished)
        onFinished (result, backing, vocals);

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
    g.drawFittedText (stage == 0 ? juce::String ("Loading the vocal model...")
                                 : juce::String ("Separating: about a quarter of the song's length on this Mac. ")
                                       + juce::String (juce::roundToInt (fraction.load() * 100.0f)) + "%",
                      r.removeFromTop (40), juce::Justification::topLeft, 2);
}
}
