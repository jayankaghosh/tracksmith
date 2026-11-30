#include "RecordScreen.h"
#include "EffectsSheet.h"
#include "PickersIOS.h"
#include "core/Exporter.h"

namespace ts::ios
{
namespace
{
    constexpr int maxTracks = 8;   // as many as stay readable and record cleanly on a phone
}

/** The songs made on this phone, newest first. */
class RecordScreen::SongList : public juce::Component
{
public:
    std::function<void (const juce::File&)> onOpen, onDelete;
    static constexpr int rowHeight = 64;

    void setSongs (juce::Array<juce::File> s, int width)
    {
        files = std::move (s);
        setSize (width, juce::jmax (1, files.size() * rowHeight));
        repaint();
    }

    bool isEmpty() const { return files.isEmpty(); }

    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < files.size(); ++i)
        {
            auto row = juce::Rectangle<int> (0, i * rowHeight, getWidth(), rowHeight).reduced (0, 4);
            g.setColour (i == pressed ? colours::raised2 : colours::raised);
            g.fillRoundedRectangle (row.toFloat(), 14.0f);
            row.reduce (touch::gutter, 0);
            g.setColour (colours::text);
            g.setFont (type::ui (17.0f, type::Weight::semibold));
            g.drawText (files[i].getFileNameWithoutExtension(), row.removeFromTop (row.getHeight() / 2), juce::Justification::bottomLeft, true);
            g.setColour (colours::dim);
            g.setFont (type::ui (13.5f));
            g.drawText (files[i].getLastModificationTime().toString (true, true, false), row.withTrimmedTop (3), juce::Justification::topLeft, true);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { pressed = e.y / rowHeight; repaint(); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto i = e.y / rowHeight;
        pressed = -1;
        repaint();

        if (! juce::isPositiveAndBelow (i, files.size()) || e.mouseWasDraggedSinceMouseDown())
            return;

        if (e.getLengthOfMousePress() > 600 && onDelete) onDelete (files[i]);
        else if (onOpen)                                  onOpen (files[i]);
    }

private:
    juce::Array<juce::File> files;
    int pressed = -1;
};

//==============================================================================
/** One track: its name and level meter, record-arm, mute, volume and effects. */
class RecordScreen::TrackRow : public juce::Component
{
public:
    TrackRow (RecordScreen& o, int i) : owner (o), index (i)
    {
        auto& s = *owner.session;
        auto* t = s.track (index);

        for (auto* b : { &arm, &mute, &fx, &menu })
            addAndMakeVisible (b);

        arm.setButtonText ("Rec");
        arm.setClickingTogglesState (true);
        arm.setToggleState (s.isArmed (index), juce::dontSendNotification);
        arm.onClick = [this]
        {
            auto& session = *owner.session;
            auto inputs = session.availableInputs();

            if (session.trackInput (index).isEmpty() && ! inputs.isEmpty())
                session.setTrackInput (index, inputs[0]);

            session.setArmed (index, arm.getToggleState());
            owner.rebuildTracks();   // arming one track disarms another on the same mic
        };
        MobileLook::setKind (arm, s.isArmed (index) ? "danger" : "");

        mute.setButtonText ("M");
        mute.setClickingTogglesState (true);
        mute.setToggleState (t->isMuted (false), juce::dontSendNotification);
        mute.onClick = [this] { if (auto* tr = owner.session->track (index)) tr->setMute (mute.getToggleState()); };

        auto effects = s.effectsOn (index).size();
        fx.setButtonText (effects > 0 ? "FX " + juce::String (effects) : juce::String ("FX"));
        fx.onClick = [this]
        {
            auto* o = &owner;
            auto sheet = std::make_unique<EffectsSheet> (*o->session, index, "Effects on " + o->session->track (index)->getName(),
                                                         "Heard as you play and record (with Hear yourself on), and in the mix.");
            sheet->onClose = [o] { o->session->save(); o->context.showSheet (nullptr); o->rebuildTracks(); };
            o->context.showSheet (std::move (sheet));
        };

        MobileLook::setKind (menu, "ghost");
        menu.setButtonText (juce::String::fromUTF8 ("\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2"));
        menu.onClick = [this] { trackMenu(); };

        volume.setRange (-40.0, 6.0);
        if (auto* v = t->getVolumePlugin())
            volume.setValue (v->getVolumeDb(), juce::dontSendNotification);
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.onValueChange = [this]
        {
            if (auto* v = owner.session->track (index)->getVolumePlugin())
                v->setVolumeDb ((float) volume.getValue());
        };
        addAndMakeVisible (volume);
    }

