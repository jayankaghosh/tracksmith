#pragma once

#include "Widgets.h"
#include "core/LatencyProbe.h"
#include "core/Session.h"

namespace ts
{
/** Measures the interface's real round-trip delay and corrects recordings to match. */
class CalibrationDialog : public juce::Component
{
public:
    CalibrationDialog (Session&, std::function<void (const juce::String&)> showMessage);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void startMeasuring();
    void apply();
    static int positionOf (int deviceChannel, const juce::BigInteger& active);

    Session& session;
    std::function<void (const juce::String&)> showMessage;
    juce::ComboBox outputBox, inputBox;
    juce::TextButton startButton { "Measure" }, applyButton { "Apply" };
    juce::Label offsetCaption, offsetValue;
    std::unique_ptr<LatencyProbe> probe;
    juce::String status { "Connect one of the two ways below, then press Measure." };
    std::optional<int> measured;
};
}
