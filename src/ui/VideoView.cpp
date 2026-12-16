#include "VideoView.h"
#include "Widgets.h"

namespace ts
{
namespace
{
    juce::String clock (double s)
    {
        s = juce::jmax (0.0, s);
        auto m = (int) (s / 60.0);
        return juce::String (m) + ":" + juce::String (s - m * 60.0, 1).paddedLeft ('0', 4);
    }

    const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 ")), times (juce::CharPointer_UTF8 (" \xc3\x97 "));

    bool isVideoFile (const juce::File& f)
    {
        return f.hasFileExtension ("mov;mp4;m4v;mkv;avi;webm;mts;3gp");
    }

    bool isAudioFile (const juce::File& f)
    {
        return f.hasFileExtension ("wav;aif;aiff;mp3;m4a;aac;flac;ogg;caf");
    }

    void caps (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r)
    {
        g.setColour (colours::dim);
        g.setFont (fonts::caps (11.0f));
        g.drawText (text, r, juce::Justification::centredLeft);
    }
}

//==============================================================================
/** Two or three choices side by side, one lit. */
class VideoView::Segmented : public juce::Component
{
public:
    Segmented (juce::StringArray i, juce::Colour on) : items (std::move (i)), onColour (on) {}

    juce::StringArray items;
    int selected = 0;
    juce::Colour onColour;
    std::function<void (int)> onSelect;

    void setSelected (int i)
    {
        if (i != selected) { selected = i; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (colours::well);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (colours::line);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);

        for (int i = 0; i < items.size(); ++i)
        {
            auto cell = cellBounds (i);
            auto on = i == selected;

            if (on)
            {
                g.setColour (onColour);
                g.fillRoundedRectangle (cell, 6.0f);
            }

            g.setColour (on ? (onColour == colours::accent ? juce::Colours::white : colours::text) : colours::dim);
            g.setFont (fonts::ui (12.5f, on ? fonts::Weight::semibold : fonts::Weight::regular));
            g.drawText (items[i], cell, juce::Justification::centred);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < items.size(); ++i)
            if (cellBounds (i).contains (e.position) && i != selected)
            {
                if (onSelect) onSelect (i);
                return;
            }
    }

private:
    juce::Rectangle<float> cellBounds (int i) const
    {
        auto r = getLocalBounds().toFloat().reduced (3.0f);
        auto w = r.getWidth() / (float) items.size();
        return r.withX (r.getX() + w * (float) i).withWidth (w);
    }
};

/** The round violet play / pause button. */
class VideoView::PlayButton : public juce::Button
{
public:
    PlayButton() : juce::Button ("Play") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    bool playing = false;

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (down ? colours::accent.darker (0.2f) : over ? colours::accent.brighter (0.15f) : colours::accent);
        g.fillEllipse (r);
        g.setColour (juce::Colours::white);
        auto icon = r.withSizeKeepingCentre (12.0f, 12.0f);

        if (playing)
        {
            g.fillRect (icon.withWidth (4.0f));
            g.fillRect (icon.withLeft (icon.getRight() - 4.0f));
        }
        else
        {
            juce::Path p;
            p.addTriangle (icon.getX() + 1.5f, icon.getY(), icon.getX() + 1.5f, icon.getBottom(), icon.getRight() + 1.0f, icon.getCentreY());
            g.fillPath (p);
        }
    }
};

/** The big Export button. */
class VideoView::BigButton : public juce::Button
{
public:
    BigButton (const juce::String& text) : juce::Button (text) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat();
        auto a = colours::accent, b = juce::Colour (0xff5a2ee0);

        if (over) { a = a.brighter (0.1f); b = b.brighter (0.1f); }
        if (down) { a = a.darker (0.1f); b = b.darker (0.1f); }

        g.setGradientFill (juce::ColourGradient (a, r.getTopLeft(), b, r.getBottomRight(), false));
        g.setOpacity (isEnabled() ? 1.0f : 0.5f);
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (juce::Colours::white);
        g.setFont (fonts::ui (14.5f, fonts::Weight::semibold));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
    }
};

//==============================================================================
/** Pictures for while paused, decoded one at a time on a background thread with its own FrameSource (so
    nothing of it is shared with the message thread). The newest preview request wins over older ones and
    over timeline tiles; finished pictures are handed back by value. */
class VideoView::Stills
{
public:
    struct Picture { double time = 0; juce::Image image; bool tile = false; };

    /** `ready` is called on the background thread after each picture. */
    Stills (const juce::File& proxy, std::function<void()> ready)
    {
        thread = std::thread ([this, proxy, ready] { run (proxy, ready); });
    }

    ~Stills()
    {
        {
            std::lock_guard<std::mutex> l (lock);
            quit = true;
        }

        wake.notify_all();
        thread.join();   // at most the one picture being decoded
    }

    void want (double time, bool tile)
    {
        {
            std::lock_guard<std::mutex> l (lock);
            (tile ? tileWanted : wanted) = time;
        }

        wake.notify_all();
    }

