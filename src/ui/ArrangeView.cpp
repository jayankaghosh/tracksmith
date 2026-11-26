#include "ArrangeView.h"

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
        g.setFont (fonts::mono (10.5f, fonts::Weight::medium));

        forEachGridLine (session, view, getWidth(), [&] (int x, bool isBar, int bar, double pxPerBar)
        {
            if (isBar)
            {
                g.setColour (colours::line2);
                g.drawVerticalLine (x, 0.0f, (float) getHeight());

                auto every = pxPerBar >= 34.0 ? 1 : pxPerBar >= 17.0 ? 2 : pxPerBar >= 8.5 ? 4 : 8;

                if ((bar - 1) % every == 0)
                {
                    g.setColour (colours::dim);
                    g.drawText (juce::String (bar), x + 5, 0, 40, getHeight(), juce::Justification::centredLeft);
                }
            }
            else
            {
                g.setColour (colours::line);
                g.drawVerticalLine (x, (float) getHeight() - 6.0f, (float) getHeight());
            }
        });

        // Loop region band
        if (auto loop = session.loopRange(); loop.getLength() > te::TimeDuration())
        {
            auto x1 = view.timeToX (loop.getStart()), x2 = view.timeToX (loop.getEnd());
            auto band = juce::Rectangle<float> ((float) x1, (float) getHeight() - 7.0f, (float) (x2 - x1), 5.0f);
            g.setColour (session.looping() ? colours::accent : colours::line2);
            g.fillRoundedRectangle (band, 2.5f);

            if (session.punch())
            {
                g.setColour (colours::record);
                g.fillRect ((float) x1, 0.0f, 1.5f, (float) getHeight());
                g.fillRect ((float) x2 - 1.5f, 0.0f, 1.5f, (float) getHeight());
            }
        }

        // Markers: a small accent flag with the name
        auto markers = session.markers();

        for (int i = 0; i < markers.size(); ++i)
        {
            auto x = view.timeToX (markers[i].first);

            if (x < -100 || x > getWidth())
                continue;

            auto label = markers[i].second;
            auto w = juce::GlyphArrangement::getStringWidthInt (fonts::ui (10.0f, fonts::Weight::semibold), label) + 12;
            juce::Rectangle<float> flag ((float) x, 3.0f, (float) w, 14.0f);
            g.setColour (colours::accent);
            g.fillRoundedRectangle (flag, 3.0f);
            g.fillRect ((float) x, 3.0f, 1.5f, (float) getHeight() - 3.0f);
            g.setColour (juce::Colours::white);
            g.setFont (fonts::ui (10.0f, fonts::Weight::semibold));
            g.drawText (label, flag.withTrimmedLeft (5.0f), juce::Justification::centredLeft, false);
        }

        auto px = view.timeToX (session.position());

        if (px >= -6 && px <= getWidth() + 6)
        {
            juce::Path p;
            p.addTriangle ((float) px - 5.0f, 0.0f, (float) px + 5.0f, 0.0f, (float) px, 7.0f);
            g.setColour (colours::pink);
            g.fillPath (p);
            g.fillRect ((float) px, 0.0f, 1.0f, (float) getHeight());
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

    static constexpr int loopStripHeight = 9;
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

            if (p.y < 18 && p.x >= x - 2 && p.x <= x + w)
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

            if (i == selection.selectedTrack())
            {
                g.setColour (colours::raised.withAlpha (0.55f));
                g.fillRect (row);
            }

            g.setColour (colours::line);
            g.drawHorizontalLine (row.getBottom() - 1, (float) row.getX(), (float) row.getRight());

            if (auto* t = session.track (i))
            {
                juce::Graphics::ScopedSaveState save (g);
                g.reduceClipRegion (row);

                for (auto* c : t->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        paintClip (g, *wc, t->getColour(), row.withTrimmedTop (5).withTrimmedBottom (6));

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

        auto px = lane.getX() + view.timeToX (session.position());

        if (px >= lane.getX())
        {
            g.setColour (colours::pink);
            g.fillRect ((float) px, 0.0f, 1.0f, (float) getHeight());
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

    enum class Hit { none, body, trimStart, trimEnd, fadeIn, fadeOut };

    void mouseMove (const juce::MouseEvent& e) override
    {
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
                        : hit == Hit::body                          ? juce::MouseCursor::DraggingHandCursor
                                                                     : juce::MouseCursor::NormalCursor);
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hoverClip = {};
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.x < TrackHeader::width)
            return;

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
            // Clicking empty space moves the playhead there; keep dragging to scrub it.
            draggingPlayhead = true;
            session.setPosition (view.xToTime (e.x - TrackHeader::width));
            return;
        }

        if (session.isRecording())
            return;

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

    static void paintClipBox (juce::Graphics& g, juce::Rectangle<int> box, juce::Colour c, const juce::String& name, bool selected)
    {
        auto r = box.toFloat();
        g.setColour (c.interpolatedWith (colours::panel, 0.84f));
        g.fillRoundedRectangle (r, 5.0f);

        // Caption strip in the track colour
        {
            juce::Graphics::ScopedSaveState save (g);
            juce::Path clip;
            clip.addRoundedRectangle (r, 5.0f);
            g.reduceClipRegion (clip);
            g.setColour (c.interpolatedWith (juce::Colours::black, 0.3f));
            g.fillRect (r.withHeight (16.0f));
        }

        g.setColour (selected ? juce::Colours::white : c.interpolatedWith (colours::panel, 0.45f));
        g.drawRoundedRectangle (r.reduced (selected ? 1.0f : 0.5f), 5.0f, selected ? 1.5f : 1.0f);

        g.setColour (juce::Colours::white);
        g.setFont (fonts::ui (10.5f, fonts::Weight::semibold));
        g.drawText (name, box.withHeight (16).reduced (6, 0), juce::Justification::centredLeft, true);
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
            auto visible = box.getIntersection (row).withTrimmedTop (17);
            auto t1 = view.xToTime (visible.getX() - row.getX());
            auto t2 = view.xToTime (visible.getRight() - row.getX());
            auto offset = pos.getOffset();
            te::TimeRange source { te::TimePosition() + (t1 - pos.getStart()) + offset,
                                   te::TimePosition() + (t2 - pos.getStart()) + offset };

            g.setColour (colour);
            thumb->drawChannels (g, visible.reduced (0, 3), source, clip.getGain());
        }

        // Fades: shade the faded corner and draw the curve
        auto body = box.withTrimmedTop (16).toFloat();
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

        // Fade handles on hover or selection
        if ((clip.itemID == hoverClip || clip.itemID == selection.selectedClip()) && box.getWidth() > 4 * handleSize)
        {
            g.setColour (juce::Colours::white);
            g.fillRoundedRectangle ((float) box.getX() + fin + 2.0f, (float) box.getY() + 3.0f, (float) handleSize - 3, (float) handleSize - 3, 1.5f);
            g.fillRoundedRectangle ((float) box.getRight() - fout - handleSize + 1.0f, (float) box.getY() + 3.0f, (float) handleSize - 3, (float) handleSize - 3, 1.5f);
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
    lanes->onViewChanged = [this] { ruler->repaint(); lanes->repaint(); };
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
    return d.description.toString().startsWith ("effect:");
}

void ArrangeView::itemDropped (const SourceDetails& d)
{
    auto inLanes = lanes->getLocalPoint (this, d.localPosition);
    auto trackIndex = inLanes.y / trackHeight;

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
    lanes->setSize (juce::jmax (1, width), juce::jmax (viewport.getHeight(), rows * trackHeight));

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
    g.drawText ("TRACKS", corner.reduced (12, 0), juce::Justification::centredLeft);
}

void ArrangeView::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (rulerHeight);
    addTrackButton.setBounds (top.removeFromLeft (TrackHeader::width).removeFromRight (34).reduced (5, 3));
    ruler->setBounds (top);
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
