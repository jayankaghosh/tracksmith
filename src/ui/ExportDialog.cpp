#include "ExportDialog.h"

namespace ts
{
namespace
{
    constexpr int customPreset = 100;
    const int wavDepths[] = { 16, 24, 32 };
    const int flacDepths[] = { 16, 24 };
    const int mp3Rates[] = { 128, 192, 256, 320 };
}

ExportDialog::ExportDialog (Session& s) : session (s), settings (defaultExportSettings (s))
{
    for (auto* c : { &presetBox, &formatBox, &qualityBox, &rateBox, &rangeBox })
    {
        addAndMakeVisible (*c);
        c->setWantsKeyboardFocus (false);
    }

    for (size_t i = 0; i < exportPresets().size(); ++i)
        presetBox.addItem (exportPresets()[i].name, (int) i + 1);
    presetBox.addItem ("Custom", customPreset);
    presetBox.onChange = [this] { if (presetBox.getSelectedId() != customPreset) applyPreset (presetBox.getSelectedId() - 1); };

    formatBox.addItemList ({ "WAV", "MP3", "FLAC" }, 1);
    rateBox.addItemList ({ "44.1 kHz", "48 kHz" }, 1);
    rangeBox.addItem ("Whole song", 1);
    rangeBox.addItem ("Loop region", 2);
    rangeBox.setItemEnabled (2, session.loopRange().getLength() > te::TimeDuration::fromSeconds (0.01));

    auto custom = [this]
    {
        readControls();
        presetBox.setSelectedId (customPreset, juce::dontSendNotification);
        repaint();
    };

    formatBox.onChange = [this, custom] { readControls(); refreshQualityBox(); custom(); };
    for (auto* c : { &qualityBox, &rateBox, &rangeBox })
        c->onChange = custom;

    for (auto* t : { &normaliseToggle, &stemsToggle })
    {
        addAndMakeVisible (*t);
        t->setWantsKeyboardFocus (false);
        t->onClick = custom;
    }

    addAndMakeVisible (fileLabel);
    fileLabel.setColour (juce::Label::backgroundColourId, colours::well);
    fileLabel.setColour (juce::Label::outlineColourId, colours::line);
    fileLabel.setFont (fonts::ui (12.0f));
    fileLabel.setMinimumHorizontalScale (0.6f);

    for (auto* b : { &chooseButton, &exportButton, &revealButton, &closeButton })
    {
        addAndMakeVisible (*b);
        b->setWantsKeyboardFocus (false);
    }

    chooseButton.onClick = [this] { chooseFile(); };
    exportButton.onClick = [this] { startExport(); };
    revealButton.onClick = [this] { if (lastExport.exists()) lastExport.revealToUser(); };
    revealButton.setVisible (false);
    closeButton.onClick = [this]
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (0);
    };

    exportButton.setColour (juce::TextButton::buttonColourId, colours::accent);
    addChildComponent (progressBar);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, colours::accent);
    progressBar.setColour (juce::ProgressBar::backgroundColourId, colours::well);
    presetBox.setSelectedId (1, juce::sendNotificationSync);
    setSize (520, 420);
}

void ExportDialog::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) exportPresets().size()))
        return;

    auto destination = settings.destination;
    auto loop = settings.loopRegionOnly, stems = settings.stems;
    settings = exportPresets()[(size_t) index].settings;
    settings.destination = destination.withFileExtension (ExportSettings::extensionFor (settings.format));
    settings.loopRegionOnly = loop;
    settings.stems = stems;

    formatBox.setSelectedId ((int) settings.format + 1, juce::dontSendNotification);
    rateBox.setSelectedId (settings.sampleRate < 46000.0 ? 1 : 2, juce::dontSendNotification);
    rangeBox.setSelectedId (settings.loopRegionOnly ? 2 : 1, juce::dontSendNotification);
    normaliseToggle.setToggleState (settings.normalise, juce::dontSendNotification);
    stemsToggle.setToggleState (settings.stems, juce::dontSendNotification);
    refreshQualityBox();
    readControls();
    repaint();
}

