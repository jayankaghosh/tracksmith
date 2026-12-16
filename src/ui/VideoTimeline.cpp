#include "VideoTimeline.h"

namespace ts
{
namespace
{
    constexpr int nameWidth = 70, handle = 9;

    juce::String clock (double s)
    {
        s = juce::jmax (0.0, s);
        auto m = (int) (s / 60.0);
        return juce::String (m) + ":" + juce::String (s - m * 60.0, 1).paddedLeft ('0', 4);
    }

    juce::String rulerClock (double s)
    {
        auto whole = juce::roundToInt (s);
        return juce::String (whole / 60) + ":" + juce::String (whole % 60).paddedLeft ('0', 2);
    }
}

VideoTimeline::VideoTimeline (VideoController& c) : controller (c)
{
    earlier.setTooltip ("The song starts 10 ms earlier (Shift: one frame)");
    later.setTooltip ("The song starts 10 ms later (Shift: one frame)");
    syncAgain.setTooltip ("Lines the song up with the camera's sound again");
    earlier.onClick = [this] { nudge (-1); };
    later.onClick = [this] { nudge (1); };
    syncAgain.onClick = [this] { controller.syncAgain(); };
    chooseSong.onClick = [this] { if (onChooseSong) onChooseSong(); };

    for (auto* b : { &earlier, &later, &syncAgain, &chooseSong })
        addChildComponent (b);
}

VideoTimeline::~VideoTimeline() = default;

void VideoTimeline::nudge (int direction)
{
    auto fps = controller.project().info.fps;
    auto step = juce::ModifierKeys::currentModifiers.isShiftDown() && fps > 0 ? 1.0 / fps : 0.01;
    controller.setSongOffset (controller.project().songOffset + direction * step);
}

double VideoTimeline::trimEnd() const
{
    auto& p = controller.project();
    return p.trimEnd < 0 ? p.info.duration : p.trimEnd;
}

float VideoTimeline::xOf (double t) const
{
    auto d = juce::jmax (0.001, duration());
    return (float) videoLane.getX() + (float) (t / d) * (float) videoLane.getWidth();
}

double VideoTimeline::timeAt (float x) const
{
    return juce::jlimit (0.0, duration(), (x - (float) videoLane.getX()) / juce::jmax (1.0f, (float) videoLane.getWidth()) * duration());
}

te::WaveAudioClip* VideoTimeline::songClip() const
{
    auto* s = controller.songSession();
    auto* t = s != nullptr && s->numTracks() > 0 ? s->track (0) : nullptr;
    return t != nullptr && ! t->getClips().isEmpty() ? dynamic_cast<te::WaveAudioClip*> (t->getClips()[0]) : nullptr;
}

void VideoTimeline::refresh()
{
    auto hasSong = controller.isOpen() && controller.project().song != juce::File();
    earlier.setVisible (hasSong);
    later.setVisible (hasSong);
    syncAgain.setVisible (hasSong);
    chooseSong.setVisible (controller.isOpen() && ! hasSong);

    if (thumbsFor != controller.project().folder)
    {
        thumbs.clear();
        thumbsFor = controller.project().folder;
        resized();
    }

    auto* clip = songClip();
    auto file = clip != nullptr ? clip->getOriginalFile() : juce::File();

    if (file != waveFile)
    {
        waveFile = file;
        wave = nullptr;

        if (file.existsAsFile())
            wave = std::make_unique<te::SmartThumbnail> (clip->edit.engine, te::AudioFile (clip->edit.engine, file), *this, &clip->edit);
    }

    repaint();
}

void VideoTimeline::setPosition (double t)
{
    if (juce::exactlyEqual (t, position))
        return;

    // Only the strips under the old and the new playhead (its triangle is 12 px wide).
    auto strip = [this] { return juce::Rectangle<int> (juce::roundToInt (xOf (position)) - 8, 0, 16, getHeight()); };
    repaint (strip());
    position = t;
    repaint (strip());
}

double VideoTimeline::tileTime (size_t i) const
{
    auto tile = (double) videoLane.getWidth() / (double) thumbs.size();
    return timeAt (xOf (0) + (float) (((double) i + 0.5) * tile));
}

double VideoTimeline::missingThumbnail() const
{
    for (size_t i = 0; i < thumbs.size(); ++i)
        if (! thumbs[i].isValid())
            return tileTime (i);

    return -1.0;
}

void VideoTimeline::setThumbnail (double time, const juce::Image& still)
{
    for (size_t i = 0; i < thumbs.size(); ++i)
    {
        if (thumbs[i].isValid() || ! juce::exactlyEqual (tileTime (i), time))
            continue;

        // A small copy, cut to the tile's shape from the middle of the picture.
        auto w = juce::roundToInt ((double) videoLane.getWidth() / (double) thumbs.size()), h = videoLane.getHeight();
        juce::Image small (juce::Image::RGB, juce::jmax (1, w), juce::jmax (1, h), false);
        juce::Graphics g (small);

        if (still.isValid())
            g.drawImageWithin (still, 0, 0, small.getWidth(), small.getHeight(), juce::RectanglePlacement::fillDestination);
        else
            g.fillAll (colours::raised2);   // couldn't be decoded: not asked for again

        thumbs[i] = small;
        repaint (videoLane);
        return;
    }
}

void VideoTimeline::resized()
{
    auto r = getLocalBounds().reduced (14, 12);
    header = r.removeFromTop (26);
    r.removeFromTop (10);
    ruler = r.removeFromTop (16).withTrimmedLeft (nameWidth);
    r.removeFromTop (8);
    videoLane = r.removeFromTop (52).withTrimmedLeft (nameWidth);
    r.removeFromTop (8);
    songLane = r.removeFromTop (52).withTrimmedLeft (nameWidth);

    // One picture per tile, tiles about the shape of the video.
    auto& info = controller.project().info;
    auto aspect = info.width > 0 && info.height > 0 ? (double) info.width / info.height : 16.0 / 9.0;
    auto count = (size_t) juce::jlimit (1, 40, juce::roundToInt (videoLane.getWidth() / (videoLane.getHeight() * aspect)));

    if (count != thumbs.size())
        thumbs.assign (count, {});

    auto font = fonts::ui (12.0f);
    auto h = header;
    h.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (font, "Song starts 00.00 s before the video") + 14);

