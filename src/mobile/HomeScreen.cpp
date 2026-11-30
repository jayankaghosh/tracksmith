#include "App.h"

namespace ts::mobile
{
using namespace colours;
using fonts::Weight;

namespace
{
    /** A big tappable card: "Sing" / "Record". */
    struct ModeCard : juce::Component
    {
        ModeCard (juce::String t, juce::String s, IconButton::Icon i, juce::Colour c) : title (t), sub (s), icon (i), tint (c) {}

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            juce::ColourGradient grad (tint.withAlpha (down ? 0.55f : 0.38f), r.getX(), r.getY(), raised, r.getRight(), r.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (r, 22.0f);
            g.setColour (tint.withAlpha (0.5f));
            g.drawRoundedRectangle (r, 22.0f, 1.2f);

            auto badge = juce::Rectangle<float> (52.0f, 52.0f).withPosition (r.getX() + 18.0f, r.getY() + 18.0f);
            g.setColour (tint);
            g.fillEllipse (badge);
            g.setColour (text);
            g.fillPath (IconButton::pathFor (icon, badge.reduced (10.0f)));

            g.setFont (fonts::ui (24.0f, Weight::bold));
            g.drawText (title, r.withTrimmedLeft (18.0f).withTrimmedTop (r.getHeight() - 74.0f).withHeight (30.0f), juce::Justification::centredLeft);
            g.setColour (dim);
            g.setFont (fonts::ui (14.0f));
            g.drawFittedText (sub, r.withTrimmedLeft (18.0f).withTrimmedRight (12.0f).withTrimmedTop (r.getHeight() - 42.0f).toNearestInt(),
                              juce::Justification::topLeft, 2);
        }

        void mouseDown (const juce::MouseEvent&) override  { down = true; repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            down = false;
            repaint();

            if (getLocalBounds().contains (e.getPosition()) && e.getDistanceFromDragStart() < 12 && onTap)
                onTap();
        }

        juce::String title, sub;
        IconButton::Icon icon;
        juce::Colour tint;
        bool down = false;
        std::function<void()> onTap;
    };

    /** One song in the list. Tap opens it; holding it offers to delete. */
    struct SongRow : juce::Component
    {
        explicit SongRow (const Song& s)
            : folder (s.folder), name (s.name), kind (s.isKaraoke() ? "Karaoke" : "Recording"),
              detail (formatTime (s.lengthSeconds) + "  ·  " + juce::String ((int) s.tracks.size()) + ((s.tracks.size() == 1) ? " take" : " takes")),
              tint (s.isKaraoke() ? accent : pink) {}

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.0f, 3.0f);
            g.setColour (down ? raised2 : raised);
            g.fillRoundedRectangle (r, 14.0f);

            auto dot = juce::Rectangle<float> (40.0f, 40.0f).withCentre ({ r.getX() + 32.0f, r.getCentreY() });
            g.setColour (tint.withAlpha (0.25f));
            g.fillEllipse (dot);
            g.setColour (tint);
            g.fillPath (IconButton::pathFor (kind == "Karaoke" ? IconButton::Icon::mic : IconButton::Icon::record, dot.reduced (9.0f)));

            auto t = r.withTrimmedLeft (64.0f).reduced (0.0f, 10.0f);
            g.setColour (text);
            g.setFont (fonts::ui (17.0f, Weight::semibold));
            g.drawText (name, t.removeFromTop (t.getHeight() / 2), juce::Justification::bottomLeft, true);
            g.setColour (dim);
            g.setFont (fonts::ui (13.0f));
            g.drawText (kind + "  ·  " + detail, t, juce::Justification::topLeft, true);
        }