    /** The pictures finished since the last call, oldest first. */
    std::vector<Picture> take()
    {
        std::lock_guard<std::mutex> l (lock);
        return std::exchange (done, {});
    }

private:
    void run (const juce::File& proxy, const std::function<void()>& ready)
    {
        std::unique_ptr<FrameSource> decoder;

        for (;;)
        {
            Picture p;
            {
                std::unique_lock<std::mutex> l (lock);
                wake.wait (l, [this] { return quit || wanted || tileWanted; });

                if (quit)
                    return;

                p.tile = ! wanted.has_value();
                auto& slot = p.tile ? tileWanted : wanted;
                p.time = *slot;
                slot.reset();
            }

            if (decoder == nullptr)
                decoder = std::make_unique<FrameSource> (proxy);   // reads the proxy's size here, off the message thread

            p.image = decoder->stillAt (p.time);
            {
                std::lock_guard<std::mutex> l (lock);
                done.push_back (std::move (p));
            }

            ready();
        }
    }

    std::mutex lock;
    std::condition_variable wake;
    std::optional<double> wanted, tileWanted;
    std::vector<Picture> done;
    bool quit = false;
    std::thread thread;
};

//==============================================================================
/** The picture as export makes it, centred in its well; with the tag, the status line and the face ring. */
class VideoView::Preview : public juce::Component
{
public:
    juce::Image image;
    float black = 0;             // the fade: 0 = none .. 1 = black
    juce::String tag, status, empty, emptyDetail;
    juce::Colour statusColour = colours::ok;
    float aspect = 9.0f / 16.0f; // width / height of what is shown
    std::optional<juce::Rectangle<float>> cropBox;   // while picking a face: the crop, in the frame's 0..1
    juce::Rectangle<int> pill;   // under the transport buttons
    juce::Point<float> ring;     // 0..1 in the frame
    double ringUntil = 0;
    bool picking = false;
    std::function<void (juce::Point<float>)> onClick;   // 0..1 in the frame

    /** Where the picture sits. */
    juce::Rectangle<float> frameBounds() const
    {
        auto area = getLocalBounds().toFloat().reduced (24.0f, 30.0f).withTrimmedBottom (28.0f);
        auto h = juce::jmin (area.getHeight(), area.getWidth() / aspect);
        return juce::Rectangle<float> (h * aspect, h).withCentre (area.getCentre()).toNearestInt().toFloat();
    }

    void paint (juce::Graphics& g) override
    {
        auto box = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (colours::well);
        g.fillRoundedRectangle (box, 12.0f);
        g.setColour (colours::raised);
        g.drawRoundedRectangle (box, 12.0f, 1.0f);

        if (empty.isNotEmpty())
        {
            auto r = getLocalBounds().withSizeKeepingCentre (760, 130).translated (0, -40);
            g.setColour (colours::text);
            g.setFont (fonts::ui (24.0f, fonts::Weight::bold));
            g.drawText (empty, r.removeFromTop (36), juce::Justification::centred);
            g.setColour (colours::dim);
            g.setFont (fonts::ui (14.0f));
            g.drawFittedText (emptyDetail, r.removeFromTop (44), juce::Justification::centred, 2, 1.0f);
            return;
        }

        auto f = frameBounds();
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 30, { 0, 10 }).drawForRectangle (g, f.toNearestInt());
        g.setColour (juce::Colours::black);
        g.fillRect (f);

        if (image.isValid())
        {
            g.drawImage (image, f);

            if (black > 0)
            {
                g.setColour (juce::Colours::black.withAlpha (black));
                g.fillRect (f);
            }
        }
        else
        {
            g.setColour (colours::faint);
            g.setFont (fonts::ui (13.0f));
            g.drawText ("Getting the preview ready...", f, juce::Justification::centred);
        }

        if (cropBox)
        {
            auto c = juce::Rectangle<float> (f.getX() + cropBox->getX() * f.getWidth(), f.getY() + cropBox->getY() * f.getHeight(),
                                             cropBox->getWidth() * f.getWidth(), cropBox->getHeight() * f.getHeight());
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillRect (f.withRight (c.getX()));
            g.fillRect (f.withLeft (c.getRight()));
            g.fillRect (c.withBottom (c.getY()).withY (f.getY()));
            g.fillRect (c.withY (c.getBottom()).withBottom (f.getBottom()));
            g.setColour (juce::Colours::white.withAlpha (0.8f));
            g.drawRect (c, 1.0f);
            g.setColour (colours::text);
            g.setFont (fonts::ui (12.5f, fonts::Weight::semibold));
            g.drawText ("Click the face to follow", f.withHeight (34.0f), juce::Justification::centred);
        }

        if (juce::Time::getMillisecondCounterHiRes() < ringUntil)
        {
            auto c = juce::Point<float> (f.getX() + ring.x * f.getWidth(), f.getY() + ring.y * f.getHeight());
            auto radius = f.getHeight() * 0.13f;
            g.setColour (colours::teal.withAlpha (0.15f));
            g.drawEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c).expanded (3.0f), 4.0f);
            g.setColour (colours::teal);
            g.drawEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c), 2.0f);
        }

        if (! pill.isEmpty())
        {
            g.setColour (colours::panel);
            g.fillRoundedRectangle (pill.toFloat(), 22.0f);
            g.setColour (colours::line);
            g.drawRoundedRectangle (pill.toFloat().reduced (0.5f), 22.0f, 1.0f);
        }

        // The format tag, top left, and the status line, bottom left.
        if (tag.isNotEmpty())
        {
            g.setFont (fonts::ui (11.0f));
            auto w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), tag) + 18.0f;
            auto t = juce::Rectangle<float> (16.0f, 14.0f, w, 22.0f);
            g.setColour (colours::panel.withAlpha (0.8f));
            g.fillRoundedRectangle (t, 6.0f);
            g.setColour (colours::line);
            g.drawRoundedRectangle (t.reduced (0.5f), 6.0f, 1.0f);
            g.setColour (colours::dim);
            g.drawText (tag, t, juce::Justification::centred);
        }

        if (status.isNotEmpty())
        {
            auto right = pill.isEmpty() ? (float) getWidth() * 0.5f : (float) pill.getX() - 12.0f;   // all the room left of the transport
            auto line = juce::Rectangle<float> (16.0f, (float) getHeight() - 34.0f, right - 16.0f, 20.0f);
            g.setColour (statusColour);
            g.fillEllipse (line.getX(), line.getCentreY() - 3.5f, 7.0f, 7.0f);
            g.setColour (colours::dim);
            g.setFont (fonts::ui (12.0f));
            g.drawFittedText (status, line.withTrimmedLeft (15.0f).toNearestInt(), juce::Justification::centredLeft, 2, 0.9f);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto f = frameBounds();

        if (onClick && image.isValid() && f.contains (e.position) && e.mouseWasClicked())
            onClick ({ (e.position.x - f.getX()) / f.getWidth(), (e.position.y - f.getY()) / f.getHeight() });
    }
};

