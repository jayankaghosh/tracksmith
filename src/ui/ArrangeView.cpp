#include "ArrangeView.h"
#include "Theme.h"

namespace ts
{
namespace
{
    double secondsPerBeat (te::Edit& edit, te::TimePosition t)  { return 60.0 / edit.tempoSequence.getBpmAt (t); }
    int beatsPerBar (te::Edit& edit, te::TimePosition t)         { return edit.tempoSequence.getTimeSigAt (t).numerator.get(); }

    /** Picks how many beats apart grid lines are so they stay at least ~12 px apart. */
    double gridStepBeats (double pixelsPerBeat, int barBeats)
    {
        for (double step : { 0.25, 0.5, 1.0 })
            if (step * pixelsPerBeat >= 12.0)
                return step;

        for (double bars = 1.0;; bars *= 2.0)
            if (bars * barBeats * pixelsPerBeat >= 12.0)
                return bars * barBeats;
    }
}

//==============================================================================
class ArrangeView::Ruler : public juce::Component
{
public:
    Ruler (Session& s, TimelineView& v) : session (s), view (v) {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::panel);
        auto laneLeft = TrackHeader::width;
        auto& edit = session.edit();
        auto spb = secondsPerBeat (edit, {});
        auto bpb = beatsPerBar (edit, {});
        auto pxPerBeat = view.pixelsPerSecond * spb;
        auto step = gridStepBeats (pxPerBeat, bpb);

        g.setFont (juce::FontOptions (12.0f));
        auto firstBeat = std::floor (view.startSeconds / spb / step) * step;

        for (double beat = firstBeat;; beat += step)
        {
            auto x = laneLeft + view.timeToX (te::TimePosition::fromSeconds (beat * spb));

            if (x > getWidth())
                break;

            if (x < laneLeft)
                continue;

            auto isBar = std::fmod (beat, (double) bpb) < 1.0e-6;
            g.setColour (isBar ? colours::textDim : colours::outline);
            g.drawVerticalLine (x, isBar ? 6.0f : 18.0f, (float) getHeight());

            if (isBar && pxPerBeat * bpb >= 28.0)
                g.drawText (juce::String ((int) (beat / bpb) + 1), x + 4, 2, 40, 16, juce::Justification::centredLeft);
        }

        auto px = laneLeft + view.timeToX (session.position());

        if (px >= laneLeft)
        {
            g.setColour (colours::accent);
            juce::Path p;
            p.addTriangle ((float) px - 6.0f, 0.0f, (float) px + 6.0f, 0.0f, (float) px, 10.0f);
            g.fillPath (p);
        }

        g.setColour (colours::outline);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    void mouseDown (const juce::MouseEvent& e) override  { seek (e.x); }
    void mouseDrag (const juce::MouseEvent& e) override  { seek (e.x); }

private:
    void seek (int x)
    {
        if (x >= TrackHeader::width)
            session.setPosition (view.xToTime (x - TrackHeader::width));
    }

    Session& session;
    TimelineView& view;
};

//==============================================================================
class ArrangeView::Lanes : public juce::Component
{
public:
    Lanes (Session& s, TimelineView& v) : session (s), view (v) {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::background);
        auto laneArea = getLocalBounds().withTrimmedLeft (TrackHeader::width);

        paintGrid (g, laneArea);

        for (int i = 0; i < session.numTracks(); ++i)
        {
            auto row = laneArea.withY (i * trackHeight).withHeight (trackHeight);
            g.setColour (colours::outline);
            g.drawHorizontalLine (row.getBottom() - 1, (float) row.getX(), (float) row.getRight());

            if (auto* t = session.track (i))
            {
                for (auto* c : t->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        paintClip (g, *wc, t->getColour(), row.reduced (0, 4));

                paintRecording (g, *t, row.reduced (0, 4));
            }
        }

        auto px = laneArea.getX() + view.timeToX (session.position());

        if (px >= laneArea.getX())
        {
            g.setColour (colours::accent);
            g.drawVerticalLine (px, 0.0f, (float) getHeight());
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        auto x = e.x - TrackHeader::width;

        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            view.zoomAround (juce::jmax (0, x), std::pow (2.0, w.deltaY * 2.0));
        }
        else if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown())
        {
            auto delta = std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY;
            view.scrollBySeconds (-delta * 300.0 / view.pixelsPerSecond);
        }
        else if (auto* vp = findParentComponentOfClass<juce::Viewport>())
        {
            vp->mouseWheelMove (e.getEventRelativeTo (vp), w);
            return;
        }

        if (auto* p = getParentComponent())
            p->repaint();
        repaint();
    }

    void mouseMagnify (const juce::MouseEvent& e, float scale) override
    {
        view.zoomAround (juce::jmax (0, e.x - TrackHeader::width), scale);
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.x < TrackHeader::width)
            return;

