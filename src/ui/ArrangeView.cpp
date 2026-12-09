#include "ArrangeView.h"
#include "DrumPanel.h"

namespace ts
{
namespace
{
    double secondsPerBeat (te::Edit& edit)  { return 60.0 / edit.tempoSequence.getBpmAt ({}); }
    int beatsPerBar (te::Edit& edit)         { return edit.tempoSequence.getTimeSigAt (te::TimePosition()).numerator.get(); }

    /** How many beats apart grid lines are, so they stay at least ~10 px apart. */
    double gridStepBeats (double pixelsPerBeat, int barBeats)
    {
        for (double step : { 0.25, 0.5, 1.0 })
            if (step * pixelsPerBeat >= 10.0)
                return step;

        for (double bars = 1.0;; bars *= 2.0)
            if (bars * barBeats * pixelsPerBeat >= 10.0)
                return bars * barBeats;
    }

    /** Calls fn (x, isBar, barNumber) for every grid line between x = 0 and width. */
    template <typename Fn>
    void forEachGridLine (Session& session, const TimelineView& view, int width, Fn&& fn)
    {
        auto& edit = session.edit();
        auto spb = secondsPerBeat (edit);
        auto bpb = beatsPerBar (edit);
        auto step = gridStepBeats (view.pixelsPerSecond * spb, bpb);

        for (auto beat = std::floor (view.startSeconds / spb / step) * step;; beat += step)
        {
            auto x = view.timeToX (te::TimePosition::fromSeconds (beat * spb));

            if (x > width)
                break;

            if (x >= 0)
                fn (x, std::fmod (beat, (double) bpb) < 1.0e-6, (int) std::round (beat / bpb) + 1, view.pixelsPerSecond * spb * bpb);
        }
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
        auto h = (float) getHeight();

        forEachGridLine (session, view, getWidth(), [&] (int x, bool isBar, int bar, double pxPerBar)
        {
            if (isBar)
            {
                g.setColour (colours::line2);
                g.drawVerticalLine (x, 0.0f, h);

                auto every = pxPerBar >= 34.0 ? 1 : pxPerBar >= 17.0 ? 2 : pxPerBar >= 8.5 ? 4 : 8;

                if ((bar - 1) % every == 0)
                {
                    g.setColour (colours::dim);
                    g.setFont (fonts::mono (11.0f, fonts::Weight::medium));
                    g.drawText (juce::String (bar), x + 5, 2, 40, 16, juce::Justification::centredLeft);
                }
            }
            else
            {
                g.setColour (colours::line);
                g.drawVerticalLine (x, h - 5.0f, h);
            }
        });

        // Markers: a dark chip with the name under the bar number, hanging from an accent tick.
        auto markers = session.markers();

        for (int i = 0; i < markers.size(); ++i)
        {
            auto x = view.timeToX (markers[i].first);

            if (x < -140 || x > getWidth())
                continue;

            auto label = markers[i].second;
            auto font = fonts::ui (10.0f, fonts::Weight::semibold);
            auto w = juce::GlyphArrangement::getStringWidthInt (font, label) + 12;
            juce::Rectangle<float> chip ((float) x + 1.0f, (float) chipTop, (float) w, (float) chipHeight);
            g.setColour (colours::raised2);
            g.fillRoundedRectangle (chip, 3.0f);
            g.setColour (colours::accent);
            g.fillRect ((float) x, 17.0f, 1.5f, h - 17.0f);
            g.setColour (colours::text);
            g.setFont (font);
            g.drawText (label, chip.withTrimmedLeft (5.0f), juce::Justification::centredLeft, false);
        }

        // Loop region: a violet bar along the bottom edge (grey when looping is off).
        if (auto loop = session.loopRange(); loop.getLength() > te::TimeDuration())
        {
            auto x1 = view.timeToX (loop.getStart()), x2 = view.timeToX (loop.getEnd());
            auto band = juce::Rectangle<float> ((float) x1, h - 4.0f, (float) (x2 - x1), 3.0f);
            g.setColour (session.looping() ? colours::accent : colours::line2);
            g.fillRoundedRectangle (band, 1.5f);

            if (session.punch())
            {
                g.setColour (colours::record);
                g.fillRect ((float) x1, 0.0f, 1.5f, h);
                g.fillRect ((float) x2 - 1.5f, 0.0f, 1.5f, h);
            }
        }

        auto px = view.timeToX (session.position());

        if (px >= -8 && px <= getWidth() + 8)
        {
            auto fx = (float) px + 0.5f;
            juce::Path p;
            p.addTriangle (fx - 6.0f, h - 12.0f, fx + 6.0f, h - 12.0f, fx, h - 3.0f);
            juce::DropShadow (colours::pink.withAlpha (0.6f), 8, {}).drawForPath (g, p);
            g.setColour (colours::pink);
            g.fillPath (p);
            g.fillRect (fx - 0.5f, h - 4.0f, 1.0f, 4.0f);
        }

        g.setColour (colours::line);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto marker = markerAt (e.getPosition());

        if (e.mods.isPopupMenu())
        {
            if (marker >= 0)
            {
                juce::PopupMenu m;
                m.addSectionHeader (session.markers()[marker].second);
                m.addItem ("Rename marker", [this, marker] { renameMarker (marker); });
                m.addItem ("Delete marker", [this, marker] { session.deleteMarker (marker); repaint(); });
                m.showMenuAsync ({});
            }
            return;
        }

        settingLoop = e.y >= getHeight() - loopStripHeight;

        if (! settingLoop)
            session.setPosition (marker >= 0 ? session.markers()[marker].first : view.xToTime (juce::jmax (0, e.x)));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (e.y >= getHeight() - loopStripHeight ? juce::MouseCursor::LeftRightResizeCursor
                                                             : juce::MouseCursor::IBeamCursor);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! settingLoop)
        {
            // Dragging in the ruler moves the playhead.
            session.setPosition (view.xToTime (juce::jmax (0, e.x)));
            repaint();
            return;
        }