//==============================================================================
VideoView::VideoView (AppContext& a, const juce::File& lib)
    : app (a), libraryDir (lib), controller (a.engine, a.activeSong, lib), timeline (controller)
{
    setWantsKeyboardFocus (true);
    hasTools = findFfmpeg().has_value() && findFfprobe().has_value();
    controller.addChangeListener (this);

    preview = std::make_unique<Preview>();
    preview->onClick = [this] (juce::Point<float> p) { markAt (p); };
    addAndMakeVisible (*preview);

    modes = std::make_unique<Segmented> (juce::StringArray { "Studio", "Karaoke", "Video" }, colours::raised2);
    modes->selected = 2;
    modes->onSelect = [this] (int i)
    {
        if (i == 0 && onSwitchToStudio) onSwitchToStudio();
        if (i == 1 && onSwitchToKaraoke) onSwitchToKaraoke();
    };
    addAndMakeVisible (*modes);

    shape = std::make_unique<Segmented> (juce::StringArray { "Landscape", "Portrait" }, colours::accent);
    shape->onSelect = [this] (int i) { controller.setOrientation (i == 0 ? Orientation::landscape : Orientation::portrait); };
    addChildComponent (*shape);

    formatBox.onChange = [this]
    {
        auto i = formatBox.getSelectedItemIndex();

        if (juce::isPositiveAndBelow (i, (int) shownFormats.size()))
            controller.setFormat (shownFormats[(size_t) i].id);
    };
    addChildComponent (formatBox);

    zoom.setRange (1.0, 2.0, 0.01);
    zoom.setDoubleClickReturnValue (true, 1.0);
    zoom.setColour (juce::Slider::trackColourId, colours::accent);
    zoom.onValueChange = [this] { controller.setFraming ((float) zoom.getValue() - 1.0f); };
    addChildComponent (zoom);

    pickButton.setTooltip ("Click a face in the picture to follow it");
    pickButton.onClick = [this] { setPicking (! picking); };
    addChildComponent (pickButton);

    playButton = std::make_unique<PlayButton>();
    playButton->setTooltip ("Play or pause (Space)");
    playButton->onClick = [this] { togglePlay(); };
    toStartButton.setTooltip ("Back to the start of the cut");
    toStartButton.onClick = [this] { seek (controller.project().trimStart); };
    timeLabel.setFont (fonts::mono (13.0f, fonts::Weight::regular));
    timeLabel.setColour (juce::Label::textColourId, colours::text);
    timeLabel.setJustificationType (juce::Justification::centredLeft);
    timeLabel.setInterceptsMouseClicks (false, false);
    beforeButton.setTooltip ("Shows the picture without the look while held");
    beforeButton.onStateChange = [this]
    {
        if (beforeButton.isDown() != before) { before = beforeButton.isDown(); render(); }
    };

    for (auto* c : std::initializer_list<juce::Component*> { playButton.get(), &toStartButton, &timeLabel, &beforeButton })
        addChildComponent (c);

    exportButton = std::make_unique<BigButton> ("Export video");
    exportButton->onClick = [this] { startExport(); };
    addChildComponent (*exportButton);
    cancelButton.onClick = [this] { cancelExport(); };
    showButton.onClick = [this] { exported.revealToUser(); };
    addChildComponent (progressBar);
    addChildComponent (cancelButton);
    addChildComponent (showButton);

    chooseButton.onClick = [this] { chooseVideo(); };
    installButton.onClick = [this] { if (app.openSetup) app.openSetup(); };
    addChildComponent (chooseButton);
    addChildComponent (installButton);

    timeline.onSeek = [this] (double t) { seek (t); };
    timeline.onChooseSong = [this] { chooseSong(); };
    addChildComponent (timeline);

    lookPanel.onChange = [this] (const LookSettings& s) { controller.setLook (s); };
    addChildComponent (lookPanel);

    // Space always plays: no button or slider keeps the keyboard.
    std::function<void (juce::Component&)> noFocus = [&] (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            child->setWantsKeyboardFocus (false);
            child->setMouseClickGrabsKeyboardFocus (false);
            noFocus (*child);
        }
    };
    noFocus (*this);

    refresh();
}

