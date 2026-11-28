#include "TransportBar.h"
#include "core/Format.h"

namespace ts
{
TransportBar::TransportBar (Session& s) : session (s)
{
    for (auto* b : { &toStart, &stopButton, &playButton, &recordButton, &settingsButton, &loopButton, &punchButton })
        addAndMakeVisible (b);

    loopButton.onClick = [this] { session.setLooping (! session.looping()); };
    punchButton.onClick = [this] { session.setPunch (! session.punch()); };

    // Buttons never keep keyboard focus, so Return and Space always reach the shortcuts.
    tapButton.setWantsKeyboardFocus (false);

    addAndMakeVisible (tapButton);
    tapButton.getProperties().set ("chip", true);
    tapButton.setColour (juce::TextButton::buttonColourId, colours::raised2);
    tapButton.setColour (juce::TextButton::textColourOffId, colours::dim);
    tapButton.setTooltip ("Tap in time to set the tempo");
    tapButton.onClick = [this]
    {
        auto now = juce::Time::getMillisecondCounterHiRes() / 1000.0;

        if (! tapTimes.isEmpty() && now - tapTimes.getLast() > 2.0)
            tapTimes.clear();

        tapTimes.add (now);

        while (tapTimes.size() > 5)
            tapTimes.remove (0);

        if (tapTimes.size() >= 3)
            session.setTempo (60.0 * (tapTimes.size() - 1) / (tapTimes.getLast() - tapTimes.getFirst()));
    };

    // Click: the metronome. The count-in shows inside the pill; clicking it (or right-clicking
    // anywhere on the pill) opens the count-in and volume menu.
    addAndMakeVisible (clickPill);
    clickPill.setClickingTogglesState (false);
    clickPill.setTooltip ("Metronome (K). Click the count-in to change it, right-click for volume.");
    clickPill.onClick = [this]
    {
        auto at = clickPill.getMouseXYRelative();

        if (clickPill.lastClickModifiers().isPopupMenu() || clickPill.detailArea().contains (at))
            showClickMenu();
        else
            session.setMetronome (! session.metronome());
    };

    addAndMakeVisible (outputMeter);

    if (auto* lm = session.masterMeter())
        outputMeter.attach (&lm->measurer, lm);

    addAndMakeVisible (hearYourself);
    hearYourself.setTooltip ("Hear your interface's inputs live while you play or sing, with or without a track. Armed tracks are heard with their effects. Use headphones: on a computer's own speakers only armed tracks are heard, to avoid feedback.");
    hearYourself.setToggleState (session.liveMonitoring(), juce::dontSendNotification);
    hearYourself.onClick = [this]
    {
        session.setLiveMonitoring (hearYourself.getToggleState());
        if (onHearYourselfChanged) onHearYourselfChanged (hearYourself.getToggleState());
    };

    toStart.onClick      = [this] { session.setPosition (te::TimePosition()); };
    playButton.onClick   = [this] { session.togglePlay(); };
    stopButton.onClick   = [this] { session.stop(); session.setPosition (te::TimePosition()); };
    recordButton.onClick = [this] { if (onRecordPressed) onRecordPressed(); };
    settingsButton.onClick = [this] { if (onSettingsPressed) onSettingsPressed(); };

    startTimerHz (30);
    timerCallback();
}

void TransportBar::resized()
{
    auto r = getLocalBounds().reduced (16, 0);
    auto narrow = getWidth() < 1280, tight = getWidth() < 1180;
    clickPill.setCompact (tight);
    hearYourself.setCompact (tight);

    brandArea = r.removeFromLeft (tight ? 112 : narrow ? 132 : 172);
    r.removeFromLeft (10);

    constexpr int button = 34, gapX = 2;
    auto groupWidth = 6 * button + 5 * gapX + 6;
    transportGroup = r.removeFromLeft (groupWidth).withSizeKeepingCentre (groupWidth, 40);
    auto g = transportGroup.reduced (3);

    for (auto* b : { &toStart, &stopButton, &playButton, &recordButton, &loopButton, &punchButton })
    {
        b->setBounds (g.removeFromLeft (button));
        g.removeFromLeft (gapX);
    }

    r.removeFromLeft (12);

    // One display: bar (large), time, tempo (with Tap) and signature, divided by hairlines.
    auto barWidth = narrow ? 118 : 146, clockWidth = narrow ? 0 : 100;
    displayArea = r.removeFromLeft (barWidth + clockWidth + 110 + 54).withSizeKeepingCentre (barWidth + clockWidth + 110 + 54, 42);
    auto d = displayArea;
    barCell = d.removeFromLeft (barWidth);
    clockCell = d.removeFromLeft (clockWidth);
    tempoArea = d.removeFromLeft (110);
    timeSigArea = d;
    tapButton.setBounds (tempoArea.withTrimmedLeft (tempoArea.getWidth() - 36).withTrimmedRight (8)
                                  .withSizeKeepingCentre (28, 16).translated (0, 6));

    r.removeFromLeft (12);
    clickPill.setBounds (r.removeFromLeft (clickPill.idealWidth()).withSizeKeepingCentre (clickPill.idealWidth(), 30));
    r.removeFromLeft (8);
    auto hearWidth = hearYourself.idealWidth();
    hearYourself.setBounds (r.removeFromLeft (hearWidth).withSizeKeepingCentre (hearWidth, 30));

    settingsButton.setBounds (r.removeFromRight (32).withSizeKeepingCentre (32, 30));
    r.removeFromRight (tight ? 6 : 12);
    lufsArea = r.removeFromRight (56);
    r.removeFromRight (10);
    outputMeter.setBounds (r.removeFromRight (12).withSizeKeepingCentre (12, 30));
    r.removeFromRight (tight ? 4 : 12);
    statusArea = r.removeFromRight (juce::jlimit (0, 280, r.getWidth() - 4));
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::line);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    // Brand: logo, song name and format
    auto brand = brandArea;
    auto logoBox = brand.removeFromLeft (28).withSizeKeepingCentre (28, 28).toFloat();
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (logoBox, 7.0f);
        g.reduceClipRegion (clip);
        g.drawImage (logoImage(), logoBox, juce::RectanglePlacement::fillDestination);
    }
    brand.removeFromLeft (10);
    g.setColour (colours::text);
    g.setFont (fonts::ui (13.5f, fonts::Weight::semibold));
    g.drawText (songName + (unsaved ? juce::String (juce::CharPointer_UTF8 (" \xe2\x80\xa2")) : juce::String()),
                brand.withTrimmedBottom (getHeight() / 2 - 1), juce::Justification::bottomLeft, true);
    g.setColour (colours::faint);
    g.setFont (fonts::ui (11.0f));
    g.drawText (songInfo, brand.withTrimmedTop (getHeight() / 2 + 2), juce::Justification::topLeft, true);

    // Transport group
    g.setColour (colours::well);
    g.fillRoundedRectangle (transportGroup.toFloat(), 9.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (transportGroup.toFloat().reduced (0.5f), 9.0f, 1.0f);

    // Display panel
    g.setColour (colours::well);
    g.fillRoundedRectangle (displayArea.toFloat(), 9.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (displayArea.toFloat().reduced (0.5f), 9.0f, 1.0f);

    for (auto x : { clockCell.getX(), tempoArea.getX(), timeSigArea.getX() })
        if (x > barCell.getX() && x < displayArea.getRight())
            g.drawVerticalLine (x, (float) displayArea.getY() + 1.0f, (float) displayArea.getBottom() - 1.0f);

    auto cell = [&] (juce::Rectangle<int> area, const juce::String& key, const juce::String& value, juce::Font font, juce::Colour colour)
    {
        if (area.getWidth() <= 0)
            return;

        auto inner = area.reduced (12, 5);
        g.setColour (colours::faint);
        g.setFont (fonts::caps (8.5f));
        g.drawText (key.toUpperCase(), inner.removeFromTop (11), juce::Justification::centredLeft);
        g.setColour (colour);
        g.setFont (font);
        g.drawText (value, inner, juce::Justification::centredLeft, false);
    };

    auto barColour = countingIn ? colours::accent : session.isRecording() ? colours::record : colours::text;
    cell (barCell, countingIn ? "Count-in" : "Bar", bars, fonts::mono (countingIn ? 15.0f : 19.0f), barColour);
    cell (clockCell, pausedCount > 0 ? juce::String (pausedCount) + " fx paused" : juce::String ("Time"), clock, fonts::mono (13.5f, fonts::Weight::medium), colours::dim);
    cell (tempoArea, "Tempo", tempo, fonts::mono (14.0f), colours::text);
    cell (timeSigArea, "Sig", timeSig, fonts::mono (14.0f), colours::text);

    // Device status: green dot, device and latency
    auto bluetooth = isLikelyBluetooth (deviceText);
    auto shortText = deviceName.isEmpty() ? juce::String ("No audio device")
                                          : deviceName + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + latencyText;
    auto statusText = juce::GlyphArrangement::getStringWidthInt (fonts::ui (11.5f), shortText) + 14 <= statusArea.getWidth()
                        ? shortText : latencyText;

    if (statusArea.getWidth() >= 8 && statusArea.getWidth() <= 40)
    {
        // No room for words: keep the status dot (the tooltip has the details).
        g.setColour (deviceName.isEmpty() ? colours::record : bluetooth ? colours::meterHi : colours::ok);
        g.fillEllipse ((float) statusArea.getRight() - 6.0f, (float) statusArea.getCentreY() - 3.0f, 6.0f, 6.0f);
    }
    else if (statusArea.getWidth() > 40)
    {
        auto textWidth = juce::GlyphArrangement::getStringWidthInt (fonts::ui (11.5f), statusText);
        g.setColour (deviceName.isEmpty() ? colours::record : bluetooth ? colours::meterHi : colours::ok);
        g.fillEllipse ((float) (statusArea.getRight() - textWidth - 13), (float) statusArea.getCentreY() - 3.0f, 6.0f, 6.0f);
        g.setColour (bluetooth ? colours::meterHi : colours::dim);
        g.setFont (fonts::ui (11.5f));
        g.drawText (statusText, statusArea, juce::Justification::centredRight, true);
    }

    // Loudness: short-term while playing (the song's integrated reading is in the tooltip)
    {
        auto st = loudness.shortTerm;
        auto value = std::isfinite (st) && st > -70.0 ? juce::String (st, 1) : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
        g.setColour (std::isfinite (st) && st > -9.0 ? colours::meterHi : colours::text);
        g.setFont (fonts::mono (16.0f));
        g.drawText (value, lufsArea.withTrimmedBottom (getHeight() / 2 - 4), juce::Justification::centredBottom);
        g.setColour (colours::faint);
        g.setFont (fonts::caps (8.5f));
        g.drawText ("LUFS", lufsArea.withTrimmedTop (getHeight() / 2 + 5), juce::Justification::centredTop);
    }
}

void TransportBar::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (tempoArea.contains (e.getPosition()) ? juce::MouseCursor::UpDownResizeCursor
                    : timeSigArea.contains (e.getPosition()) || statusArea.contains (e.getPosition()) || lufsArea.contains (e.getPosition())
                       || brandArea.contains (e.getPosition())
                        ? juce::MouseCursor::PointingHandCursor
                    : juce::MouseCursor::NormalCursor);
}