        void mouseDown (const juce::MouseEvent&) override  { down = true; repaint(); }
        void mouseDrag (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() > 12) { down = false; repaint(); } }
        void mouseUp (const juce::MouseEvent& e) override
        {
            auto wasDown = down;
            down = false;
            repaint();

            if (! wasDown || e.getDistanceFromDragStart() > 12)
                return;

            if (e.getLengthOfMousePress() > 600) { if (onHold) onHold(); }
            else if (onTap) onTap();
        }

        juce::File folder;
        juce::String name, kind, detail;
        juce::Colour tint;
        bool down = false;
        std::function<void()> onTap, onHold;
    };

    class HomeScreen : public juce::Component
    {
    public:
        explicit HomeScreen (Host& h) : host (h)
        {
            sing.onTap = [this] { host.newKaraoke(); };
            record.onTap = [this] { host.newStudio(); };
            addAndMakeVisible (sing);
            addAndMakeVisible (record);

            list.setViewedComponent (&listContent, false);
            list.setScrollBarsShown (false, false, true, false);
            list.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);
            addAndMakeVisible (list);
            refresh();
        }

        void refresh()
        {
            rows.clear();
            listContent.removeAllChildren();

            for (auto& s : allSongs())
            {
                auto row = std::make_unique<SongRow> (s);
                auto folder = s.folder;
                auto name = s.name;
                row->onTap = [this, folder] { host.openSong (folder); };
                row->onHold = [this, folder, name] { askToDelete (folder, name); };
                listContent.addAndMakeVisible (*row);
                rows.push_back (std::move (row));
            }

            resized();
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (base);

            // The logo's glow behind the header.
            auto top = getLocalBounds().toFloat().removeFromTop (320.0f);
            juce::ColourGradient glow (indigo.withAlpha (0.55f), top.getCentreX(), top.getY() - 40.0f,
                                       base.withAlpha (0.0f), top.getCentreX(), top.getBottom(), true);
            g.setGradientFill (glow);
            g.fillRect (top);

            auto header = headerBounds.toFloat();
            g.drawImage (logoImage(), header.removeFromLeft (52.0f).withSizeKeepingCentre (48.0f, 48.0f), juce::RectanglePlacement::centred);
            header.removeFromLeft (12.0f);
            g.setColour (text);
            g.setFont (fonts::ui (28.0f, Weight::bold));
            g.drawText ("Tracksmith", header.removeFromTop (header.getHeight() * 0.6f), juce::Justification::bottomLeft);
            g.setColour (dim);
            g.setFont (fonts::ui (14.0f));
            g.drawText ("Sing. Record. Share.", header, juce::Justification::topLeft);

            g.setColour (faint);
            g.setFont (fonts::caps (12.0f));
            g.drawText ("YOUR SONGS", listTitle, juce::Justification::bottomLeft);

            if (rows.empty())
            {
                g.setColour (dim);
                g.setFont (fonts::ui (15.0f));
                g.drawFittedText ("Songs you sing or record show up here.\nHold one to delete it.", list.getBounds().withHeight (80),
                                  juce::Justification::centred, 3);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds();
            r = safeInsets().subtractedFrom (r).reduced (18, 8);
            headerBounds = r.removeFromTop (72);
            r.removeFromTop (12);

            auto cards = r.removeFromTop (juce::jlimit (150, 200, getHeight() / 4));
            sing.setBounds (cards.removeFromLeft (cards.getWidth() / 2).withTrimmedRight (6));
            record.setBounds (cards.withTrimmedLeft (6));

            r.removeFromTop (12);
            listTitle = r.removeFromTop (28);
            list.setBounds (r.withTrimmedTop (6));

            auto y = 0;
            for (auto& row : rows)
            {
                row->setBounds (0, y, list.getWidth(), 74);
                y += 74;
            }
            listContent.setSize (list.getWidth(), y + 20);
        }

        void visibilityChanged() override
        {
            if (isVisible())
                refresh();
        }

    private:
        void askToDelete (const juce::File& folder, const juce::String& name)
        {
            auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::WarningIcon, "Delete " + name + "?",
                                                                         "Its takes are deleted with it. This can't be undone.", "Delete", "Keep");
            juce::Component::SafePointer<HomeScreen> safe (this);
            juce::NativeMessageBox::showForOptionsAsync (options, [safe, folder] (int result)
            {
                if (result == 1 && safe != nullptr)
                {
                    folder.deleteRecursively();
                    safe->refresh();
                }
            });
        }

        Host& host;
        ModeCard sing { "Sing", "Any song from your phone, the voice taken out", IconButton::Icon::mic, accent };
        ModeCard record { "Record", "Layer takes over music or a click", IconButton::Icon::record, pink.darker (0.2f) };
        juce::Viewport list;
        juce::Component listContent;
        std::vector<std::unique_ptr<SongRow>> rows;
        juce::Rectangle<int> headerBounds, listTitle;
    };
}

std::unique_ptr<juce::Component> makeHomeScreen (Host& host)
{
    return std::make_unique<HomeScreen> (host);
}
}