VideoView::~VideoView()
{
    stopTimer();
    stills = nullptr;
    cancelExport();

    if (exporting != nullptr && exporting->thread.joinable())
        exporting->thread.join();   // ffmpeg is stopped and the partial file removed before the window goes

    frames = nullptr;
    controller.removeChangeListener (this);
}

//==============================================================================
void VideoView::opened (juce::Result r)
{
    frames = nullptr;
    stills = nullptr;
    source = {};
    sourceTime = stillTime = -1;
    renderKey = {};
    picking = false;
    wasPlaying = false;

    if (exporting == nullptr)
    {
        exportNote = {};
        exported = juce::File();
    }

    if (r.failed())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Video", r.getErrorMessage());
        refresh();
        return;
    }

    app.properties.getUserSettings()->setValue (lastProjectKey, controller.project().folder.getFullPathName());
    timeline.refresh();
    refresh();
    resized();
}

void VideoView::importVideo (const juce::File& video, const juce::File& song)
{
    opened (controller.importVideo (video, song));
}

void VideoView::open (const juce::File& folder)
{
    opened (controller.open (folder));
}

void VideoView::newVideo()
{
    frames = nullptr;
    stills = nullptr;
    controller.close();
    app.properties.getUserSettings()->removeValue (lastProjectKey);
    refresh();
    resized();
}

void VideoView::chooseVideo()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a video", juce::File::getSpecialLocation (juce::File::userMoviesDirectory),
                                                   "*.mov;*.mp4;*.m4v;*.mkv;*.avi;*.webm;*.mts;*.3gp");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        if (fc.getResult().existsAsFile())
            importVideo (fc.getResult());
    });
}

void VideoView::chooseSong()
{
    if (! controller.isOpen())
        return;

    chooser = std::make_unique<juce::FileChooser> ("Choose the song", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   "*.wav;*.aif;*.aiff;*.mp3;*.m4a;*.aac;*.flac;*.ogg;*.caf");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        if (fc.getResult().existsAsFile())
            controller.setSong (fc.getResult());
    });
}

void VideoView::useCameraSound()
{
    if (controller.isOpen())
        controller.setSong ({});
}

//==============================================================================
void VideoView::startExport()
{
    if (! controller.isOpen() || exporting != nullptr)
        return;

    if (auto& video = controller.project().video; ! video.existsAsFile())
    {
        exportNote = "Tracksmith can't find " + video.getFileName() + ". Put it back to export.";
        repaint();
        return;
    }

    if (controller.busy())
    {
        exportNote = "Export can start once this is done: " + controller.status();
        repaint();
        return;
    }

    controller.pause();
    auto job = std::make_unique<ExportJob>();
    job->project = controller.project().folder;
    job->work = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Tracksmith").getNonexistentChildFile ("export", {}, false);
    job->plan = planExport (controller.project(), &controller.facePath(), job->work, exportDestination (controller.project()));
    exporting = std::move (job);
    exportNote = "Preparing the sound...";
    exportProgress = 0;
    progressBar.setTextToDisplay (exportNote);
    refresh();

    // The song renders on the message thread (as Studio's export does): the window shows that first.
    if (auto* peer = getPeer())
        peer->performAnyPendingRepaintsNow();

    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<VideoView> (this)]
    {
        if (safe != nullptr)
            safe->renderAndEncode();
    });
}

void VideoView::renderAndEncode()
{
    auto* j = exporting.get();

    if (j == nullptr)
        return;

    // A New or Open queued before this ran leaves no song (or another one) to render.
    auto moved = ! controller.isOpen() || controller.project().folder != j->project;
    auto rendered = j->stop || moved ? juce::Result::fail ("Export stopped.")
                  : j->work.createDirectory() ? renderSong (*controller.songSession(), controller.project(), j->plan.songWav)
                  : juce::Result::fail ("Tracksmith couldn't make a work folder for the export. Check there's free disk space.");

    progressBar.setTextToDisplay ({});

    if (rendered.failed())
    {
        j->work.deleteRecursively();
        exportNote = rendered.getErrorMessage();
        exporting = nullptr;
        refresh();
        return;
    }

    j->thread = std::thread ([j]
    {
        j->result = exportVideo (j->plan, [j] (float f) { j->progress = f; return ! j->stop.load(); });
        j->work.deleteRecursively();
        j->done = true;
    });

    exportNote = {};
    refresh();
}

void VideoView::cancelExport()
{
    if (exporting != nullptr)
        exporting->stop = true;
}

void VideoView::exportTick()
{
    if (exporting == nullptr)
        return;

    exportProgress = exporting->progress;

    if (! exporting->done)
        return;

    exporting->thread.join();
    auto& r = exporting->result;

    if (r.wasOk())
    {
        exported = exporting->plan.destination;
        exportNote = "Saved as " + exported.getFileName();
    }
    else
    {
        exportNote = exporting->stop ? "Export stopped." : r.getErrorMessage();
    }

    exporting = nullptr;
    refresh();
}

void VideoView::seek (double t)
{
    controller.seek (t);

    if (frames != nullptr && controller.isPlaying())
        frames->playFrom (t);
}

void VideoView::togglePlay()
{
    if (! controller.isOpen())
        return;

    if (controller.isPlaying())
    {
        controller.pause();
        return;
    }

    setPicking (false);
    controller.play();

    if (frames != nullptr && controller.isPlaying())
        frames->playFrom (controller.position());

    wasPlaying = controller.isPlaying();
}

void VideoView::windowActivated()
{
    controller.windowActivated();
    hasTools = findFfmpeg().has_value() && findFfprobe().has_value();
    refresh();
    resized();
    grabKeyboardFocus();
}