        // Dragging in the loop strip at the bottom sets the loop region (snapped unless Option is held).
        if (e.getDistanceFromDragStartX() == 0 || session.isRecording())
            return;

        auto snap = [&] (int x) { auto t = view.xToTime (juce::jmax (0, x)); return e.mods.isAltDown() ? t : session.snap (t); };
        auto a = snap (e.getMouseDownX()), b = snap (e.x);

        if (a != b)
        {
            session.setLoopRange ({ juce::jmin (a, b), juce::jmax (a, b) });
            repaint();
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (settingLoop && ! session.isRecording() && std::abs (e.getDistanceFromDragStartX()) > 3 && ! session.looping() && ! session.punch())
            session.setLooping (true);

        settingLoop = false;
    }

    static constexpr int loopStripHeight = 6, chipTop = 17, chipHeight = 12;
    bool settingLoop = false;

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (auto marker = markerAt (e.getPosition()); marker >= 0)
            renameMarker (marker);
    }

private:
    int markerAt (juce::Point<int> p) const
    {
        auto markers = session.markers();

        for (int i = markers.size(); --i >= 0;)
        {
            auto x = view.timeToX (markers[i].first);
            auto w = juce::GlyphArrangement::getStringWidthInt (fonts::ui (10.0f, fonts::Weight::semibold), markers[i].second) + 12;

            if (p.y >= chipTop - 2 && p.y < chipTop + chipHeight + 1 && p.x >= x - 2 && p.x <= x + w)
                return i;
        }

        return -1;
    }

    void renameMarker (int index)
    {
        auto* w = new juce::AlertWindow ("Rename marker", {}, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", session.markers()[index].second);
        w->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        juce::Component::SafePointer<Ruler> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, index] (int result)
        {
            if (safe != nullptr && result == 1)
            {
                safe->session.renameMarker (index, w->getTextEditorContents ("name").trim());
                safe->repaint();
            }
        }), true);
    }

    Session& session;
    TimelineView& view;
};