    void trackMenu()
    {
        juce::PopupMenu m;
        m.addItem ("Rename...", [this]
        {
            auto* w = new juce::AlertWindow ("Rename track", {}, juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", owner.session->track (index)->getName());
            w->addButton ("Save", 1);
            w->addButton ("Cancel", 0);
            auto* o = &owner;
            auto i = index;
            w->enterModalState (true, juce::ModalCallbackFunction::create ([o, w, i] (int result)
            {
                if (result == 1 && o->session != nullptr)
                    o->session->renameTrack (i, w->getTextEditorContents ("name"));
                o->rebuildTracks();
            }), true);
        });
        m.addItem ("Delete track", [this]
        {
            auto* o = &owner;
            auto i = index;
            juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions().withTitle ("Delete " + owner.session->track (i)->getName() + "?")
                                                   .withMessage ("Its recordings stay in the song's Audio folder.").withButton ("Delete", 1).withButton ("Cancel", 0),
                                               [o, i] (int result)
            {
                if (result == 1 && o->session != nullptr && ! o->session->isRecording())
                {
                    o->session->deleteTrack (i);
                    o->session->save();
                    o->rebuildTracks();
                }
            });
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menu));
    }

    void update()
    {
        peak = juce::jmax (owner.session->takeInputPeak (index), peak * 0.85f);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.0f, 4.0f);
        g.setColour (colours::raised);
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (colours::trackColour (index));
        g.fillRoundedRectangle (r.withWidth (6.0f), 3.0f);

        if (arm.getToggleState())
            drawMeter (g, juce::Rectangle<float> (12.0f, r.getY() + 10.0f, 6.0f, r.getHeight() - 20.0f), peak);

        // Where this track's recordings sit in the song, and the playhead.
        auto lane = getLocalBounds().reduced (touch::gutter + 10, 0).removeFromBottom (18).withTrimmedBottom (8).toFloat();
        auto songLength = juce::jmax (30.0, owner.session->length().inSeconds() + 10.0);
        g.setColour (colours::well);
        g.fillRoundedRectangle (lane, 3.0f);

        if (auto* tr = owner.session->track (index))
            for (auto* clip : tr->getClips())
            {
                auto range = clip->getEditTimeRange();
                auto x0 = lane.getX() + lane.getWidth() * (float) (range.getStart().inSeconds() / songLength);
                auto x1 = lane.getX() + lane.getWidth() * (float) (range.getEnd().inSeconds() / songLength);
                g.setColour (colours::trackColour (index).withAlpha (0.8f));
                g.fillRoundedRectangle (juce::Rectangle<float> (x0, lane.getY(), juce::jmax (2.0f, x1 - x0), lane.getHeight()), 3.0f);
            }

        auto head = lane.getX() + lane.getWidth() * (float) (owner.session->position().inSeconds() / songLength);
        g.setColour (colours::pink);
        g.fillRect (juce::Rectangle<float> (head - 1.0f, lane.getY() - 2.0f, 2.0f, lane.getHeight() + 4.0f));