//==============================================================================
void VideoView::setPicking (bool on)
{
    if (on == picking)
        return;

    picking = on && controller.isOpen();

    if (picking)
        controller.pause();

    pickButton.setToggleState (picking, juce::dontSendNotification);
    renderKey = {};
    render();
}

void VideoView::markAt (juce::Point<float> p)
{
    if (! controller.isOpen() || controller.isPlaying() || sourceTime < 0 || ! (picking || cropsFrame (controller.project())))
        return;

    auto& info = controller.project().info;
    auto crop = picking ? CropRect { 0, 0, (float) info.width, (float) info.height } : controller.cropAt (sourceTime);
    controller.markFace (sourceTime, crop.x + p.x * crop.w, crop.y + p.y * crop.h);

    // The ring shows where the click landed, in the picture shown after picking.
    auto after = controller.cropAt (sourceTime);
    auto sx = crop.x + p.x * crop.w, sy = crop.y + p.y * crop.h;
    preview->ring = { (sx - after.x) / after.w, (sy - after.y) / after.h };
    preview->ringUntil = juce::Time::getMillisecondCounterHiRes() + 1000.0;
    setPicking (false);
}

//==============================================================================
void VideoView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refresh();
}

void VideoView::refresh()
{
    auto open = controller.isOpen() && toolsReady();
    auto& p = controller.project();

    for (auto* c : std::initializer_list<juce::Component*> { shape.get(), &formatBox, &zoom, playButton.get(), &toStartButton, &timeLabel,
                                                             &beforeButton, &timeline, &lookPanel })
        c->setVisible (open);

    exportButton->setVisible (open && exporting == nullptr);
    progressBar.setVisible (open && exporting != nullptr);
    cancelButton.setVisible (open && exporting != nullptr);
    showButton.setVisible (open && exporting == nullptr && exported.existsAsFile());
    chooseButton.setVisible (toolsReady() && ! controller.isOpen());
    installButton.setVisible (! toolsReady());
    preview->empty = ! toolsReady() ? "Video needs the video tools"
                   : ! controller.isOpen() ? "Put your song and your camera together" : "";
    preview->emptyDetail = ! toolsReady() ? "Tracksmith reads and writes video with ffmpeg. It installs in one click from Setup."
                         : "Drop a video here, with its song if you like, or choose one. "
                           "The song is lined up with the camera's sound, then trim, fade, frame and grade.";

    // Before anything else: the song's session may be gone, and the waveform must let go of it.
    timeline.refresh();

    // 30 Hz with a project open, 2 Hz (the export and the tools check) without; not restarted when unchanged.
    if (auto ms = open ? 1000 / 30 : 1000 / 2; getTimerInterval() != ms)
        startTimer (ms);

    if (! open || ! cropsFrame (p))
        setPicking (false);   // Pick face is hidden: no picking without it

    if (! open)
    {
        pickButton.setVisible (false);
        repaint();
        return;
    }

    shape->setSelected (p.orientation == Orientation::landscape ? 0 : 1);

    auto formats = formatsFor (p.orientation, p.info);
    auto same = formats.size() == shownFormats.size()
             && std::equal (formats.begin(), formats.end(), shownFormats.begin(), [] (auto& x, auto& y) { return x.id == y.id; });

    if (! same)
    {
        shownFormats = formats;
        formatBox.clear (juce::dontSendNotification);

        for (size_t i = 0; i < formats.size(); ++i)
            formatBox.addItem (formats[i].name + "  " + juce::String (formats[i].width) + times.trim() + juce::String (formats[i].height), (int) i + 1);
    }

    auto out = p.outputFormat();

    for (size_t i = 0; i < shownFormats.size(); ++i)
        if (shownFormats[i].id == out.id)
            formatBox.setSelectedItemIndex ((int) i, juce::dontSendNotification);

    if (! zoom.isMouseButtonDown())
        zoom.setValue (1.0 + p.framing, juce::dontSendNotification);

    pickButton.setVisible (cropsFrame (p));

    if (! lookPanel.isDragging())
        lookPanel.setLook (p.look);

    auto size = outputSize (p);
    preview->tag = out.name + dot + juce::String (size.x) + times + juce::String (size.y);

    // The status line: what the jobs are doing, what they had to say, or that all is ready.
    auto status = controller.status();
    preview->statusColour = controller.busy() ? colours::accent : status.isNotEmpty() ? colours::amber : colours::ok;

    if (status.isEmpty())
        status = (p.song != juce::File() ? juce::String ("Song lined up") : juce::String ("Playing the camera's sound"))
               + (controller.facesFound() ? dot + "Face found" : juce::String());

    preview->status = status;
    refreshLook();
    render();
    repaint();
}

void VideoView::refreshLook()
{
    auto want = paramsFor (controller.project().look);
    auto now = juce::Time::getMillisecondCounterHiRes();
    lookPending = false;

    // While Vignette is dragged, its mask is rebuilt at most every 150 ms.
    if (! juce::exactlyEqual (want.vignette, shownParams.vignette))
    {
        if (lookPanel.isDragging() && now - vignetteAt < 150.0)
        {
            want.vignette = shownParams.vignette;
            lookPending = true;
        }
        else
        {
            vignetteAt = now;
        }
    }

    if (std::memcmp (&want, &shownParams, sizeof (LookParams)) == 0)
        return;

    shownParams = want;
    look.set (want);
    renderKey = {};
}