//==============================================================================
class ArrangeView::Lanes : public juce::Component
{
public:
    Lanes (Session& s, Selection& sel, TimelineView& v) : session (s), selection (sel), view (v) {}

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::base);
        auto lane = getLocalBounds().withTrimmedLeft (TrackHeader::width);
        auto rows = session.numTracks();

        // Fine and bar grid lines
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (lane);

            forEachGridLine (session, view, lane.getWidth(), [&] (int x, bool isBar, int, double)
            {
                g.setColour (isBar ? colours::line : colours::gridFine);
                g.drawVerticalLine (lane.getX() + x, 0.0f, (float) juce::jmax (getHeight(), rows * trackHeight));
            });
        }

        for (int i = 0; i < rows; ++i)
        {
            auto row = lane.withY (i * trackHeight).withHeight (trackHeight);

            if (selection.selectedTracks().contains (i))
            {
                g.setColour (colours::raised.withAlpha (0.55f));
                g.fillRect (row);

                // A part chosen across tracks: the same stretch of each, to silence or add an effect to.
                if (selection.hasRange() && ! selection.hasClip())
                {
                    auto r = selection.selectedRange();
                    auto x1 = row.getX() + view.timeToX (r.getStart()), x2 = row.getX() + view.timeToX (r.getEnd());
                    auto band = juce::Rectangle<int>::leftTopRightBottom (x1, row.getY() + 1, juce::jmax (x1 + 1, x2), row.getBottom() - 1);
                    g.setColour (colours::accent.withAlpha (0.22f));
                    g.fillRect (band);
                    g.setColour (colours::accent);
                    g.drawRect (band, 1);
                }
            }

            g.setColour (colours::line);
            g.drawHorizontalLine (row.getBottom() - 1, (float) row.getX(), (float) row.getRight());

            if (auto* t = session.track (i))
            {
                juce::Graphics::ScopedSaveState save (g);
                g.reduceClipRegion (row);

                for (auto* c : t->getClips())
                {
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        paintClip (g, *wc, t->getColour(), row.withTrimmedTop (5).withTrimmedBottom (6));
                    else if (Session::isDrumClip (*c))
                        paintDrumClip (g, *c, t->getColour(), row.withTrimmedTop (5).withTrimmedBottom (6));
                }

                paintRecording (g, *t, row.withTrimmedTop (5).withTrimmedBottom (6));
            }
        }

        if (rows == 0)
        {
            g.setColour (colours::dim);
            g.setFont (fonts::ui (14.0f, fonts::Weight::medium));
            g.drawText ("No tracks yet", lane.withHeight (lane.getHeight() / 2).withTrimmedBottom (14), juce::Justification::centredBottom);
            g.setColour (colours::faint);
            g.setFont (fonts::ui (12.0f));
            g.drawText ("Press + or Cmd+T to add one, pick its input, arm it and press R.",
                        lane.withTrimmedTop (lane.getHeight() / 2 - 8).withHeight (20), juce::Justification::centred);
        }

        if (auto loop = session.loopRange(); (session.looping() || session.punch()) && loop.getLength() > te::TimeDuration())
        {
            auto x1 = juce::jmax (lane.getX(), lane.getX() + view.timeToX (loop.getStart()));
            auto x2 = juce::jmin (lane.getRight(), lane.getX() + view.timeToX (loop.getEnd()));

            if (x2 > x1)
            {
                g.setColour ((session.punch() ? colours::record : colours::accent).withAlpha (0.06f));
                g.fillRect (x1, 0, x2 - x1, getHeight());
            }
        }

        if (rows > 0)
        {
            auto zone = dropZone().toFloat();
            juce::Path outline, dashed;
            outline.addRoundedRectangle (zone.reduced (0.5f), 6.0f);
            const float dashes[] = { 4.0f, 4.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
            g.setColour (hoverDropZone ? colours::accent.withAlpha (0.08f) : juce::Colours::transparentBlack);
            g.fillRoundedRectangle (zone, 6.0f);
            g.setColour (hoverDropZone ? colours::accent : colours::line2);
            g.fillPath (dashed);
            g.setColour (hoverDropZone ? colours::text : colours::faint);
            g.setFont (fonts::ui (12.0f, fonts::Weight::medium));
            g.drawText ("+   Drop audio here or add a track", zone.toNearestInt().reduced (16, 0), juce::Justification::centredLeft);
        }

        auto px = lane.getX() + view.timeToX (session.position());

        if (px >= lane.getX())
        {
            // The playhead: a 1 px pink line with a soft glow around it.
            auto fx = (float) px;
            g.setColour (colours::pink.withAlpha (0.07f));
            g.fillRect (fx - 4.0f, 0.0f, 9.0f, (float) getHeight());
            g.setColour (colours::pink.withAlpha (0.14f));
            g.fillRect (fx - 1.5f, 0.0f, 4.0f, (float) getHeight());
            g.setColour (colours::pink);
            g.fillRect (fx, 0.0f, 1.0f, (float) getHeight());
        }
    }

    /** The dashed "drop audio or add a track" box under the last track. */
    juce::Rectangle<int> dropZone() const
    {
        auto lane = getLocalBounds().withTrimmedLeft (TrackHeader::width);
        return { lane.getX() + 10, session.numTracks() * trackHeight + 14, juce::jmax (0, lane.getWidth() - 20), 44 };
    }

    std::function<void()> onAddTrack;
    bool hoverDropZone = false;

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

        if (onViewChanged)
            onViewChanged();
    }

    void mouseMagnify (const juce::MouseEvent& e, float scale) override
    {
        view.zoomAround (juce::jmax (0, e.x - TrackHeader::width), scale);

        if (onViewChanged)
            onViewChanged();
    }

    //==============================================================================
    // Mouse editing: click selects, drag moves (also onto other tracks), edges trim,
    // corner handles fade. Snapped to the grid unless Option is held. Escape cancels a drag.

    // Dragging a recording's name bar moves it; dragging across its waveform selects part of it
    // (for an effect on just that part).
    enum class Hit { none, body, part, trimStart, trimEnd, fadeIn, fadeOut };

    void mouseMove (const juce::MouseEvent& e) override
    {
        auto overZone = session.numTracks() > 0 && ! session.isRecording() && dropZone().contains (e.getPosition());

        if (overZone != hoverDropZone)
        {
            hoverDropZone = overZone;
            setMouseCursor (overZone ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }

        auto [clip, hit] = hitTest (e.getPosition());
        auto newHover = clip != nullptr ? clip->itemID : te::EditItemID();

        if (newHover != hoverClip)
        {
            hoverClip = newHover;
            repaint();
        }

        if (hit == Hit::none && nearPlayhead (e.x))
        {
            setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
            return;
        }

        setMouseCursor (hit == Hit::trimStart || hit == Hit::trimEnd ? juce::MouseCursor::LeftRightResizeCursor
                        : hit == Hit::fadeIn || hit == Hit::fadeOut  ? juce::MouseCursor::CrosshairCursor
                        : hit == Hit::part                          ? juce::MouseCursor::IBeamCursor
                        : hit == Hit::body                          ? juce::MouseCursor::DraggingHandCursor
                                                                     : juce::MouseCursor::NormalCursor);
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hoverDropZone = false;
        hoverClip = {};
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.x < TrackHeader::width)
            return;

        if (session.numTracks() > 0 && ! session.isRecording() && dropZone().contains (e.getPosition()) && ! e.mods.isPopupMenu())
        {
            if (onAddTrack)
                onAddTrack();
            return;
        }

        auto [clip, hit] = hitTest (e.getPosition());
        auto trackIndex = e.y / trackHeight;

        if (clip != nullptr)
            selection.selectClip (clip->itemID, trackIndex);
        else if (trackIndex < session.numTracks())
            selection.selectTrack (trackIndex);
        else
            selection.clear();

        repaint();

        if (e.mods.isPopupMenu())
        {
            if (onContextMenu)
                onContextMenu (clip, trackIndex, view.xToTime (e.x - TrackHeader::width));
            return;
        }

        if (clip == nullptr)
        {
            // Clicking empty space moves the playhead there (grab the playhead itself to scrub).
            // Dragging from there chooses the same part of every track dragged across.
            if (hit == Hit::none && nearPlayhead (e.x))
            {
                draggingPlayhead = true;
                return;
            }

            session.setPosition (view.xToTime (e.x - TrackHeader::width));
            areaDrag = { true, juce::jlimit (0, juce::jmax (0, session.numTracks() - 1), trackIndex), view.xToTime (e.x - TrackHeader::width) };
            setWantsKeyboardFocus (true);
            grabKeyboardFocus();
            return;
        }

        if (session.isRecording())
            return;

        if (hit == Hit::part)
        {
            partDrag = { clip->itemID, trackIndex, view.xToTime (e.x - TrackHeader::width) };
            setWantsKeyboardFocus (true);
            grabKeyboardFocus();
            return;
        }

        // Cmd + Option drag copies the recording and drags the copy.
        if (hit == Hit::body && e.mods.isCommandDown() && e.mods.isAltDown())
        {
            session.beginGesture ("Duplicate");
            if (auto* copy = session.duplicateClip (*clip))
            {
                copy->setStart (clip->getPosition().getStart(), false, true);
                clip = copy;
                selection.selectClip (clip->itemID, trackIndex);
            }
        }
        else
        {
            session.beginGesture (hit == Hit::body ? "Move recording" : hit == Hit::fadeIn || hit == Hit::fadeOut ? "Fade" : "Trim recording");
        }

        auto* ac = dynamic_cast<te::AudioClipBase*> (clip);
        drag = { clip->itemID, hit, view.xToTime (e.x - TrackHeader::width) - clip->getPosition().getStart(),
                 ac != nullptr ? ac->getFadeIn() : te::TimeDuration(), ac != nullptr ? ac->getFadeOut() : te::TimeDuration(),
                 clip->getPosition().getStart() };
        setWantsKeyboardFocus (true);
        grabKeyboardFocus();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (draggingPlayhead)
        {
            session.setPosition (view.xToTime (juce::jmax (0, e.x - TrackHeader::width)));
            if (auto* p = getParentComponent()) p->repaint();
            repaint();
            return;
        }

        if (areaDrag.active)
        {
            if (std::abs (e.getDistanceFromDragStartX()) < 4 && std::abs (e.getDistanceFromDragStartY()) < 4)
                return;

            auto t = view.xToTime (juce::jmax (0, e.x - TrackHeader::width));
            auto a = e.mods.isAltDown() ? areaDrag.anchor : session.snap (areaDrag.anchor);
            auto b = e.mods.isAltDown() ? t : session.snap (t);
            auto toTrack = juce::jlimit (0, juce::jmax (0, session.numTracks() - 1), e.y / trackHeight);
            selection.selectArea (areaDrag.track, toTrack, te::TimeRange (juce::jmin (a, b), juce::jmax (a, b)));
            repaint();
            return;
        }

        if (partDrag.clip != te::EditItemID())
        {
            auto* c = te::findClipForID (session.edit(), partDrag.clip);

            if (c == nullptr || (std::abs (e.getDistanceFromDragStartX()) < 4 && std::abs (e.getDistanceFromDragStartY()) < 4))
                return;

            // Dragged onto another track: the same part of every track in between, not just this recording.
            if (auto toTrack = juce::jlimit (0, juce::jmax (0, session.numTracks() - 1), e.y / trackHeight); toTrack != partDrag.track)
            {
                areaDrag = { true, partDrag.track, partDrag.anchor };
                partDrag = {};
                mouseDrag (e);
                return;
            }

            // Snapped to the grid unless Option is held, and never outside the recording.
            auto t = view.xToTime (e.x - TrackHeader::width);
            auto a = e.mods.isAltDown() ? partDrag.anchor : session.snap (partDrag.anchor);
            auto b = e.mods.isAltDown() ? t : session.snap (t);
            auto part = te::TimeRange (juce::jmin (a, b), juce::jmax (a, b)).getIntersectionWith (c->getPosition().time);
            selection.selectRange (partDrag.clip, partDrag.track, part);
            repaint();
            return;
        }

        if (drag.clip == te::EditItemID())
            return;

        auto* clip = te::findClipForID (session.edit(), drag.clip);

        if (clip == nullptr)
            return;

        auto free = e.mods.isAltDown() && ! (drag.hit == Hit::body && e.mods.isCommandDown());
        auto time = view.xToTime (e.x - TrackHeader::width);
        auto snapped = [&] (te::TimePosition t) { return free ? te::TimePosition::fromSeconds (juce::jmax (0.0, t.inSeconds())) : session.snap (t); };
        auto pos = clip->getPosition();

        switch (drag.hit)
        {
            case Hit::body:
            {
                auto toTrack = juce::jlimit (0, juce::jmax (0, session.numTracks() - 1), e.y / trackHeight);
                // Shift: ten times finer, for lining takes up by a few milliseconds.
                auto scale = e.mods.isShiftDown() ? 0.1 : 1.0;
                auto moved = te::TimeDuration::fromSeconds (e.getDistanceFromDragStartX() * scale / view.pixelsPerSecond);
                session.moveClip (*clip, snapped (drag.startOfClip + moved), toTrack);
                selection.selectClip (clip->itemID, toTrack);
                break;
            }
            case Hit::trimStart:  session.trimClipStart (*clip, snapped (time)); break;
            case Hit::trimEnd:    session.trimClipEnd (*clip, snapped (time)); break;
            case Hit::fadeIn:     session.setClipFades (*clip, time - pos.getStart(), dynamic_cast<te::AudioClipBase&> (*clip).getFadeOut()); break;
            case Hit::fadeOut:    session.setClipFades (*clip, dynamic_cast<te::AudioClipBase&> (*clip).getFadeIn(), pos.getEnd() - time); break;
            case Hit::none:       break;
        }

        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        draggingPlayhead = false;
        partDrag = {};
        areaDrag = {};

        if (drag.clip != te::EditItemID())
            session.endGesture();

        drag = {};
        setWantsKeyboardFocus (false);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (auto [clip, hit] = hitTest (e.getPosition()); clip != nullptr)
            session.setPosition (clip->getPosition().getStart());
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey && selection.hasRange())
        {
            if (selection.hasClip()) selection.selectClip (selection.selectedClip(), selection.selectedTrack());
            else                     selection.selectTrack (selection.selectedTrack());
            repaint();
            return true;
        }

        if (key == juce::KeyPress::escapeKey && drag.clip != te::EditItemID())
        {
            session.cancelGesture();
            drag = {};
            repaint();
            return true;
        }

        return false;
    }

    std::function<void (te::Clip*, int trackIndex, te::TimePosition)> onContextMenu;

    /** Drops cached waveforms for recordings that no longer exist. */
    void pruneThumbnails()
    {
        for (auto it = thumbnails.begin(); it != thumbnails.end();)
        {
            auto id = te::EditItemID::fromVar (it->first.upToFirstOccurrenceOf ("|", false, false));

            if (te::findClipForID (session.edit(), id) == nullptr)
                it = thumbnails.erase (it);
            else
                ++it;
        }
    }

    std::function<void()> onViewChanged;