        auto name = getLocalBounds().reduced (touch::gutter + 10, 8).removeFromTop (30);
        g.setColour (colours::text);
        g.setFont (type::ui (17.0f, type::Weight::semibold));
        auto* t = owner.session->track (index);
        g.drawText (t != nullptr ? t->getName() : juce::String(), name.withTrimmedRight (touch::minimum), juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (touch::gutter + 10, 8);
        auto top = r.removeFromTop (30);
        menu.setBounds (top.removeFromRight (touch::minimum).withSizeKeepingCentre (touch::minimum, touch::minimum));
        r.removeFromTop (4);
        auto bottom = r.removeFromTop (touch::minimum);
        arm.setBounds (bottom.removeFromLeft (60));
        bottom.removeFromLeft (6);
        mute.setBounds (bottom.removeFromLeft (touch::minimum));
        fx.setBounds (bottom.removeFromRight (64));
        volume.setBounds (bottom.reduced (8, 0));
    }

private:
    RecordScreen& owner;
    int index;
    float peak = 0.0f;
    juce::TextButton arm, mute, fx, menu;
    juce::Slider volume { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
};

//==============================================================================
RecordScreen::RecordScreen (MobileContext& c) : context (c)
{
    MobileLook::setKind (newButton, "primary");
    newButton.onClick = [this] { newSong(); };

    songs = std::make_unique<SongList>();
    songs->onOpen = [this] (const juce::File& f) { openSong (f); };
    songs->onDelete = [this] (const juce::File& f)
    {
        juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions().withTitle ("Delete " + f.getFileNameWithoutExtension() + "?")
                                               .withMessage ("The song and all its recordings are deleted from this phone.")
                                               .withButton ("Delete", 1).withButton ("Cancel", 0),
                                           [this, f, a = alive] (int result)
        {
            if (*a && result == 1)
            {
                f.deleteRecursively();
                refreshSongs();
            }
        });
    };
    songsView.setViewedComponent (songs.get(), false);
    songsView.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);
    songsView.setScrollBarsShown (true, false);

    for (auto* b : { &back, &more, &toStart })
        MobileLook::setKind (*b, "ghost");

    back.onClick = [this] { closeSong(); };
    more.onClick = [this] { showMenu(); };
    addTrackButton.onClick = [this] { addTrack(); };
    toStart.onClick = [this] { if (session != nullptr && ! session->isRecording()) session->setPosition ({}); };
    share.onClick = [this] { exportMix(); };
    play.onClick = [this] { if (session != nullptr && ! session->isRecording()) session->togglePlay(); };
    rec.onClick = [this]
    {
        if (session == nullptr)
            return;

        if (! session->isRecording())
        {
            if (auto problem = session->recordProblem(); problem.isNotEmpty())
            {
                say (problem.contains ("arm") ? "Tap Rec on a track first." : problem);
                return;
            }

            recordStartedAt = session->position().inSeconds();
        }

        session->toggleRecord();
    };
    hear.onClick = [this] { setHearYourself (hear.getToggleState()); };
    click.onClick = [this] { if (session != nullptr) session->setMetronome (click.getToggleState()); };

    position.onDragStart = [this] { if (session != nullptr && session->isPlaying()) session->stop(); };
    position.onValueChange = [this]
    {
        if (session != nullptr && ! session->isRecording() && position.isMouseButtonDown())
            session->setPosition (te::TimePosition::fromSeconds (position.getValue()));
    };

    tracksView.setViewedComponent (&trackList, false);
    tracksView.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);
    tracksView.setScrollBarsShown (true, false);

    for (juce::Component* comp : std::initializer_list<juce::Component*> { &newButton, &songsView, &back, &more, &output, &addTrackButton, &toStart, &share,
                                                                          &play, &rec, &hear, &click, &position, &tracksView })
        addChildComponent (comp);

    route = context.audio.currentRoute();
    refreshSongs();
    startTimerHz (30);
}

RecordScreen::~RecordScreen()
{
    *alive = false;
    closeSong();
}