        auto* clip = clipAt (e.getPosition());
        selectedClip = clip != nullptr ? clip->itemID : te::EditItemID();
        repaint();

        if (e.mods.isPopupMenu())
        {
            if (clip != nullptr)
            {
                juce::PopupMenu m;
                m.addItem ("Delete recording", ! session.isRecording(), false, [this] { deleteSelectedClip(); });
                m.showMenuAsync ({});
            }
            return;
        }

        if (clip == nullptr)
            session.setPosition (view.xToTime (e.x - TrackHeader::width));
    }

    /** Deletes the selected recording; returns false if nothing was selected. */
    bool deleteSelectedClip()
    {
        if (selectedClip == te::EditItemID())
            return false;

        if (auto* clip = te::findClipForID (session.edit(), selectedClip))
            session.deleteClip (clip);

        selectedClip = {};
        repaint();
        return true;
    }

private:
    te::Clip* clipAt (juce::Point<int> p)
    {
        auto* t = session.track (p.y / trackHeight);

        if (t == nullptr)
            return nullptr;

        auto time = view.xToTime (p.x - TrackHeader::width);

        for (auto* c : t->getClips())
            if (c->getPosition().time.contains (time))
                return c;

        return nullptr;
    }

    void paintGrid (juce::Graphics& g, juce::Rectangle<int> area)
    {
        auto& edit = session.edit();
        auto spb = secondsPerBeat (edit, {});
        auto bpb = beatsPerBar (edit, {});
        auto step = gridStepBeats (view.pixelsPerSecond * spb, bpb);
        auto firstBeat = std::floor (view.startSeconds / spb / step) * step;

        for (double beat = firstBeat;; beat += step)
        {
            auto x = area.getX() + view.timeToX (te::TimePosition::fromSeconds (beat * spb));

            if (x > area.getRight())
                break;

            if (x < area.getX())
                continue;

            auto isBar = std::fmod (beat, (double) bpb) < 1.0e-6;
            g.setColour (isBar ? colours::outline : colours::outline.withAlpha (0.35f));
            g.drawVerticalLine (x, (float) area.getY(), (float) area.getBottom());
        }
    }

    te::SmartThumbnail* thumbnailFor (te::WaveAudioClip& clip)
    {
        te::AudioFile file (clip.edit.engine, clip.getOriginalFile());

        if (! file.isValid())
            return nullptr;

        auto& entry = thumbnails[clip.itemID.toString() + "|" + file.getFile().getFullPathName()];

        if (entry == nullptr)
            entry = std::make_unique<te::SmartThumbnail> (clip.edit.engine, file, *this, &clip.edit);

        return entry.get();
    }

    void paintClip (juce::Graphics& g, te::WaveAudioClip& clip, juce::Colour colour, juce::Rectangle<int> row)
    {
        auto pos = clip.getPosition();
        auto x1 = row.getX() + view.timeToX (pos.getStart());
        auto x2 = row.getX() + view.timeToX (pos.getEnd());
        auto box = juce::Rectangle<int>::leftTopRightBottom (x1, row.getY(), x2, row.getBottom());
        auto visible = box.getIntersection (row);

        if (visible.isEmpty())
            return;

        g.setColour (colour.withAlpha (0.25f));
        g.fillRoundedRectangle (box.toFloat(), 4.0f);
        auto selected = clip.itemID == selectedClip;
        g.setColour (selected ? juce::Colours::white : colour.withAlpha (0.9f));
        g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 4.0f, selected ? 2.0f : 1.0f);

        auto label = box.removeFromTop (16);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (clip.getName(), label.reduced (6, 0).getIntersection (row), juce::Justification::centredLeft, true);

        if (auto* thumb = thumbnailFor (clip))
        {
            auto t1 = view.xToTime (visible.getX() - row.getX());
            auto t2 = view.xToTime (visible.getRight() - row.getX());
            auto offset = pos.getOffset();
            te::TimeRange sourceRange { te::TimePosition() + (t1 - pos.getStart()) + offset,
                                        te::TimePosition() + (t2 - pos.getStart()) + offset };

            auto wave = visible.withTop (box.getY()).withBottom (box.getBottom()).reduced (0, 2);
            g.setColour (colour);
            thumb->drawChannels (g, wave, sourceRange, clip.getGain());
        }
    }

    void paintRecording (juce::Graphics& g, te::AudioTrack& track, juce::Rectangle<int> row)
    {
        if (! session.isRecording())
            return;

        for (auto* in : track.edit.getEditInputDevices().getDevicesForTargetTrack (track))
        {
            if (! in->isRecordingActive (track.itemID))
                continue;

            auto start = in->getPunchInTime (track.itemID);
            auto end = session.position();
            auto x1 = juce::jmax (row.getX(), row.getX() + view.timeToX (start));
            auto x2 = juce::jmin (row.getRight(), row.getX() + view.timeToX (end));

            if (x2 <= x1)
                continue;

            juce::Rectangle<int> box (x1, row.getY(), x2 - x1, row.getHeight());
            g.setColour (colours::record.withAlpha (0.3f));
            g.fillRoundedRectangle (box.toFloat(), 4.0f);

            auto file = in->getRecordingFile (track.itemID);

            if (file.existsAsFile())
            {
                auto thumb = track.edit.engine.getRecordingThumbnailManager().getThumbnailFor (file);
                auto t1 = view.xToTime (x1 - row.getX()) - toDuration (start);
                auto t2 = view.xToTime (x2 - row.getX()) - toDuration (start);
                g.setColour (colours::record);
                thumb->thumb->drawChannels (g, box.reduced (0, 4), juce::jmax (0.0, t1.inSeconds()), t2.inSeconds(), 1.0f);
            }
        }
    }

    Session& session;
    TimelineView& view;
    te::EditItemID selectedClip;
    std::map<juce::String, std::unique_ptr<te::SmartThumbnail>> thumbnails;
};

