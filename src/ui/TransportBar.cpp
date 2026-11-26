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
    for (auto* c : std::initializer_list<juce::Component*> { &tapButton, &snapBox, &countInBox })
        c->setWantsKeyboardFocus (false);

    addAndMakeVisible (tapButton);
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

    addAndMakeVisible (metronomeButton);
    metronomeButton.onClick = [this]
    {
        if (juce::ModifierKeys::currentModifiers.isPopupMenu())
            return;

        session.setMetronome (! session.metronome());
    };
    metronomeButton.addMouseListener (this, false);

    addAndMakeVisible (countInBox);
    countInBox.setTooltip ("Count-in before recording starts");
    countInBox.addItem ("No count", 1);
    countInBox.addItem ("1 beat", 2);
    countInBox.addItem ("2 beats", 3);
    countInBox.addItem ("1 bar", 4);
    countInBox.addItem ("2 bars", 5);
    countInBox.onChange = [this]
    {
        static const te::Edit::CountIn modes[] = { te::Edit::CountIn::none, te::Edit::CountIn::oneBeat, te::Edit::CountIn::twoBeat,
                                                   te::Edit::CountIn::oneBar, te::Edit::CountIn::twoBar };
        session.setCountIn (modes[juce::jlimit (0, 4, countInBox.getSelectedId() - 1)]);
    };

    addAndMakeVisible (snapBox);
    snapBox.setTooltip ("Snap recordings to the grid while dragging (G toggles, hold Option to drag freely)");
    for (auto g : { GridSize::off, GridSize::bar, GridSize::beat, GridSize::half, GridSize::quarter, GridSize::eighth })
        snapBox.addItem ("Snap " + gridName (g), (int) g + 1);
    snapBox.onChange = [this] { session.grid = (GridSize) (snapBox.getSelectedId() - 1); };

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
    auto r = getLocalBounds().reduced (14, 0);

    brandArea = r.removeFromLeft (172);
    r.removeFromLeft (8);

    transportGroup = r.removeFromLeft (6 * 32 + 5 * 2 + 4).withSizeKeepingCentre (6 * 32 + 5 * 2 + 4, 32);
    auto g = transportGroup.reduced (2);

    for (auto* b : { &toStart, &stopButton, &playButton, &recordButton, &loopButton, &punchButton })
    {
        b->setBounds (g.removeFromLeft (32));
        g.removeFromLeft (2);
    }

    r.removeFromLeft (12);
    lcdArea = r.removeFromLeft (164).withSizeKeepingCentre (164, 34);
    r.removeFromLeft (14);
    tempoArea = r.removeFromLeft (56);
    tapButton.setBounds (r.removeFromLeft (36).withSizeKeepingCentre (36, 22));
    r.removeFromLeft (10);
    timeSigArea = r.removeFromLeft (40);
    snapBox.setBounds (r.removeFromLeft (92).withSizeKeepingCentre (92, 26));
    r.removeFromLeft (8);
    metronomeButton.setBounds (r.removeFromLeft (32).withSizeKeepingCentre (32, 28));
    r.removeFromLeft (4);
    countInBox.setBounds (r.removeFromLeft (80).withSizeKeepingCentre (80, 26));
    r.removeFromLeft (8);
    hearYourself.setBounds (r.removeFromLeft (124).withSizeKeepingCentre (124, 28));

    settingsButton.setBounds (r.removeFromRight (32).withSizeKeepingCentre (32, 28));
    r.removeFromRight (10);
    cpuArea = r.removeFromRight (64);
    r.removeFromRight (10);
    lufsArea = r.removeFromRight (52);
    r.removeFromRight (10);
    statusArea = r.removeFromRight (juce::jlimit (0, 300, r.getWidth() - 8));
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::line);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    // Brand: logo, song name and format
    auto brand = brandArea;
    auto logoBox = brand.removeFromLeft (26).withSizeKeepingCentre (26, 26).toFloat();
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (logoBox, 7.0f);
        g.reduceClipRegion (clip);
        g.drawImage (logoImage(), logoBox, juce::RectanglePlacement::fillDestination);
    }
    brand.removeFromLeft (9);
    g.setColour (colours::text);
    g.setFont (fonts::ui (13.0f, fonts::Weight::semibold));
    g.drawText (songName + (unsaved ? juce::String (juce::CharPointer_UTF8 (" \xe2\x80\xa2")) : juce::String()),
                brand.withTrimmedBottom (getHeight() / 2 - 2).withTrimmedTop (6), juce::Justification::bottomLeft, true);
    g.setColour (colours::dim);
    g.setFont (fonts::ui (11.0f));
    g.drawText (songInfo, brand.withTrimmedTop (getHeight() / 2 + 1), juce::Justification::topLeft, true);

    // Transport group background
    g.setColour (colours::raised);
    g.fillRoundedRectangle (transportGroup.toFloat(), 8.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (transportGroup.toFloat().reduced (0.5f), 8.0f, 1.0f);

    // Position display
    g.setColour (colours::well);
    g.fillRoundedRectangle (lcdArea.toFloat(), 8.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (lcdArea.toFloat().reduced (0.5f), 8.0f, 1.0f);
    auto lcd = lcdArea.reduced (14, 0);
    g.setColour (countingIn ? colours::accent : session.isRecording() ? colours::record : colours::text);
    g.setFont (fonts::mono (18.0f));
    g.drawText (bars, lcd, juce::Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (fonts::mono (11.0f, fonts::Weight::medium));
    g.drawText (clock, lcd, juce::Justification::centredRight);

    // Tempo and time signature fields
    auto field = [&] (juce::Rectangle<int> area, const juce::String& key, const juce::String& value)
    {
        g.setColour (colours::faint);
        g.setFont (fonts::caps (9.5f));
        g.drawText (key.toUpperCase(), area.withTrimmedBottom (getHeight() / 2), juce::Justification::bottomLeft);
        g.setColour (colours::text);
        g.setFont (fonts::mono (13.0f));
        g.drawText (value, area.withTrimmedTop (getHeight() / 2), juce::Justification::topLeft);
    };
    field (tempoArea, "Tempo", tempo);
    field (timeSigArea, "Time", timeSig);

    // Device status: green dot, device, buffer and latency
    auto bluetooth = isLikelyBluetooth (deviceText);
    g.setColour (deviceText.isEmpty() ? colours::record : bluetooth ? colours::meterHi : colours::ok);
    auto dotY = statusArea.getCentreY() - 3;
    auto fullWidth = juce::GlyphArrangement::getStringWidthInt (fonts::ui (11.0f), deviceText.isEmpty() ? juce::String ("No audio device") : deviceText);
    auto statusText = deviceText.isEmpty() ? juce::String ("No audio device")
                    : fullWidth + 14 <= statusArea.getWidth() ? deviceText : latencyText;
    g.fillEllipse ((float) (statusArea.getRight() - juce::GlyphArrangement::getStringWidthInt (fonts::ui (11.0f), statusText) - 12),
                   (float) dotY, 6.0f, 6.0f);
    g.setColour (bluetooth ? colours::meterHi : colours::dim);
    g.setFont (fonts::ui (11.0f));
    g.drawText (statusText, statusArea, juce::Justification::centredRight, true);

    // Loudness: short-term while playing (the song's integrated reading is in the tooltip)
    {
        auto st = loudness.shortTerm;
        auto value = std::isfinite (st) && st > -70.0 ? juce::String (st, 1) : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
        g.setColour (std::isfinite (st) && st > -9.0 ? colours::meterHi : colours::text);
        g.setFont (fonts::mono (12.5f, fonts::Weight::medium));
        g.drawText (value, lufsArea.withTrimmedBottom (getHeight() / 2 - 1), juce::Justification::centredBottom);
        g.setColour (colours::dim);
        g.setFont (fonts::ui (10.0f, fonts::Weight::medium));
        g.drawText ("LUFS", lufsArea.withTrimmedTop (getHeight() / 2 + 1), juce::Justification::centredTop);
    }

    // CPU: four little bars like the logo
    auto bars4 = cpuArea.removeFromLeft (16).withSizeKeepingCentre (16, 14);
    for (int i = 0; i < 4; ++i)
    {
        auto h = 5.0f + (float) i * 3.0f;
        auto lit = cpu > (float) i * 0.25f;
        g.setColour (lit ? (cpu > 0.8f ? colours::meterHi : colours::accent) : colours::line2);
        g.fillRoundedRectangle ((float) bars4.getX() + (float) i * 4.0f, (float) bars4.getBottom() - h, 3.0f, h, 1.0f);
    }
    g.setColour (colours::dim);
    g.setFont (fonts::ui (11.0f));
    g.drawText ("CPU " + juce::String (juce::roundToInt (cpu * 100.0f)) + "%", cpuArea.withTrimmedLeft (6), juce::Justification::centredLeft);
}

void TransportBar::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (tempoArea.contains (e.getPosition()) ? juce::MouseCursor::UpDownResizeCursor
                    : timeSigArea.contains (e.getPosition()) || statusArea.contains (e.getPosition()) || lufsArea.contains (e.getPosition())
                        ? juce::MouseCursor::PointingHandCursor
                    : juce::MouseCursor::NormalCursor);
}

juce::String TransportBar::getTooltip()
{
    if (lufsArea.contains (getMouseXYRelative()))
        return lufsTooltip;

    return juce::SettableTooltipClient::getTooltip();
}

void TransportBar::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == this && lufsArea.contains (e.getPosition()))
    {
        session.resetLoudness();
        return;
    }

    if (e.eventComponent == &metronomeButton)
    {
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addSectionHeader ("Metronome volume");

            for (auto [name, gain] : { std::pair { "Quiet", 0.3f }, { "Medium", 0.6f }, { "Loud", 1.0f } })
                m.addItem (juce::PopupMenu::Item (name).setTicked (std::abs (session.metronomeVolume() - gain) < 0.05f)
                               .setAction ([this, g = gain] { session.setMetronomeVolume (g); }));

            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (metronomeButton));
        }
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
            bars = "Count-in  " + juce::String ((int) std::ceil (remaining * bpm / 60.0));
        }
    }
    clock = formatClock (pos);

    if (session.isRecording())
        if (auto paused = session.pausedEffectNames(); ! paused.isEmpty())
            clock = "Low latency: " + juce::String (paused.size()) + " paused";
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

    if (auto* device = dm.deviceManager.getCurrentAudioDevice())
    {
        auto sr = device->getCurrentSampleRate();
        auto latency = roundTripLatencySamples (device->getInputLatencyInSamples(), device->getOutputLatencyInSamples(),
                                                device->getCurrentBufferSizeSamples());
        auto khz = sr / 1000.0;
        auto khzText = std::abs (khz - std::round (khz)) < 0.01 ? juce::String (juce::roundToInt (khz)) : juce::String (khz, 1);
        songInfo = "Tracksmith  /  " + khzText + " kHz  /  24-bit";
        latencyText = formatLatency (latency, sr);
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
                        : deviceText);

    playButton.setIcon (session.isPlaying() ? [] { juce::Path p; p.addRoundedRectangle (4.0f, 3.0f, 3.0f, 10.0f, 1.0f);
                                                   p.addRoundedRectangle (9.0f, 3.0f, 3.0f, 10.0f, 1.0f); return p; }()
                                            : icons::play());
    recordButton.setToggleState (session.isRecording(), juce::dontSendNotification);
    snapBox.setSelectedId ((int) session.grid + 1, juce::dontSendNotification);
    metronomeButton.setToggleState (session.metronome(), juce::dontSendNotification);
    loopButton.setToggleState (session.looping(), juce::dontSendNotification);
    punchButton.setToggleState (session.punch(), juce::dontSendNotification);

    // Changing these mid-take would end the recording.
    auto recording = session.isRecording();
    loopButton.setEnabled (! recording);
    punchButton.setEnabled (! recording);
    hearYourself.setEnabled (! recording);
    countInBox.setEnabled (! recording);
    hearYourself.setToggleState (session.liveMonitoring(), juce::dontSendNotification);

    switch (session.countIn())
    {
        case te::Edit::CountIn::none:    countInBox.setSelectedId (1, juce::dontSendNotification); break;
        case te::Edit::CountIn::oneBeat: countInBox.setSelectedId (2, juce::dontSendNotification); break;
        case te::Edit::CountIn::twoBeat: countInBox.setSelectedId (3, juce::dontSendNotification); break;
        case te::Edit::CountIn::oneBar:  countInBox.setSelectedId (4, juce::dontSendNotification); break;
        case te::Edit::CountIn::twoBar:  countInBox.setSelectedId (5, juce::dontSendNotification); break;
    }
    repaint();
}
}