void RecordScreen::refreshSongs()
{
    auto dir = MobileContext::songsDir();
    auto found = dir.findChildFiles (juce::File::findDirectories, false, juce::String ("*") + ProjectFolder::folderExtension);
    std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
    songs->setSongs (found, songsView.getWidth() - 4);
    resized();
}

void RecordScreen::newSong()
{
    auto dir = MobileContext::songsDir();
    dir.createDirectory();
    ProjectFolder created;

    if (auto r = ProjectFolder::create (dir, ProjectFolder::firstFreeName (dir, "Song"), created); r.failed())
    {
        say (r.getErrorMessage());
        return;
    }

    openSong (created.root);

    if (session != nullptr)
    {
        session->addTrack ("Voice", true);
        session->setArmed (0, true);
        session->save();
        rebuildTracks();
    }
}

void RecordScreen::openSong (const juce::File& f)
{
    closeSong();

    if (ProjectFolder::open (f, folder).failed() || (session = Session::open (context.engine, folder)) == nullptr)
    {
        say ("Couldn't open " + f.getFileNameWithoutExtension() + ".");
        refreshSongs();
        return;
    }

    session->setLive (true);
    session->onTakeClipped = [this] (const juce::String& advice) { say (advice); };
    session->onRecordingInterrupted = [this] (const juce::String& reason) { say (reason); };
    session->onRecordingStopped = [this, a = alive] { if (*a && session != nullptr) { session->save(); rebuildTracks(); } };
    click.setToggleState (session->metronome(), juce::dontSendNotification);
    routeChanged (context.audio.currentRoute());
    rebuildTracks();
}

void RecordScreen::closeSong()
{
    rows.clear();

    if (session != nullptr)
    {
        handOver (session.get(), nullptr);
        keepScreenOn (false);
    }

    session = nullptr;
    refreshSongs();
}

void RecordScreen::keepEverythingSafe (bool stopRecording)
{
    if (session == nullptr)
        return;

    if (stopRecording && session->isRecording())
    {
        session->toggleRecord();
        say ("Recording stopped: your take is kept.");
    }

    if (stopRecording)
        session->stop();

    if (! session->isRecording())
        session->save();
}

void RecordScreen::routeChanged (const Route& r)
{
    route = r;

    if (session == nullptr || session->isRecording())
        return;

    followMicrophone (*session);
    rebuildTracks();

    auto canHear = r.headphones && ! r.bluetooth;
    hear.setEnabled (canHear);

    if (! canHear && session->liveMonitoring())
        session->setLiveMonitoring (false);

    hear.setToggleState (session->liveMonitoring(), juce::dontSendNotification);

    if (r.bluetooth)
        say (r.outputName + " adds about " + juce::String (juce::roundToInt (r.outputLatencyMs)) + " ms of delay: takes are lined up, but wired headphones keep you in time."
             + (r.bluetoothMic ? juce::String (" Its mic is telephone quality.") : juce::String()));
}

void RecordScreen::setHearYourself (bool on)
{
    if (session == nullptr || session->isRecording())
        return;

    if (on && (route.bluetooth || ! route.headphones))
    {
        say (route.bluetooth ? "Bluetooth is too late to hear yourself in time: use wired headphones."
                             : "Plug in headphones first, or you'll get feedback.");
        on = false;
    }

    session->setLiveMonitoring (on);
    hear.setToggleState (on, juce::dontSendNotification);
}

void RecordScreen::rebuildTracks()
{
    rows.clear();

    if (session == nullptr)
        return;

    for (int i = 0; i < session->numTracks(); ++i)
        trackList.addAndMakeVisible (rows.add (new TrackRow (*this, i)));

    addTrackButton.setEnabled (session->numTracks() < maxTracks);
    position.setRange (0.0, juce::jmax (30.0, session->length().inSeconds() + 10.0), 0.0);
    resized();
    repaint();
}