void ExportDialog::refreshQualityBox()
{
    qualityBox.clear (juce::dontSendNotification);

    if (settings.format == ExportSettings::Format::mp3)
    {
        for (auto k : mp3Rates)
            qualityBox.addItem (juce::String (k) + " kbps", k);
        qualityBox.setSelectedId (settings.mp3Kbps, juce::dontSendNotification);
        return;
    }

    if (settings.format == ExportSettings::Format::flac)
        for (auto d : flacDepths)
            qualityBox.addItem (juce::String (d) + "-bit", d);
    else
        for (auto d : wavDepths)
            qualityBox.addItem (d == 32 ? juce::String ("32-bit float") : juce::String (d) + "-bit", d);

    auto depth = settings.format == ExportSettings::Format::flac ? juce::jlimit (16, 24, settings.bitDepth) : settings.bitDepth;
    qualityBox.setSelectedId (depth, juce::dontSendNotification);

    if (qualityBox.getSelectedId() == 0)
        qualityBox.setSelectedId (24, juce::dontSendNotification);
}

void ExportDialog::readControls()
{
    settings.format = (ExportSettings::Format) juce::jmax (0, formatBox.getSelectedId() - 1);

    if (settings.format == ExportSettings::Format::mp3)
        settings.mp3Kbps = juce::jmax (128, qualityBox.getSelectedId());
    else if (qualityBox.getSelectedId() > 0)
        settings.bitDepth = qualityBox.getSelectedId();

    settings.sampleRate = rateBox.getSelectedId() == 1 ? 44100.0 : 48000.0;
    settings.loopRegionOnly = rangeBox.getSelectedId() == 2;
    settings.normalise = normaliseToggle.getToggleState();
    settings.stems = stemsToggle.getToggleState();
    settings.destination = settings.destination.withFileExtension (ExportSettings::extensionFor (settings.format));
    auto songRoot = session.folder().root;
    fileLabel.setText (settings.destination.isAChildOf (songRoot) ? settings.destination.getRelativePathFrom (songRoot)
                                                                  : settings.destination.getFullPathName(),
                       juce::dontSendNotification);
    fileLabel.setTooltip (settings.destination.getFullPathName());
}

void ExportDialog::chooseFile()
{
    readControls();
    settings.destination.getParentDirectory().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Export as", settings.destination,
                                                   "*" + ExportSettings::extensionFor (settings.format));
    juce::Component::SafePointer<ExportDialog> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                          | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr || fc.getResult() == juce::File())
                                  return;

                              safe->settings.destination = fc.getResult();
                              safe->readControls();
                          });
}

void ExportDialog::startExport()
{
    if (busy)
        return;

    readControls();

    if (session.isRecording())
    {
        setStatus ("Stop recording before exporting.");
        return;
    }

    auto target = settings.destination.getParentDirectory()
                      .getChildFile (safeFileName (settings.destination.getFileNameWithoutExtension()) + ExportSettings::extensionFor (settings.format));

    if (target.existsAsFile())
    {
        juce::Component::SafePointer<ExportDialog> safe (this);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Replace " + target.getFileName() + "?",
                                            "A file with this name is already in that folder.", "Replace", "Cancel", nullptr,
                                            juce::ModalCallbackFunction::create ([safe] (int ok)
                                            {
                                                if (safe != nullptr && ok == 1)
                                                    safe->runExport();
                                            }));
        return;
    }

    runExport();
}

void ExportDialog::runExport()
{
    busy = true;
    exportButton.setEnabled (false);
    revealButton.setVisible (false);
    sharedProgress->store (0.0f);
    progress = 0.0;
    progressBar.setVisible (true);
    setStatus ("Rendering...");
    startTimerHz (20);

    // Rendering reads the song, so it runs here on the message thread; let the status paint first.
    juce::Component::SafePointer<ExportDialog> safe (this);
    juce::Timer::callAfterDelay (30, [safe]
    {
        if (safe == nullptr)
            return;

        auto job = std::make_shared<ExportJob>();
        auto shared = safe->sharedProgress;

        if (! renderForExport (safe->session, safe->settings, *job, [shared] (float p) { shared->store (p); }))
        {
            safe->showResult (job->result);
            return;
        }

        safe->setStatus ("Finishing...");

        // Normalising and encoding touch only the rendered audio, so they run in the background.
        juce::Thread::launch ([safe, job, shared]
        {
            finishExport (*job, [shared] (float p) { shared->store (p); });

            juce::MessageManager::callAsync ([safe, job]
            {
                if (safe != nullptr)
                    safe->showResult (job->result);
            });
        });
    });
}