private:
    struct DragState
    {
        te::EditItemID clip;
        Hit hit = Hit::none;
        te::TimeDuration grabOffset;
        te::TimeDuration startFadeIn, startFadeOut;
        te::TimePosition startOfClip;
    };

    struct PartDrag
    {
        te::EditItemID clip;
        int track = -1;
        te::TimePosition anchor;
    } partDrag;

    // A drag across tracks (from empty space, or off a recording onto another track).
    struct AreaDrag
    {
        bool active = false;
        int track = -1;
        te::TimePosition anchor;
    } areaDrag;

    static constexpr int edgeGrab = 6, handleSize = 9;

    juce::Rectangle<int> clipBox (te::Clip& clip, int trackIndex) const
    {
        auto pos = clip.getPosition();
        auto x1 = TrackHeader::width + view.timeToX (pos.getStart());
        auto x2 = TrackHeader::width + view.timeToX (pos.getEnd());
        return juce::Rectangle<int>::leftTopRightBottom (x1, trackIndex * trackHeight + 5, juce::jmax (x1 + 2, x2), (trackIndex + 1) * trackHeight - 6);
    }

    std::pair<te::Clip*, Hit> hitTest (juce::Point<int> p)
    {
        auto trackIndex = p.y / trackHeight;
        auto* t = session.track (trackIndex);

        if (t == nullptr || p.x < TrackHeader::width)
            return { nullptr, Hit::none };

        for (auto* c : t->getClips())
        {
            auto box = clipBox (*c, trackIndex);

            if (! box.expanded (2, 0).contains (p))
                continue;

            auto canFade = dynamic_cast<te::AudioClipBase*> (c) != nullptr && box.getWidth() > 4 * handleSize;

            if (canFade && p.y < box.getY() + handleSize + 2)
            {
                if (p.x < box.getX() + handleSize + 2 + fadePixels (*c, true))   return { c, Hit::fadeIn };
                if (p.x > box.getRight() - handleSize - 2 - fadePixels (*c, false)) return { c, Hit::fadeOut };
            }

            if (p.x < box.getX() + edgeGrab)     return { c, Hit::trimStart };
            if (p.x > box.getRight() - edgeGrab) return { c, Hit::trimEnd };

            if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr && p.y > box.getY() + nameBarHeight)
                return { c, Hit::part };

            return { c, Hit::body };
        }

        return { nullptr, Hit::none };
    }

    int fadePixels (te::Clip& c, bool in) const
    {
        if (auto* ac = dynamic_cast<te::AudioClipBase*> (&c))
            return juce::roundToInt ((in ? ac->getFadeIn() : ac->getFadeOut()).inSeconds() * view.pixelsPerSecond);

        return 0;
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

    static constexpr int nameBarHeight = 16;

    /** A recording: a dark body tinted with the track colour, a name bar, and a thin border
        (white when selected). */
    static void paintClipBox (juce::Graphics& g, juce::Rectangle<int> box, juce::Colour c, const juce::String& name, bool selected)
    {
        auto r = box.toFloat().reduced (0.5f);
        constexpr float radius = 4.0f;
        g.setColour (c.interpolatedWith (colours::base, 0.84f));
        g.fillRoundedRectangle (r, radius);

        {
            juce::Graphics::ScopedSaveState save (g);
            juce::Path outline;
            outline.addRoundedRectangle (r, radius);
            g.reduceClipRegion (outline);
            g.setColour (c.interpolatedWith (colours::base, 0.62f));
            g.fillRect (r.withHeight ((float) nameBarHeight));
        }

        if (selected)
        {
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.5f);
        }
        else
        {
            g.setColour (c.withAlpha (0.55f));
            g.drawRoundedRectangle (r, radius, 1.0f);
        }

        g.setColour (juce::Colours::white.withAlpha (0.95f));
        g.setFont (fonts::ui (10.5f, fonts::Weight::semibold));
        g.drawText (name, box.withHeight (nameBarHeight).reduced (7, 0), juce::Justification::centredLeft, true);
    }

    void paintClip (juce::Graphics& g, te::WaveAudioClip& clip, juce::Colour colour, juce::Rectangle<int> row)
    {
        auto pos = clip.getPosition();
        auto x1 = row.getX() + view.timeToX (pos.getStart());
        auto x2 = row.getX() + view.timeToX (pos.getEnd());
        auto box = juce::Rectangle<int>::leftTopRightBottom (x1, row.getY(), juce::jmax (x1 + 2, x2), row.getBottom());

        if (! box.intersects (row))
            return;

        auto takes = session.numTakes (clip);
        paintClipBox (g, box, colour, takes > 1 ? clip.getName() + "   " + juce::String (session.currentTake (clip) + 1) + "/" + juce::String (takes) + " takes"
                                                : clip.getName(),
                      clip.itemID == selection.selectedClip());

        if (auto* thumb = thumbnailFor (clip))
        {
            auto visible = box.getIntersection (row).withTrimmedTop (nameBarHeight + 1);
            auto t1 = view.xToTime (visible.getX() - row.getX());
            auto t2 = view.xToTime (visible.getRight() - row.getX());
            auto offset = pos.getOffset();
            te::TimeRange source { te::TimePosition() + (t1 - pos.getStart()) + offset,
                                   te::TimePosition() + (t2 - pos.getStart()) + offset };

            // Two layers: a translucent outer peak and a denser core, so quiet and loud parts both read.
            auto area = visible.reduced (0, 3);
            g.setColour (colour.withAlpha (0.25f));
            g.fillRect (area.withHeight (1).withY (area.getCentreY()));
            g.setColour (colour.withAlpha (0.5f));
            thumb->drawChannels (g, area, source, clip.getGain());
            g.setColour (colour.brighter (0.15f));
            thumb->drawChannels (g, area, source, clip.getGain() * 0.6f);
        }

        // Fades: shade the faded corner and draw the curve
        auto body = box.withTrimmedTop (nameBarHeight).toFloat();
        auto fin = (float) fadePixels (clip, true), fout = (float) fadePixels (clip, false);

        if (fin > 1.0f || fout > 1.0f)
        {
            g.setColour (colours::base.withAlpha (0.55f));
            juce::Path shade;

            if (fin > 1.0f)
                shade.addTriangle (body.getX(), body.getY(), body.getX() + fin, body.getY(), body.getX(), body.getBottom());
            if (fout > 1.0f)
                shade.addTriangle (body.getRight() - fout, body.getY(), body.getRight(), body.getY(), body.getRight(), body.getBottom());

            g.fillPath (shade);
            g.setColour (juce::Colours::white.withAlpha (0.7f));
            if (fin > 1.0f)  g.drawLine (body.getX(), body.getBottom(), body.getX() + fin, body.getY(), 1.0f);
            if (fout > 1.0f) g.drawLine (body.getRight() - fout, body.getY(), body.getRight(), body.getBottom(), 1.0f);
        }

        // A part's own effects, named on its bar.
        if (auto count = session.effectsOn (Session::ChainRef::section (clip.itemID)).size(); count > 0 && box.getWidth() > 60)
        {
            auto badge = box.withHeight (nameBarHeight).removeFromRight (40).reduced (4, 2);
            g.setColour (colours::accent);
            g.fillRoundedRectangle (badge.toFloat(), 3.0f);
            g.setColour (juce::Colours::white);
            g.setFont (fonts::mono (9.5f, fonts::Weight::semibold));
            g.drawText ("FX " + juce::String (count), badge, juce::Justification::centred);
        }

        // The part dragged across, waiting for an effect.
        if (selection.hasRange() && clip.itemID == selection.selectedClip())
        {
            auto range = selection.selectedRange();
            auto px1 = row.getX() + view.timeToX (range.getStart()), px2 = row.getX() + view.timeToX (range.getEnd());
            auto part = juce::Rectangle<int>::leftTopRightBottom (px1, box.getY() + nameBarHeight, juce::jmax (px1 + 1, px2), box.getBottom());
            g.setColour (colours::accent.withAlpha (0.28f));
            g.fillRect (part);
            g.setColour (colours::accent);
            g.drawRect (part, 1);

            if (part.getWidth() > 120)
            {
                g.setColour (juce::Colours::white);
                g.setFont (fonts::ui (10.5f, fonts::Weight::semibold));
                g.drawText ("Add an effect to this part", part.reduced (6, 4), juce::Justification::topLeft, true);
            }
        }

        // Fade handles on hover or selection
        if ((clip.itemID == hoverClip || clip.itemID == selection.selectedClip()) && box.getWidth() > 4 * handleSize)
        {
            g.setColour (juce::Colours::white);
            g.fillRoundedRectangle ((float) box.getX() + fin + 2.0f, (float) box.getY() + 3.0f, (float) handleSize - 3, (float) handleSize - 3, 1.5f);
            g.fillRoundedRectangle ((float) box.getRight() - fout - handleSize + 1.0f, (float) box.getY() + 3.0f, (float) handleSize - 3, (float) handleSize - 3, 1.5f);
        }
    }

    /** A drum pattern: its hits as ticks in four lanes (cymbals and hats on top, then toms, snare,
        kick at the bottom), taller and brighter for harder hits. */
    void paintDrumClip (juce::Graphics& g, te::Clip& clip, juce::Colour colour, juce::Rectangle<int> row)
    {
        auto pos = clip.getPosition();
        auto x1 = row.getX() + view.timeToX (pos.getStart());
        auto x2 = row.getX() + view.timeToX (pos.getEnd());
        auto box = juce::Rectangle<int>::leftTopRightBottom (x1, row.getY(), juce::jmax (x1 + 2, x2), row.getBottom());

        if (! box.intersects (row))
            return;

        paintClipBox (g, box, colour, clip.getName(), clip.itemID == selection.selectedClip());

        auto* mc = dynamic_cast<te::MidiClip*> (&clip);

        if (mc == nullptr)
            return;

        auto body = box.getIntersection (row).withTrimmedTop (nameBarHeight + 1).reduced (0, 4);
        auto laneHeight = body.getHeight() / 4.0f;
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (body);

        for (auto* n : mc->getSequence().getNotes())
        {
            auto t = clip.getTimeOfContentBeat (n->getStartBeat());

            if (t < pos.getStart() || t >= pos.getEnd())
                continue;

            auto x = row.getX() + view.timeToX (t);

            if (x < body.getX() - 2 || x > body.getRight())
                continue;

            auto voice = drumVoiceForNote (n->getNoteNumber());
            int lane = 0;   // top

            if (voice.has_value())
                switch (*voice)
                {
                    case DrumVoice::kick:                                                lane = 3; break;
                    case DrumVoice::snare: case DrumVoice::rim: case DrumVoice::clap:   lane = 2; break;
                    case DrumVoice::lowTom: case DrumVoice::midTom: case DrumVoice::highTom: lane = 1; break;
                    default:                                                             lane = 0; break;
                }

            auto strength = n->getVelocity() / 127.0f;
            auto h = laneHeight * (0.3f + 0.6f * strength);
            auto bottom = body.getY() + laneHeight * (lane + 1) - 1.0f;
            g.setColour (colour.withAlpha (0.45f + 0.55f * strength));
            g.fillRoundedRectangle ((float) x, bottom - h, 2.5f, h, 1.0f);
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
            auto x1 = row.getX() + view.timeToX (start);
            auto x2 = row.getX() + view.timeToX (session.position());

            if (x2 <= x1)
                continue;

            auto box = juce::Rectangle<int>::leftTopRightBottom (x1, row.getY(), x2, row.getBottom());
            paintClipBox (g, box, colours::record, juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x8f  Recording")), false);

            auto file = in->getRecordingFile (track.itemID);

            if (file.existsAsFile())
            {
                auto thumb = track.edit.engine.getRecordingThumbnailManager().getThumbnailFor (file);
                auto visible = box.getIntersection (row).withTrimmedTop (17);
                auto t1 = view.xToTime (visible.getX() - row.getX()) - toDuration (start);
                auto t2 = view.xToTime (visible.getRight() - row.getX()) - toDuration (start);
                g.setColour (colours::record);
                thumb->thumb->drawChannels (g, visible.reduced (0, 3), juce::jmax (0.0, t1.inSeconds()), t2.inSeconds(), 1.0f);
            }
        }
    }

    Session& session;
    Selection& selection;
    TimelineView& view;
    DragState drag;
    te::EditItemID hoverClip;
    bool draggingPlayhead = false;

    bool nearPlayhead (int x) const
    {
        return std::abs (x - (TrackHeader::width + view.timeToX (session.position()))) <= 5;
    }
    std::map<juce::String, std::unique_ptr<te::SmartThumbnail>> thumbnails;
};