void RecordScreen::addTrack()
{
    if (session == nullptr || session->isRecording() || session->numTracks() >= maxTracks)
        return;

    session->addTrack ("Track " + juce::String (session->numTracks() + 1), true);
    session->save();
    rebuildTracks();
}

void RecordScreen::addBacking (bool fromLibrary)
{
    auto then = [this, a = alive] (PickedSong picked)
    {
        if (! *a || session == nullptr || session->isRecording())
            return;

        if (picked.file == juce::File())
        {
            if (picked.problem.isNotEmpty()) say (picked.problem);
            return;
        }

        auto name = picked.title.isNotEmpty() ? picked.title : picked.file.getFileNameWithoutExtension();
        auto* t = session->addTrack ("Backing - " + name);
        auto index = session->numTracks() - 1;

        if (t == nullptr || session->importAudio (index, picked.file, {}) == nullptr)
            say ("That song couldn't be added.");

        picked.file.deleteFile();   // the song keeps its own copy
        session->save();
        rebuildTracks();
    };

    if (fromLibrary) pickSongFromMusicLibrary (then);
    else             pickSongFromFiles (then);
}

void RecordScreen::showMenu()
{
    if (session == nullptr)
        return;

    auto idle = ! session->isRecording();
    juce::PopupMenu m;
    m.addItem ("Add a backing from Files", idle, false, [this] { addBacking (false); });
    m.addItem ("Add a backing from Music", idle, false, [this] { addBacking (true); });
    m.addSeparator();
    m.addItem ("Count-in before recording", idle, session->countIn() != te::Edit::CountIn::none, [this]
    {
        session->setCountIn (session->countIn() == te::Edit::CountIn::none ? te::Edit::CountIn::oneBar : te::Edit::CountIn::none);
    });
    m.addItem ("Undo", idle && session->canUndo(), false, [this] { session->undo(); rebuildTracks(); });
    m.addSeparator();
    m.addSubMenu ("Microphone", microphoneMenu (context, ! idle));
    m.addSeparator();
    m.addItem ("Share the mix as MP3", idle, false, [this] { exportMix(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (more));
}

void RecordScreen::exportMix()
{
    if (session == nullptr || session->isRecording())
        return;

    session->stop();
    auto settings = exportPresets()[1].settings;
    MobileContext::exportsDir().createDirectory();
    settings.destination = MobileContext::exportsDir().getChildFile (safeFileName (folder.name()) + ExportSettings::extensionFor (settings.format));
    // Rendering reads the song, so it runs here on the message thread and the screen waits: say so first.
    say ("Making the MP3: a few seconds...");
    juce::Timer::callAfterDelay (120, [this, a = alive, settings]
    {
        if (! *a || session == nullptr)
            return;

        auto job = std::make_shared<ExportJob>();

        if (! renderForExport (*session, settings, *job))
        {
            say ("Nothing to share yet: record something first.");
            return;
        }

        Job::run ([job] (Job&) { finishExport (*job); },
                  [this, a = alive, job, destination = settings.destination] (Job&)
        {
            if (! *a) return;
            if (job->result.ok) shareFile (destination);
            else                say ("Couldn't export: " + job->result.error);
        });
    });
}

void RecordScreen::timerCallback()
{
    if (session == nullptr)
        return;

    auto recording = session->isRecording();

    if (! position.isMouseButtonDown())
        position.setValue (session->position().inSeconds(), juce::dontSendNotification);

    play.setActive (session->isPlaying() && ! recording);
    rec.setActive (recording);
    back.setEnabled (! recording);
    share.setEnabled (! recording);
    addTrackButton.setEnabled (! recording && session->numTracks() < maxTracks);
    keepScreenOn (session->isPlaying() || recording);

    for (auto* row : rows)
        row->update();

    repaint (position.getBounds().translated (0, 24).withHeight (22));
}

void RecordScreen::paint (juce::Graphics& g)
{
    g.fillAll (colours::base);
    auto r = getLocalBounds().reduced (touch::gutter, 0).withTrimmedTop (getProperties()["safeTop"]);

    if (session == nullptr)
    {
        g.setColour (colours::text);
        g.setFont (type::ui (34.0f, type::Weight::bold));
        g.drawText ("Record", r.removeFromTop (60), juce::Justification::bottomLeft);
        g.setColour (colours::dim);
        g.setFont (type::ui (15.0f));
        g.drawFittedText ("A few tracks, over a backing or a click, with the built-in effects.", r.removeFromTop (48), juce::Justification::topLeft, 2, 1.0f);

        if (songs->isEmpty())
        {
            g.setColour (colours::faint);
            g.drawFittedText ("Your songs will be listed here.", songsView.getBounds().withHeight (60), juce::Justification::centred, 2);
        }
        return;
    }

    g.setColour (colours::text);
    g.setFont (type::ui (17.0f, type::Weight::semibold));
    g.drawText (folder.name(), back.getBounds().withLeft (back.getRight() + 8).withRight (output.getX() - 4), juce::Justification::centred, true);

    auto times = position.getBounds().translated (0, 24).withHeight (22);
    g.setColour (session->isRecording() ? colours::record : colours::dim);
    g.setFont (type::mono (14.0f));
    g.drawText (session->isRecording() ? "REC  " + clockText (session->position().inSeconds() - recordStartedAt) : clockText (position.getValue()),
                times, juce::Justification::centred);

    if (session->isRecording())
    {
        g.setColour (colours::record);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 20.0f, 3.0f);
    }
}

void RecordScreen::resized()
{
    auto r = getLocalBounds().reduced (touch::gutter, 0).withTrimmedTop (getProperties()["safeTop"]);

    repaint();

    for (auto* c : getChildren())
        c->setVisible (false);

    if (session == nullptr)
    {
        r.removeFromTop (108);
        newButton.setBounds (r.removeFromTop (56));
        r.removeFromTop (16);
        songsView.setBounds (r.withTrimmedBottom (8));
        songs->setSize (songsView.getWidth() - 4, songs->getHeight());
        newButton.setVisible (true);
        songsView.setVisible (true);
        return;
    }

    auto top = r.removeFromTop (touch::row);
    back.setBounds (top.removeFromLeft (100).withSizeKeepingCentre (100, touch::minimum));
    more.setBounds (top.removeFromRight (touch::minimum + 8).withSizeKeepingCentre (touch::minimum + 8, touch::minimum));
    output.setBounds (top.removeFromRight (touch::minimum).withSizeKeepingCentre (touch::minimum, touch::minimum));

    auto bottom = r.removeFromBottom (210);
    addTrackButton.setBounds (r.removeFromBottom (56).withTrimmedTop (8).removeFromLeft (120));
    tracksView.setBounds (r);

    int y = 0;
    for (auto* row : rows)
    {
        row->setBounds (0, y, r.getWidth() - 4, 122);
        y += row->getHeight();
    }
    trackList.setSize (r.getWidth() - 4, y);

    position.setBounds (bottom.removeFromTop (30));
    bottom.removeFromTop (26);
    auto transport = bottom.removeFromTop (92);
    rec.setBounds (transport.withSizeKeepingCentre (84, 84));
    play.setBounds (transport.withSizeKeepingCentre (62, 62).translated (-92, 0));
    toStart.setBounds (transport.withSizeKeepingCentre (44, 44).withX (transport.getX()));
    share.setBounds (transport.withSizeKeepingCentre (90, 44).translated (120, 0).withRight (transport.getRight()));
    bottom.removeFromTop (8);
    auto row = bottom.removeFromTop (48);
    click.setBounds (row.removeFromRight (120));
    hear.setBounds (row.withTrimmedRight (16));

    for (juce::Component* c : std::initializer_list<juce::Component*> { &back, &more, &output, &addTrackButton, &tracksView, &position, &rec, &play, &toStart, &share, &click, &hear })
        c->setVisible (true);
}
}