//==============================================================================
void VideoView::timerCallback()
{
    exportTick();

    // The video tools may have been installed from Setup meanwhile (the timer runs at 2 Hz without them).
    if (! hasTools)
    {
        if (++ticks % 4 == 0 && findFfmpeg() && findFfprobe())
        {
            hasTools = true;
            refresh();
            resized();
        }

        return;
    }

    if (! controller.isOpen())
        return;

    // The preview copy is written whole, then moved into place: looked for twice a second.
    if (frames == nullptr && ++ticks % 15 == 0 && controller.proxyFile().existsAsFile())
    {
        frames = std::make_unique<FrameSource> (controller.proxyFile());
        stills = std::make_unique<Stills> (controller.proxyFile(), [safe = juce::Component::SafePointer<VideoView> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->stillsArrived(); });
        });
        thumbWaiting = false;
        stillTime = -1;
    }

    auto playing = controller.isPlaying();
    auto pos = controller.position();

    if (playing != wasPlaying)
    {
        wasPlaying = playing;

        if (frames != nullptr)
            playing ? frames->playFrom (pos) : frames->stop();

        stillTime = -1;
    }

    if (playButton->playing != playing)   // togglePlay already set wasPlaying, so this is checked on its own
    {
        playButton->playing = playing;
        playButton->repaint();
    }

    if (frames != nullptr)
    {
        if (playing)
        {
            auto f = frames->frameAt (pos);

            if (f.isValid() && f != source)
                showFrame (f, pos);
        }
        else if (! juce::exactlyEqual (pos, stillTime))
        {
            stillTime = pos;
            stills->want (pos, false);   // the picture shown stays until this one arrives
        }
        else
        {
            askThumbnail();
        }
    }

    if (lookPending)
    {
        refreshLook();
        render();
    }

    timeLabel.setText (clock (pos) + " / " + clock (controller.project().info.duration), juce::dontSendNotification);
    timeline.setPosition (pos);

    if (preview->ringUntil > 0)
    {
        if (juce::Time::getMillisecondCounterHiRes() > preview->ringUntil)
            preview->ringUntil = 0;

        preview->repaint();
    }
}

void VideoView::stillsArrived()
{
    if (stills == nullptr)
        return;

    for (auto& p : stills->take())
    {
        if (p.tile)
        {
            thumbWaiting = false;
            timeline.setThumbnail (p.time, p.image);
        }
        else if (p.image.isValid() && ! controller.isPlaying() && juce::exactlyEqual (p.time, stillTime))
        {
            showFrame (p.image, p.time);
        }
    }

    askThumbnail();
}

void VideoView::askThumbnail()
{
    // One tile at a time, only while paused: the stream and the preview's picture come first.
    if (stills == nullptr || thumbWaiting || controller.isPlaying())
        return;

    if (auto t = timeline.missingThumbnail(); t >= 0)
    {
        thumbWaiting = true;
        stills->want (t, true);
    }
}

void VideoView::showFrame (const juce::Image& f, double time)
{
    source = f;
    sourceTime = time;
    renderKey = {};
    render();
}

void VideoView::render()
{
    if (! controller.isOpen() || ! source.isValid())
    {
        preview->image = {};
        preview->repaint();
        return;
    }

    auto& p = controller.project();
    auto& info = p.info;
    auto frame = (int) std::lround (sourceTime * info.fps);
    auto crop = picking ? CropRect { 0, 0, (float) info.width, (float) info.height } : controller.cropAt (sourceTime);
    auto size = outputSize (p);
    preview->aspect = picking ? (float) info.width / (float) info.height : (float) size.x / (float) size.y;
    auto box = preview->frameBounds();
    auto w = juce::jmax (2, juce::roundToInt (box.getWidth())), h = juce::jmax (2, juce::roundToInt (box.getHeight()));

    // The fades to black, inside the cut.
    auto [in, outFade] = p.effectiveFades();
    auto end = p.trimEnd < 0 ? info.duration : p.trimEnd;
    auto t = sourceTime;
    auto level = 1.0;

    if (t >= p.trimStart && t <= end)
    {
        if (in > 0 && t < p.trimStart + in)   level = (t - p.trimStart) / in;
        if (outFade > 0 && t > end - outFade) level = juce::jmin (level, (end - t) / outFade);
    }

    preview->black = picking ? 0.0f : (float) (1.0 - juce::jlimit (0.0, 1.0, level));
    preview->picking = picking;

    // Nothing that changes the picture since the last time: keep it.
    auto key = juce::String (crop.x) + "," + juce::String (crop.y) + "," + juce::String (crop.w) + "," + juce::String (w) + "x" + juce::String (h)
             + (before ? "b" : "") + (picking ? "p" : "");

    if (key == renderKey && preview->image.isValid())
    {
        preview->repaint();
        return;
    }

    renderKey = key;

    // Cut and scale from the preview copy, then grade at the size shown (export does the same at full size).
    auto scale = (float) source.getWidth() / (float) juce::jmax (1, info.width);
    juce::Image out (juce::Image::RGB, w, h, false);
    {
        juce::Graphics g (out);
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (source, 0, 0, w, h, juce::roundToInt (crop.x * scale), juce::roundToInt (crop.y * scale),
                     juce::jmax (1, juce::roundToInt (crop.w * scale)), juce::jmax (1, juce::roundToInt (crop.h * scale)));
    }

    if (! before && ! picking)
        look.apply (out, vignetteCut (crop, controller.facePath(), frame, w, h));

    preview->image = out;
    preview->cropBox.reset();

    if (picking)
    {
        auto c = controller.cropAt (sourceTime);
        preview->cropBox = juce::Rectangle<float> (c.x / (float) info.width, c.y / (float) info.height, c.w / (float) info.width, c.h / (float) info.height);
    }

    preview->repaint();
}