//==============================================================================
ArrangeView::ArrangeView (Session& s, Selection& sel)
    : session (s), selection (sel),
      ruler (std::make_unique<Ruler> (s, view)),
      lanes (std::make_unique<Lanes> (s, sel, view))
{
    selection.addChangeListener (this);
    addAndMakeVisible (*ruler);
    addAndMakeVisible (viewport);
    addAndMakeVisible (addTrackButton);
    viewport.setViewedComponent (lanes.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    addTrackButton.onClick = [this] { addTrack(); };

    addAndMakeVisible (snapBox);
    snapBox.getProperties().set ("chip", true);
    snapBox.getProperties().set ("chipIcon", "grid");
    snapBox.setWantsKeyboardFocus (false);
    snapBox.setTooltip ("Snap recordings to the grid while dragging (G toggles, hold Option to drag freely)");
    for (auto g : { GridSize::off, GridSize::bar, GridSize::beat, GridSize::half, GridSize::quarter, GridSize::eighth })
        snapBox.addItem ("Snap " + gridName (g).toLowerCase(), (int) g + 1);
    snapBox.setSelectedId ((int) session.grid + 1, juce::dontSendNotification);
    snapBox.onChange = [this] { session.grid = (GridSize) (snapBox.getSelectedId() - 1); };
    lanes->onViewChanged = [this] { ruler->repaint(); lanes->repaint(); };
    lanes->onAddTrack = [this]
    {
        addTrack();
        selection.selectTrack (session.numTracks() - 1);
    };
    lanes->onContextMenu = [this] (te::Clip* c, int t, te::TimePosition time) { if (onContextMenu) onContextMenu (c, t, time); };

    rebuildHeaders();
    startTimerHz (30);
}

ArrangeView::~ArrangeView()
{
    selection.removeChangeListener (this);
    viewport.setViewedComponent (nullptr, false);
}

void ArrangeView::addTrack()
{
    auto n = session.numTracks();

    if (auto* t = session.addTrack ("Track " + juce::String (n + 1), true))
        t->setColour (colours::trackColour (n));

    rebuildHeaders();
}

bool ArrangeView::isInterestedInDragSource (const SourceDetails& d)
{
    return d.description.toString().startsWith ("effect:") || d.description.toString().startsWith ("drumstyle:");
}

void ArrangeView::itemDropped (const SourceDetails& d)
{
    auto inLanes = lanes->getLocalPoint (this, d.localPosition);
    auto trackIndex = inLanes.y / trackHeight;

    if (auto key = d.description.toString(); key.startsWith ("drumstyle:"))
    {
        // On a drum track it goes there; anywhere else it goes to the drum track (made if needed).
        juce::String problem;
        auto target = trackIndex < session.numTracks() && session.isDrumTrack (trackIndex) ? trackIndex : -1;
        auto at = view.xToTime (juce::jmax (0, inLanes.x - TrackHeader::width));

        if (drumui::addStyle (session, selection, key.fromFirstOccurrenceOf ("drumstyle:", false, false), target, at, problem) == nullptr)
        {
            if (onMessage) onMessage (problem);
        }
        else
        {
            rebuildHeaders();
            if (onDrumsAdded) onDrumsAdded();
        }

        return;
    }

    if (trackIndex < session.numTracks() && onEffectDropped)
        onEffectDropped (d.description.toString().fromFirstOccurrenceOf ("effect:", false, false), trackIndex);
}

bool ArrangeView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
            return true;

    return false;
}