juce::String TransportBar::getTooltip()
{
    if (lufsArea.contains (getMouseXYRelative()))
        return lufsTooltip;

    if (brandArea.contains (getMouseXYRelative()))
        return "Click to rename the song";

    return juce::SettableTooltipClient::getTooltip();
}

void TransportBar::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == this && brandArea.contains (e.getPosition()) && onSongNamePressed)
    {
        onSongNamePressed();
        return;
    }

    if (e.eventComponent == this && lufsArea.contains (e.getPosition()))
    {
        session.resetLoudness();
        return;
    }

    if (tempoArea.contains (e.getPosition()) && ! session.isRecording())
    {
        dragStartBpm = session.edit().tempoSequence.getBpmAt ({});
        draggingTempo = true;
        session.beginGesture ("Tempo");
    }
}

void TransportBar::mouseDrag (const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
        return;

    if (! draggingTempo)
        return;

    // Up is faster; Shift for fine steps.
    auto perPixel = e.mods.isShiftDown() ? 0.05 : 0.5;
    session.setTempo (std::round ((dragStartBpm - e.getDistanceFromDragStartY() * perPixel) * 100.0) / 100.0);
}

void TransportBar::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
        return;

    if (draggingTempo)
    {
        session.endGesture();
        draggingTempo = false;
        return;
    }

    if (statusArea.contains (e.getPosition()) && onSettingsPressed)
        onSettingsPressed();
    else if (timeSigArea.contains (e.getPosition()))
        showTimeSignatureMenu();
}