//==============================================================================
void VideoView::paint (juce::Graphics& g)
{
    g.fillAll (colours::base);

    // Top bar: the logo, the project, the modes.
    g.setColour (colours::panel);
    g.fillRect (topBar);
    g.setColour (colours::line);
    g.fillRect (topBar.withTop (topBar.getBottom() - 1));

    auto r = topBar.reduced (16, 0);
    auto logo = r.removeFromLeft (22).withSizeKeepingCentre (22, 22).toFloat();
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (logo, 6.0f);
        g.reduceClipRegion (clip);
        g.drawImage (logoImage(), logo, juce::RectanglePlacement::fillDestination);
    }
    r.removeFromLeft (14);

    auto name = controller.isOpen() ? controller.project().folder.getFileName() : juce::String();
    g.setFont (fonts::ui (13.5f, fonts::Weight::semibold));
    g.setColour (colours::text);
    auto nameWidth = name.isEmpty() ? 0 : juce::jmin (r.getWidth() - 400, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 14);
    g.drawText (name, r.removeFromLeft (nameWidth), juce::Justification::centredLeft, true);
    g.setColour (colours::faint);
    g.setFont (fonts::ui (13.0f));
    g.drawText ("Video", r, juce::Justification::centredLeft);

    // Right panel
    g.setColour (colours::panel);
    g.fillRect (side);
    g.setColour (colours::line);
    g.fillRect (side.withWidth (1));

    if (controller.isOpen() && toolsReady())
    {
        auto s = side.reduced (16);
        caps (g, "SHAPE", s.withHeight (18));
        caps (g, "FACE", shape->getBounds().withY (formatBox.getBottom() + 16).withHeight (18));

        g.setFont (fonts::ui (12.0f));
        g.setColour (colours::text);
        g.drawText ("Zoom", faceRow.withWidth (70), juce::Justification::centredLeft);
        g.setFont (fonts::ui (11.0f));
        g.setColour (colours::faint);
        g.drawText ("Wide", zoom.getBounds().withWidth (40).translated (-40, 0), juce::Justification::centredLeft);
        g.drawText ("Close", zoom.getBounds().withX (zoom.getRight() + 8).withWidth (40), juce::Justification::centredLeft);
        g.setColour (colours::dim);
        g.setFont (fonts::mono (11.0f, fonts::Weight::regular));
        g.drawText (juce::String (controller.zoom(), 1) + "x", faceRow.removeFromRight (36), juce::Justification::centredRight);

        // Whose face the crop follows, beside Pick face.
        auto& p = controller.project();
        juce::String following = ! cropsFrame (p) ? "The whole picture: no crop"
                               : picking ? "Click a face in the picture"
                               : p.face.time >= 0 ? "Following: the face you marked"
                               : controller.facesFound() ? "Following: the main face"
                               : controller.status().startsWith ("Finding") ? "Looking for faces..."
                               : "No face found: the crop stays centred";
        auto followRow = juce::Rectangle<int> (s.getX(), faceRow.getBottom() + 4, s.getWidth(), 26);

        if (pickButton.isVisible())
            followRow.removeFromLeft (pickButton.getWidth() + 10);

        g.setFont (fonts::ui (12.0f));
        g.setColour (colours::dim);
        g.drawText (following, followRow, juce::Justification::centredLeft, true);

        auto size = outputSize (p);
        auto line = exportButton->getBounds().translated (0, exportButton->getHeight() + 6).withHeight (18);
        g.setColour (exportNote.isNotEmpty() ? colours::dim : colours::faint);
        g.setFont (fonts::ui (11.0f));

        if (showButton.isVisible())
            line.setRight (showButton.getX() - 8);

        g.drawText (exportNote.isNotEmpty() ? exportNote : "MP4" + dot + juce::String (size.x) + times + juce::String (size.y) + dot + "to Music / Tracksmith Exports",
                    line, exportNote.isNotEmpty() ? juce::Justification::centredLeft : juce::Justification::centred, true);
    }

    if (dragging)
    {
        g.setColour (colours::accent.withAlpha (0.12f));
        g.fillRoundedRectangle (stage.toFloat().reduced (14.0f), 12.0f);
    }
}