void ArrangeView::filesDropped (const juce::StringArray& files, int x, int y)
{
    auto inLanes = lanes->getLocalPoint (this, juce::Point<int> (x, y));
    auto trackIndex = juce::jmax (0, inLanes.y / trackHeight);
    auto at = session.snap (view.xToTime (juce::jmax (0, inLanes.x - TrackHeader::width)));
    importFiles (files, trackIndex, at);
}

int ArrangeView::importFiles (const juce::StringArray& files, int trackIndex, te::TimePosition at)
{
    if (session.isRecording())
        return 0;

    int imported = 0;
    juce::StringArray failed;
    auto newTrackPerFile = trackIndex >= session.numTracks();
    auto start = at;

    for (auto& path : files)
    {
        juce::File file (path);

        if (! file.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
            continue;

        auto target = trackIndex;

        if (newTrackPerFile)
        {
            auto n = session.numTracks();

            if (auto* t = session.addTrack (file.getFileNameWithoutExtension()))
                t->setColour (colours::trackColour (n));

            target = session.numTracks() - 1;
            start = at;
        }

        if (auto* clip = session.importAudio (target, file, start))
        {
            ++imported;
            selection.selectClip (clip->itemID, target);

            if (! newTrackPerFile)
                start = clip->getPosition().getEnd();
        }
        else
        {
            failed.add (file.getFileName());
        }
    }

    rebuildHeaders();

    if (! failed.isEmpty() && onMessage)
        onMessage ("Couldn't read " + failed.joinIntoString (", ") + ". Tracksmith reads WAV, AIFF, FLAC, MP3 and OGG.");

    return imported;
}

void ArrangeView::zoom (double factor)
{
    view.zoomAround (juce::jmax (0, view.timeToX (session.position())), factor);
    ruler->repaint();
    lanes->repaint();
}

void ArrangeView::revealPlayhead()
{
    view.reveal (session.position(), lanes->getWidth());
    ruler->repaint();
    lanes->repaint();
}

void ArrangeView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    for (auto* h : headers)
        h->repaint();

    lanes->repaint();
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
            safe->selection.clear();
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

    // Tracks created outside the UI (e.g. recovered takes) get a colour from the palette too.
    for (int i = 0; i < session.numTracks(); ++i)
        if (auto* t = session.track (i); t != nullptr && t->getColour().getAlpha() == 0)
            t->setColour (colours::trackColour (i));

    for (int i = 0; i < session.numTracks(); ++i)
    {
        auto* h = headers.add (new TrackHeader (session, selection, i));
        h->onDeleteRequested = [this] (int index) { confirmDeleteTrack (index); };
        h->onArmWithoutInput = [this] (int index) { if (onArmWithoutInput) onArmWithoutInput (index); };
        h->onMenuRequested = [this] (int index) { if (onContextMenu) onContextMenu (nullptr, index, session.position()); };
        h->onTunerRequested = [this] (int index, juce::Component& anchor) { if (onTunerRequested) onTunerRequested (index, anchor); };
        h->onShowEffects = [this] (int index) { if (onShowEffects) onShowEffects (index); };
        lanes->addAndMakeVisible (h);
    }

    selection.tracksChanged (session.numTracks());
    lanes->pruneThumbnails();
    layoutRows();
}