    for (auto* b : { &earlier, &later, &syncAgain })
    {
        b->setBounds (h.removeFromLeft (b == &syncAgain ? 84 : 70).reduced (0, 1));
        h.removeFromLeft (8);
    }

    chooseSong.setBounds (header.withX (header.getX() + juce::GlyphArrangement::getStringWidthInt (font, "Playing the camera's sound") + 14).withWidth (100).reduced (0, 1));
}

void VideoTimeline::paint (juce::Graphics& g)
{
    auto box = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (box, 12.0f);
    g.setColour (colours::line);
    g.drawRoundedRectangle (box, 12.0f, 1.0f);

    if (! controller.isOpen())
        return;

    auto& p = controller.project();
    auto [fadeIn, fadeOut] = p.effectiveFades();
    auto t0 = p.trimStart, t1 = trimEnd();

    // Header: where the song starts, and the cut on the right.
    g.setFont (fonts::ui (12.0f));
    g.setColour (colours::text);
    juce::String offsetText = "Playing the camera's sound";

    if (p.song != juce::File())
    {
        auto o = p.songOffset;
        offsetText = juce::approximatelyEqual (o, 0.0) ? "Song starts with the video"
                   : "Song starts " + juce::String (std::abs (o), 2) + " s " + (o > 0 ? "into" : "before") + " the video";
    }

    g.drawText (offsetText, header, juce::Justification::centredLeft);

    auto trimmed = t0 > 0.05 || t1 < duration() - 0.05;
    const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  ")), dash (juce::CharPointer_UTF8 (" \xe2\x80\x93 "));
    auto cut = (trimmed ? "Trimmed " + clock (t0) + dash + clock (t1) : "Length " + clock (duration()))
             + dot + "Fade in " + juce::String (fadeIn, 1) + " s" + dot + "Fade out " + juce::String (fadeOut, 1) + " s";
    g.setColour (colours::dim);
    g.drawText (cut, header, juce::Justification::centredRight);

    // Ruler
    g.setFont (fonts::ui (10.0f));
    g.setColour (colours::faint);
    auto steps = { 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0, 600.0 };
    auto step = 600.0;

    for (auto s : steps)
        if (xOf (s) - xOf (0) >= 70.0f) { step = s; break; }

    for (double t = 0; t < duration() - step * 0.4; t += step)
        g.drawText (rulerClock (t), juce::Rectangle<float> (xOf (t) - 2, (float) ruler.getY(), 60, 14), juce::Justification::centredLeft);

    g.drawText (rulerClock (duration()), juce::Rectangle<float> (xOf (duration()) - 60, (float) ruler.getY(), 60, 14), juce::Justification::centredRight);
    g.setColour (colours::gridFine);
    g.drawHorizontalLine (ruler.getBottom(), (float) ruler.getX(), (float) ruler.getRight());

    // Lane names and wells
    g.setFont (fonts::ui (11.0f));
    g.setColour (colours::dim);
    g.drawText ("Video", videoLane.withX (videoLane.getX() - nameWidth).withWidth (nameWidth), juce::Justification::centredLeft);
    g.drawText (p.song != juce::File() ? "Song" : "Sound", songLane.withX (songLane.getX() - nameWidth).withWidth (nameWidth), juce::Justification::centredLeft);

    for (auto lane : { videoLane, songLane })
    {
        g.setColour (colours::well);
        g.fillRoundedRectangle (lane.toFloat(), 6.0f);
    }

    // Video lane: the pictures, the kept part framed in violet, the fades shaded to black.
    auto clipBox = juce::Rectangle<float> (xOf (t0), (float) videoLane.getY(), xOf (t1) - xOf (t0), (float) videoLane.getHeight());
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path round;
        round.addRoundedRectangle (videoLane.toFloat(), 6.0f);
        g.reduceClipRegion (round);
        auto tile = (float) videoLane.getWidth() / (float) juce::jmax ((size_t) 1, thumbs.size());

        for (size_t i = 0; i < thumbs.size(); ++i)
        {
            auto r = juce::Rectangle<float> ((float) videoLane.getX() + tile * (float) i, (float) videoLane.getY(), tile, (float) videoLane.getHeight());

            if (thumbs[i].isValid())
            {
                g.setOpacity (0.8f);
                g.drawImage (thumbs[i], r);
                g.setOpacity (1.0f);
            }
            else
            {
                g.setColour (colours::raised2);
                g.fillRect (r);
            }

            g.setColour (colours::base);
            g.fillRect (r.getRight() - 1.0f, r.getY(), 1.0f, r.getHeight());
        }

        auto fin = juce::Rectangle<float> (clipBox.getX(), clipBox.getY(), xOf (t0 + fadeIn) - clipBox.getX(), clipBox.getHeight());
        auto fout = juce::Rectangle<float> (xOf (t1 - fadeOut), clipBox.getY(), clipBox.getRight() - xOf (t1 - fadeOut), clipBox.getHeight());
        juce::Path in, out;
        in.addTriangle (fin.getTopLeft(), fin.getTopRight(), fin.getBottomLeft());
        out.addTriangle (fout.getTopLeft(), fout.getTopRight(), fout.getBottomRight());
        g.setColour (colours::base.withAlpha (0.8f));
        g.fillPath (in);
        g.fillPath (out);

        g.setColour (colours::base.withAlpha (0.72f));
        g.fillRect (videoLane.toFloat().withRight (clipBox.getX()));
        g.fillRect (videoLane.toFloat().withLeft (clipBox.getRight()));
    }

    g.setColour (colours::accent);
    g.drawRoundedRectangle (clipBox.reduced (0.5f), 6.0f, 1.0f);
    g.fillRect (clipBox.withWidth (4.0f));
    g.fillRect (clipBox.withLeft (clipBox.getRight() - 4.0f));
    g.setColour (colours::text);

    for (auto x : { xOf (t0 + fadeIn), xOf (t1 - fadeOut) })
        g.fillEllipse (x - handle / 2.0f, clipBox.getY() - 1.0f, (float) handle, (float) handle);

    // Song lane: the song where it plays (the camera's sound from 0), its waveform, outside the cut dimmed.
    if (auto* clip = songClip())
    {
        auto offset = p.song == juce::File() ? 0.0 : p.songOffset;
        auto length = clip->getSourceLength().inSeconds();
        auto from = juce::jmax (0.0, offset), to = juce::jmin (duration(), offset + length);

        if (to > from)
        {
            juce::Graphics::ScopedSaveState save (g);
            juce::Path round;
            round.addRoundedRectangle (songLane.toFloat(), 6.0f);
            g.reduceClipRegion (round);

            auto r = juce::Rectangle<float> (xOf (from), (float) songLane.getY(), xOf (to) - xOf (from), (float) songLane.getHeight());
            g.setColour (colours::raised);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (colours::teal);
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);

            if (wave != nullptr)
            {
                g.setColour (colours::teal.withAlpha (0.75f));
                wave->drawChannels (g, r.reduced (4.0f, 6.0f).toNearestInt(),
                                    { te::TimePosition::fromSeconds (from - offset), te::TimePosition::fromSeconds (to - offset) }, 1.0f);
            }

            g.setColour (colours::base.withAlpha (0.72f));
            g.fillRect (songLane.toFloat().withRight (clipBox.getX()));
            g.fillRect (songLane.toFloat().withLeft (clipBox.getRight()));
        }
    }

    // Playhead
    auto x = xOf (position);
    g.setColour (colours::pink);
    g.fillRect (x - 1.0f, (float) ruler.getY() + 2.0f, 2.0f, (float) (songLane.getBottom() - ruler.getY() - 2));
    juce::Path tri;
    tri.addTriangle (x - 6.0f, (float) ruler.getY() - 2.0f, x + 6.0f, (float) ruler.getY() - 2.0f, x, (float) ruler.getY() + 6.0f);
    g.fillPath (tri);
}