void VideoView::resized()
{
    auto r = getLocalBounds();
    topBar = r.removeFromTop (44);
    modes->setBounds (topBar.reduced (16, 0).removeFromRight (210).withSizeKeepingCentre (210, 32));

    side = r.removeFromRight (340);
    stage = r;

    auto st = stage.reduced (14, 0).withTrimmedBottom (14);
    auto open = controller.isOpen() && toolsReady();

    if (open)
    {
        timeline.setBounds (st.removeFromBottom (196));
        st.removeFromBottom (12);
    }

    preview->setBounds (st.withTrimmedTop (14));
    auto pv = preview->getBounds();

    auto centre = pv.withSizeKeepingCentre (200, 40).translated (0, 50);
    chooseButton.setBounds (centre);
    installButton.setBounds (centre);

    // Transport: a pill centred at the bottom of the preview (the preview paints it); Before on the right.
    transportBox = juce::Rectangle<int> (216, 44).withCentre ({ pv.getCentreX(), pv.getBottom() - 34 });
    preview->pill = open ? transportBox - pv.getPosition() : juce::Rectangle<int>();
    auto t = transportBox.reduced (12, 6);
    toStartButton.setBounds (t.removeFromLeft (30).withSizeKeepingCentre (28, 28));
    t.removeFromLeft (8);
    playButton->setBounds (t.removeFromLeft (32).withSizeKeepingCentre (32, 32));
    t.removeFromLeft (10);
    timeLabel.setBounds (t);
    beforeButton.setBounds (juce::Rectangle<int> (pv.getRight() - 16 - 112, pv.getBottom() - 14 - 28, 112, 28));

    // Right panel
    auto s = side.reduced (16);
    s.removeFromTop (26);
    shape->setBounds (s.removeFromTop (34));
    s.removeFromTop (8);
    formatBox.setBounds (s.removeFromTop (28));
    s.removeFromTop (16 + 26);
    faceRow = s.removeFromTop (24);
    zoom.setBounds (faceRow.withTrimmedLeft (70 + 40).withTrimmedRight (36 + 48));
    s.removeFromTop (4);
    pickButton.setBounds (s.removeFromTop (26).withWidth (80));
    s.removeFromTop (20);
    lookPanel.setBounds (s.removeFromTop (lookPanel.idealHeight()));

    auto bottom = side.reduced (16).removeFromBottom (78);
    auto row = bottom.removeFromTop (48);
    exportButton->setBounds (row);
    cancelButton.setBounds (row.removeFromRight (80).withSizeKeepingCentre (80, 30));
    progressBar.setBounds (row.withTrimmedRight (10).withSizeKeepingCentre (row.getWidth() - 10, 22));
    showButton.setBounds (bottom.withTrimmedTop (4).removeFromRight (120));
}

bool VideoView::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        togglePlay();
        return true;
    }

    if (key == juce::KeyPress::escapeKey && picking)
    {
        setPicking (false);
        return true;
    }

    return false;
}

bool VideoView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (isVideoFile (f) || (controller.isOpen() && isAudioFile (f)))
            return toolsReady();

    return false;
}

void VideoView::filesDropped (const juce::StringArray& files, int, int)
{
    dragging = false;
    juce::File video, song;

    for (auto& f : files)
    {
        if (isVideoFile (f) && video == juce::File()) video = f;
        else if (isAudioFile (f) && song == juce::File()) song = f;
    }

    if (video != juce::File())
        importVideo (video, song);
    else if (song != juce::File())
        controller.setSong (song);

    repaint();
}

//==============================================================================
VideoWindow::VideoWindow (AppContext& a)
    : juce::DocumentWindow ("Tracksmith Video", colours::base, DocumentWindow::allButtons), app (a)
{
    content = new VideoView (app);
    content->setSize (1280, 800);
    content->onSwitchToStudio = [this] { if (onSwitchToStudio) onSwitchToStudio(); };
    content->onSwitchToKaraoke = [this] { if (onSwitchToKaraoke) onSwitchToKaraoke(); };
    setUsingNativeTitleBar (true);
    setContentOwned (content, true);
    setResizable (true, true);
    setResizeLimits (1040, 680, 10000, 10000);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);

    // The project open last time comes back with the window.
    juce::File last (app.properties.getUserSettings()->getValue (VideoView::lastProjectKey));

    if (last.isDirectory() && findFfmpeg() && findFfprobe() && loadProject (last))
        content->open (last);

   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (this);
   #else
    setMenuBar (this);
   #endif
}

VideoWindow::~VideoWindow()
{
   #if JUCE_MAC
    if (juce::MenuBarModel::getMacMainMenu() == this)
        juce::MenuBarModel::setMacMainMenu (nullptr);
   #else
    setMenuBar (nullptr);
   #endif
}

void VideoWindow::closeButtonPressed()
{
    if (onClose) onClose();
    else juce::JUCEApplication::getInstance()->systemRequestedQuit();
}

void VideoWindow::activeWindowStatusChanged()
{
    if (! isActiveWindow())
        return;

   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (this);   // the Mac menu bar belongs to the window in front
   #endif

    content->windowActivated();
}

juce::PopupMenu VideoWindow::getMenuForIndex (int, const juce::String&)
{
    juce::PopupMenu m, recent;
    auto open = content->videoController().isOpen();

    for (auto& folder : recentProjects (10, content->library()))
        recent.addItem (folder.getFileName(), [this, folder] { content->open (folder); });

    m.addItem ("New Video...", [this] { content->newVideo(); content->chooseVideo(); });
    m.addSubMenu ("Open Recent", recent, recent.getNumItems() > 0);
    m.addSeparator();
    m.addItem ("Choose Song...", open, false, [this] { content->chooseSong(); });
    m.addItem ("Use the Camera's Sound", open && content->videoController().project().song != juce::File(), false,
               [this] { content->useCameraSound(); });
    m.addSeparator();
    m.addItem ("Restart Audio", [this] { app.restartAudio(); });
    m.addItem ("Setup...", [this] { if (app.openSetup) app.openSetup(); });
    m.addItem ("Open Studio", [this] { if (onSwitchToStudio) onSwitchToStudio(); });
    m.addItem ("Open Karaoke", [this] { if (onSwitchToKaraoke) onSwitchToKaraoke(); });
    return m;
}
}