void ArrangeView::layoutRows()
{
    auto width = viewport.getMaximumVisibleWidth();
    auto rows = session.numTracks();
    lanes->setSize (juce::jmax (1, width), juce::jmax (viewport.getHeight(), rows * trackHeight + 72));

    for (int i = 0; i < headers.size(); ++i)
        headers[i]->setBounds (0, i * trackHeight, TrackHeader::width, trackHeight);
}

void ArrangeView::paint (juce::Graphics& g)
{
    // "TRACKS" corner above the headers
    auto corner = juce::Rectangle<int> (0, 0, TrackHeader::width, rulerHeight);
    g.setColour (colours::panel);
    g.fillRect (corner);
    g.setColour (colours::line);
    g.drawHorizontalLine (rulerHeight - 1, 0.0f, (float) TrackHeader::width);
    g.drawVerticalLine (TrackHeader::width - 1, 0.0f, (float) getHeight());
    g.setColour (colours::faint);
    g.setFont (fonts::caps());
    auto n = session.numTracks();
    g.drawText (n == 1 ? juce::String ("1 TRACK") : juce::String (n) + " TRACKS", corner.reduced (14, 0), juce::Justification::centredLeft);
}

void ArrangeView::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (rulerHeight);
    auto corner = top.removeFromLeft (TrackHeader::width);
    addTrackButton.setBounds (corner.removeFromRight (34).reduced (4, 5));
    corner.removeFromRight (4);
    snapBox.setBounds (corner.removeFromRight (96).withSizeKeepingCentre (96, 22));
    ruler->setBounds (top);
    viewport.setBounds (r);
    layoutRows();
}