void TransportBar::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (tempoArea.contains (e.getPosition()))
        editTempoAsText();
}

void TransportBar::editTempoAsText()
{
    auto* w = new juce::AlertWindow ("Tempo", "Beats per minute (30 to 300):", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("bpm", juce::String (session.edit().tempoSequence.getBpmAt ({}), 2));
    w->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<TransportBar> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (safe != nullptr && result == 1)
            if (auto bpm = w->getTextEditorContents ("bpm").getDoubleValue(); bpm > 0.0)
                safe->session.setTempo (bpm);
    }), true);
}

void TransportBar::showTimeSignatureMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Time signature");
    auto& sig = session.edit().tempoSequence.getTimeSigAt (te::TimePosition());

    for (auto [n, d] : { std::pair { 4, 4 }, { 3, 4 }, { 2, 4 }, { 6, 8 }, { 5, 4 }, { 7, 8 }, { 12, 8 }, { 2, 2 } })
        m.addItem (juce::PopupMenu::Item (juce::String (n) + "/" + juce::String (d))
                       .setTicked (sig.numerator.get() == n && sig.denominator.get() == d)
                       .setEnabled (! session.isRecording())
                       .setAction ([this, n, d] { session.setTimeSignature (n, d); }));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (timeSigArea)));
}

void TransportBar::showClickMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Count-in before recording");

    for (auto [name, mode] : { std::pair { "None", te::Edit::CountIn::none }, { "1 beat", te::Edit::CountIn::oneBeat },
                               { "2 beats", te::Edit::CountIn::twoBeat }, { "1 bar", te::Edit::CountIn::oneBar },
                               { "2 bars", te::Edit::CountIn::twoBar } })
        m.addItem (juce::PopupMenu::Item (name).setTicked (session.countIn() == mode).setEnabled (! session.isRecording())
                       .setAction ([this, mo = mode] { session.setCountIn (mo); }));

    m.addSectionHeader ("Click volume");

    for (auto [name, gain] : { std::pair { "Quiet", 0.3f }, { "Medium", 0.6f }, { "Loud", 1.0f } })
        m.addItem (juce::PopupMenu::Item (name).setTicked (std::abs (session.metronomeVolume() - gain) < 0.05f)
                       .setAction ([this, g = gain] { session.setMetronomeVolume (g); }));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (clickPill));
}