VideoTimeline::Grab VideoTimeline::grabAt (juce::Point<float> pt) const
{
    if (! controller.isOpen())
        return Grab::none;

    auto& p = controller.project();
    auto [fadeIn, fadeOut] = p.effectiveFades();
    auto top = (float) videoLane.getY() + 3.0f;

    if (videoLane.toFloat().expanded (0, 6).contains (pt))
    {
        if (pt.getDistanceFrom ({ xOf (p.trimStart + fadeIn), top }) < 9.0f) return Grab::fadeIn;
        if (pt.getDistanceFrom ({ xOf (trimEnd() - fadeOut), top }) < 9.0f) return Grab::fadeOut;
        if (std::abs (pt.x - xOf (p.trimStart)) < 7.0f) return Grab::trimStart;
        if (std::abs (pt.x - xOf (trimEnd())) < 7.0f) return Grab::trimEnd;
    }

    auto lanes = ruler.getUnion (songLane).toFloat().expanded (0, 4);
    return lanes.contains (pt) ? Grab::seek : Grab::none;
}

void VideoTimeline::mouseMove (const juce::MouseEvent& e)
{
    auto g = grabAt (e.position);
    setMouseCursor (g == Grab::trimStart || g == Grab::trimEnd ? juce::MouseCursor::LeftRightResizeCursor
                  : g == Grab::fadeIn || g == Grab::fadeOut ? juce::MouseCursor::DraggingHandCursor
                  : juce::MouseCursor::NormalCursor);
}

void VideoTimeline::mouseDown (const juce::MouseEvent& e)
{
    grab = grabAt (e.position);
    mouseDrag (e);
}

void VideoTimeline::mouseDrag (const juce::MouseEvent& e)
{
    auto& p = controller.project();
    auto t = timeAt (e.position.x);
    auto [fadeIn, fadeOut] = p.effectiveFades();

    switch (grab)
    {
        case Grab::seek:      if (onSeek) onSeek (t); break;
        case Grab::trimStart: controller.setTrim (t, p.trimEnd); if (onSeek) onSeek (controller.project().trimStart); break;
        case Grab::trimEnd:   controller.setTrim (p.trimStart, t >= duration() - 0.02 ? -1.0 : t); if (onSeek) onSeek (trimEnd()); break;
        case Grab::fadeIn:    controller.setFades (juce::jmax (0.0, t - p.trimStart), fadeOut); break;
        case Grab::fadeOut:   controller.setFades (fadeIn, juce::jmax (0.0, trimEnd() - t)); break;
        case Grab::none:      break;
    }
}

void VideoTimeline::mouseUp (const juce::MouseEvent&)
{
    grab = Grab::none;
}
}