void ArrangeView::timerCallback()
{
    if (headers.size() != session.numTracks())
    {
        rebuildHeaders();
        repaint (0, 0, TrackHeader::width, rulerHeight);
    }

    if (snapBox.getSelectedId() != (int) session.grid + 1)
        snapBox.setSelectedId ((int) session.grid + 1, juce::dontSendNotification);

    for (auto* h : headers)
        h->updateInputLight();

    if (++framesSinceHeaderRefresh >= 6)
    {
        framesSinceHeaderRefresh = 0;

        for (auto* h : headers)
            h->refresh();
    }

    auto moving = session.isPlaying() || session.isRecording();

    // Keep the playhead on screen while playing.
    if (session.isPlaying())
    {
        auto laneWidth = viewport.getMaximumVisibleWidth() - TrackHeader::width;
        auto x = view.timeToX (session.position());

        if (laneWidth > 100 && (x > laneWidth - 20 || x < 0))
            view.startSeconds = juce::jmax (0.0, session.position().inSeconds() - 0.1 * laneWidth / view.pixelsPerSecond);
    }

    // Redraw every frame while the playhead moves, otherwise a few times a second.
    if (moving || ++framesSinceRepaint >= 8)
    {
        framesSinceRepaint = 0;
        ruler->repaint();
        lanes->repaint();
    }
}
}