void TransportBar::timerCallback()
{
    auto& edit = session.edit();
    auto pos = session.position();
    auto bpm = edit.tempoSequence.getBpmAt (pos);
    auto& sig = edit.tempoSequence.getTimeSigAt (pos);

    bars = formatBarsBeats (pos, bpm, sig.numerator.get());
    countingIn = false;

    if (session.isRecording())
    {
        auto started = edit.getTransport().getTimeWhenStarted();
        auto remaining = (started - pos).inSeconds();

        if (remaining > 0.0)
        {
            countingIn = true;
            bars = juce::String ((int) std::ceil (remaining * bpm / 60.0));
        }
    }
    clock = formatClock (pos);
    pausedCount = 0;

    if (session.isRecording())
        if (auto paused = session.pausedEffectNames(); ! paused.isEmpty())
            pausedCount = paused.size();
    tempo = juce::String (bpm, 2);
    timeSig = juce::String (sig.numerator.get()) + "/" + juce::String (sig.denominator.get());
    songName = session.folder().name();
    unsaved = session.hasUnsavedChanges();

    loudness = session.loudness();
    {
        auto in = loudness.integrated;
        lufsTooltip = (juce::String ("Loudness of the last 3 seconds. Song so far: ")
                    + (std::isfinite (in) ? juce::String (in, 1) + " LUFS" : juce::String ("not measured yet"))
                    + ". Instagram and streaming aim for about -14. Click to start the song reading again.");
    }

    auto& dm = edit.engine.getDeviceManager();
    cpu = juce::jlimit (0.0f, 1.0f, (float) dm.getCpuUsage());
    deviceName = {};

    if (auto* device = dm.deviceManager.getCurrentAudioDevice())
    {
        auto sr = device->getCurrentSampleRate();
        auto latency = roundTripLatencySamples (device->getInputLatencyInSamples(), device->getOutputLatencyInSamples(),
                                                device->getCurrentBufferSizeSamples());
        auto khz = sr / 1000.0;
        auto khzText = std::abs (khz - std::round (khz)) < 0.01 ? juce::String (juce::roundToInt (khz)) : juce::String (khz, 1);
        songInfo = khzText + juce::String (juce::CharPointer_UTF8 (" kHz \xc2\xb7 24-bit"));
        latencyText = formatLatency (latency, sr);
        deviceName = device->getName();
        deviceText = device->getName() + "   " + juce::String (device->getCurrentBufferSizeSamples()) + " smp   " + latencyText;
    }
    else
    {
        songInfo = "Tracksmith";
        deviceText = {};
    }

    if (session.isRecording() && ! session.pausedEffectNames().isEmpty())
        setTooltip ("Paused while recording so you hear yourself with no extra delay: "
                    + session.pausedEffectNames().joinIntoString (", ") + ". They come back when you stop.");
    else
        setTooltip (isLikelyBluetooth (deviceText)
                        ? deviceText + ". Bluetooth headphones add 150-250 ms of delay that no app can remove. Record and listen through your audio interface instead."
                        : deviceText.isEmpty() ? juce::String ("No audio device. Click to choose one in the audio settings.")
                                               : deviceText + "   CPU " + juce::String (juce::roundToInt (cpu * 100.0f)) + "%");

    playButton.setIcon (session.isPlaying() ? [] { juce::Path p; p.addRoundedRectangle (4.0f, 3.0f, 3.0f, 10.0f, 1.0f);
                                                   p.addRoundedRectangle (9.0f, 3.0f, 3.0f, 10.0f, 1.0f); return p; }()
                                            : icons::play());
    recordButton.setToggleState (session.isRecording(), juce::dontSendNotification);
    clickPill.setToggleState (session.metronome(), juce::dontSendNotification);
    loopButton.setToggleState (session.looping(), juce::dontSendNotification);
    punchButton.setToggleState (session.punch(), juce::dontSendNotification);

    // Changing these mid-take would end the recording.
    auto recording = session.isRecording();
    loopButton.setEnabled (! recording);
    punchButton.setEnabled (! recording);
    hearYourself.setEnabled (! recording);

    hearYourself.setToggleState (session.liveMonitoring(), juce::dontSendNotification);

    switch (session.countIn())
    {
        case te::Edit::CountIn::none:    clickPill.setDetail ("no count"); break;
        case te::Edit::CountIn::oneBeat: clickPill.setDetail ("1 beat"); break;
        case te::Edit::CountIn::twoBeat: clickPill.setDetail ("2 beats"); break;
        case te::Edit::CountIn::oneBar:  clickPill.setDetail ("1 bar"); break;
        case te::Edit::CountIn::twoBar:  clickPill.setDetail ("2 bars"); break;
    }

    if (auto w = clickPill.idealWidth(); w != clickPill.getWidth())
        resized();

    repaint();
}
}