//==============================================================================
ArrangeView::ArrangeView (Session& s)
    : session (s),
      ruler (std::make_unique<Ruler> (s, view)),
      lanes (std::make_unique<Lanes> (s, view))
{
    addAndMakeVisible (*ruler);
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (lanes.get(), false);
    viewport.setScrollBarsShown (true, false);
    lanes->addAndMakeVisible (addTrackButton);
    addTrackButton.onClick = [this] { addTrack(); };

    rebuildHeaders();
    startTimerHz (30);
}

ArrangeView::~ArrangeView()
{
    viewport.setViewedComponent (nullptr, false);
}

void ArrangeView::addTrack()
{
    auto n = session.numTracks();

    if (auto* t = session.addTrack ("Track " + juce::String (n + 1), true))
        t->setColour (colours::trackColour (n));

    rebuildHeaders();
}

bool ArrangeView::deleteSelection()
{
    return lanes->deleteSelectedClip();
}

void ArrangeView::confirmDeleteTrack (int index)
{
    auto* t = session.track (index);

    if (t == nullptr || session.isRecording())
        return;

    juce::Component::SafePointer<ArrangeView> safe (this);
    auto remove = [safe, index]
    {
        if (safe != nullptr)
        {
            safe->session.deleteTrack (index);
            safe->rebuildHeaders();
        }
    };

    auto numClips = t->getClips().size();

    if (numClips == 0)
    {
        juce::MessageManager::callAsync (remove);
        return;
    }

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete \"" + t->getName() + "\"?",
        "The track and its " + juce::String (numClips) + (numClips == 1 ? " recording" : " recordings")
            + " will be removed from the song. The audio files stay in the song's Audio folder.",
        "Delete", "Cancel", nullptr,
        juce::ModalCallbackFunction::create ([remove] (int result) { if (result == 1) remove(); }));
}

void ArrangeView::rebuildHeaders()
{
    headers.clear();

    for (int i = 0; i < session.numTracks(); ++i)
    {
        auto* h = headers.add (new TrackHeader (session, i));
        h->onDeleteRequested = [this] (int index) { confirmDeleteTrack (index); };
        h->onArmWithoutInput = [this] (int index) { if (onArmWithoutInput) onArmWithoutInput (index); };
        lanes->addAndMakeVisible (h);
    }

    layoutRows();
}

void ArrangeView::layoutRows()
{
    auto width = viewport.getMaximumVisibleWidth();
    auto rows = session.numTracks();
    lanes->setSize (juce::jmax (1, width), juce::jmax (viewport.getHeight(), rows * trackHeight + 60));

    for (int i = 0; i < headers.size(); ++i)
        headers[i]->setBounds (0, i * trackHeight, TrackHeader::width, trackHeight);

    addTrackButton.setBounds (12, rows * trackHeight + 14, TrackHeader::width - 24, 30);
}

void ArrangeView::resized()
{
    auto r = getLocalBounds();
    ruler->setBounds (r.removeFromTop (rulerHeight));
    viewport.setBounds (r);
    layoutRows();
}

void ArrangeView::timerCallback()
{
    if (headers.size() != session.numTracks())
        rebuildHeaders();

    if (++framesSinceHeaderRefresh >= 6)
    {
        framesSinceHeaderRefresh = 0;

        for (auto* h : headers)
            h->refresh();
    }

    // Keep the playhead on screen while playing.
    if (session.isPlaying())
    {
        auto laneWidth = viewport.getMaximumVisibleWidth() - TrackHeader::width;
        auto x = view.timeToX (session.position());

        if (laneWidth > 100 && (x > laneWidth - 20 || x < 0))
            view.startSeconds = juce::jmax (0.0, session.position().inSeconds() - 0.1 * laneWidth / view.pixelsPerSecond);
    }

    ruler->repaint();
    lanes->repaint();
}
}