void ExportDialog::showResult (const ExportResult& result)
{
    busy = false;
    stopTimer();
    progressBar.setVisible (false);
    exportButton.setEnabled (true);

    if (! result.ok)
    {
        setStatus (result.error);
        return;
    }

    lastExport = result.files.getFirst();
    revealButton.setVisible (true);

    auto lufs = result.loudness.integratedLufs;
    auto peak = result.loudness.truePeakDb;
    juce::String text ("Saved " + lastExport.getFileName());
    if (result.files.size() > 1)
        text << " and " << (result.files.size() - 1) << " stems";
    text << ".  Loudness " << (std::isfinite (lufs) ? juce::String (lufs, 1) + " LUFS" : juce::String ("silent"))
         << ", peak " << (std::isfinite (peak) ? juce::String (peak, 1) + " dB" : juce::String ("none")) << ".";

    if (result.warning.isNotEmpty())
        text << "\n" << result.warning;

    setStatus (text, result.warning.isEmpty());
}

void ExportDialog::timerCallback()
{
    progress = (double) sharedProgress->load();
}

void ExportDialog::setStatus (const juce::String& text, bool good)
{
    status = text;
    statusGood = good;
    repaint();
}

void ExportDialog::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    auto r = getLocalBounds().reduced (20, 16);

    auto caption = [&] (juce::Rectangle<int> row, const juce::String& text)
    {
        g.setColour (colours::dim);
        g.setFont (fonts::ui (12.0f, fonts::Weight::medium));
        g.drawText (text, row.removeFromLeft (110), juce::Justification::centredLeft);
    };

    caption (r.removeFromTop (28), "Preset");
    r.removeFromTop (4);

    // The preset's one-line explanation
    auto presetIndex = presetBox.getSelectedId() - 1;
    g.setColour (colours::faint);
    g.setFont (fonts::ui (11.5f));
    auto line = r.removeFromTop (20).withTrimmedLeft (110);
    if (juce::isPositiveAndBelow (presetIndex, (int) exportPresets().size()))
        g.drawText (exportPresets()[(size_t) presetIndex].description, line, juce::Justification::centredLeft, true);
    else
        g.drawText ("Your own settings", line, juce::Justification::centredLeft);

    r.removeFromTop (10);
    for (auto* name : { "Format", "Quality", "Sample rate", "Range" })
    {
        caption (r.removeFromTop (28), name);
        r.removeFromTop (6);
    }

    r.removeFromTop (4 + 24 + 24 + 12);   // the two switches
    caption (r.removeFromTop (28), "Save as");

    auto statusArea = getLocalBounds().reduced (20, 16).removeFromBottom (32 + 8 + 36).removeFromTop (36);
    g.setColour (statusGood ? colours::accent : colours::text);
    g.setFont (fonts::ui (12.0f));
    g.drawFittedText (status, statusArea, juce::Justification::centredLeft, 2);
}

void ExportDialog::resized()
{
    auto r = getLocalBounds().reduced (20, 16);
    auto field = [] (juce::Rectangle<int> row) { return row.withTrimmedLeft (110); };

    presetBox.setBounds (field (r.removeFromTop (28)));
    r.removeFromTop (4 + 20 + 10);

    for (auto* c : { &formatBox, &qualityBox, &rateBox, &rangeBox })
    {
        c->setBounds (field (r.removeFromTop (28)).withWidth (200));
        r.removeFromTop (6);
    }

    r.removeFromTop (4);
    normaliseToggle.setBounds (r.removeFromTop (24));
    stemsToggle.setBounds (r.removeFromTop (24));
    r.removeFromTop (12);

    auto fileRow = field (r.removeFromTop (28));
    chooseButton.setBounds (fileRow.removeFromRight (90));
    fileRow.removeFromRight (8);
    fileLabel.setBounds (fileRow);

    auto buttons = getLocalBounds().reduced (20, 16).removeFromBottom (32);
    closeButton.setBounds (buttons.removeFromRight (90));
    buttons.removeFromRight (8);
    exportButton.setBounds (buttons.removeFromRight (110));
    revealButton.setBounds (buttons.removeFromLeft (130));
    progressBar.setBounds (getLocalBounds().reduced (20, 16).removeFromBottom (32 + 8 + 36).removeFromTop (36).removeFromBottom (6));
}
}
