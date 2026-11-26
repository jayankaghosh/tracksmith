#pragma once

#include "Widgets.h"
#include "core/Exporter.h"

namespace ts
{
/** Export the song: a preset for the usual jobs, or format, quality, rate, range, stems and loudness by hand. */
class ExportDialog : public juce::Component,
                     private juce::Timer
{
public:
    explicit ExportDialog (Session&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void applyPreset (int index);
    void refreshQualityBox();
    void readControls();
    void chooseFile();
    void startExport();
    void runExport();
    void setStatus (const juce::String&, bool good = false);
    void showResult (const ExportResult&);
    void timerCallback() override;

    Session& session;
    ExportSettings settings;

    juce::ComboBox presetBox, formatBox, qualityBox, rateBox, rangeBox;
    juce::ToggleButton normaliseToggle { "Make it as loud as Instagram and streaming expect (-14 LUFS)" },
                       stemsToggle { "Also save each track on its own (stems)" };
    juce::Label fileLabel;
    juce::TextButton chooseButton { "Change..." }, exportButton { "Export" }, revealButton { "Show in Finder" }, closeButton { "Close" };
    juce::String status;
    bool statusGood = false, busy = false;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastExport;
    double progress = 0.0;
    std::shared_ptr<std::atomic<float>> sharedProgress = std::make_shared<std::atomic<float>> (0.0f);
    juce::ProgressBar progressBar { progress };
};
}
