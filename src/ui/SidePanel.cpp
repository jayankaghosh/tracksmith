#include "SidePanel.h"

namespace ts
{
//==============================================================================
/** The effect catalogue grouped by category: click to select, double-click to add, drag onto a track. */
class SidePanel::EffectList : public juce::Component
{
public:
    explicit EffectList (SidePanel& o) : owner (o) { rebuild ({}); }

    struct Row { bool header; juce::String text, sub, key; juce::Colour dot {}; };

    /** Chains take the colour of what they are for; effects their category's colour. */
    static juce::Colour chainColour (const juce::String& name)
    {
        if (name.containsIgnoreCase ("vocal"))  return colours::trackColour (1);
        if (name.containsIgnoreCase ("bass"))   return colours::trackColour (2);
        if (name.containsIgnoreCase ("master")) return colours::accent;
        if (name.containsIgnoreCase ("guitar") || name.containsIgnoreCase ("electric")) return colours::trackColour (3);
        return colours::trackColour (5);
    }

    void rebuild (const juce::String& filter)
    {
        rows.clear();

        auto matches = [&] (const juce::String& s) { return filter.isEmpty() || s.containsIgnoreCase (filter); };

        if (! effects::chains().empty())
        {
            bool any = false;
            for (auto& c : effects::chains())
                if (matches (c.name) || matches ("chain"))
                {
                    if (! any) rows.push_back ({ true, "Chains", {}, {} });
                    any = true;
                    rows.push_back ({ false, c.name, juce::String ((int) c.steps.size()) + " fx", "chain:" + c.name, chainColour (c.name) });
                }
        }

        for (auto& category : effects::categories())
        {
            bool any = false;

            for (auto& e : effects::catalogue())
            {
                if (e.category != category || ! (matches (e.name) || matches (e.category) || matches (e.description)))
                    continue;

                if (! any) rows.push_back ({ true, category, {}, {} });
                any = true;
                rows.push_back ({ false, e.name, e.description, e.id, colours::categoryColour (categoryColourIndex (category)) });
            }
        }

        setSize (SidePanel::width, (int) rows.size() * rowHeight + 8);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        for (size_t i = 0; i < rows.size(); ++i)
        {
            auto r = juce::Rectangle<int> (0, (int) i * rowHeight, getWidth(), rowHeight);
            auto& row = rows[i];

            if (row.header)
            {
                g.setColour (colours::faint);
                g.setFont (fonts::caps());
                g.drawText (row.text.toUpperCase(), r.reduced (14, 0).withTrimmedTop (8), juce::Justification::centredLeft);
                continue;
            }

            if ((int) i == selected)
            {
                g.setColour (colours::raised2);
                g.fillRoundedRectangle (r.reduced (6, 2).toFloat(), 6.0f);
            }

            auto text = r.reduced (14, 0);
            g.setColour (row.dot);
            g.fillRoundedRectangle (text.removeFromLeft (8).withSizeKeepingCentre (7, 7).toFloat(), 2.0f);
            text.removeFromLeft (10);
            g.setColour (colours::text);
            g.setFont (fonts::ui (12.0f, fonts::Weight::medium));
            g.drawText (row.text, text.removeFromLeft (r.getWidth() / 2 - 8), juce::Justification::centredLeft, true);
            g.setColour (colours::faint);
            g.setFont (fonts::ui (10.5f));
            g.drawText (row.sub, text.withTrimmedLeft (6), juce::Justification::centredRight, true);
        }
    }

    int rowAt (int y) const { auto i = y / rowHeight; return juce::isPositiveAndBelow (i, (int) rows.size()) && ! rows[(size_t) i].header ? i : -1; }

    void mouseDown (const juce::MouseEvent& e) override { selected = rowAt (e.y); repaint(); }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (auto i = rowAt (e.y); i >= 0 && owner.onAdd)
            owner.onAdd (rows[(size_t) i].key);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (selected < 0 || e.getDistanceFromDragStart() < 6)
            return;

        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! container->isDragAndDropActive())
            {
                if (owner.onDragStarted)
                    owner.onDragStarted();

                container->startDragging ("effect:" + rows[(size_t) selected].key, this);
            }
    }

    static constexpr int rowHeight = 30;
    SidePanel& owner;
    std::vector<Row> rows;
    int selected = -1;
};

SidePanel::SidePanel()
{
    list = std::make_unique<EffectList> (*this);
    addAndMakeVisible (search);
    search.setTextToShowWhenEmpty ("Search " + juce::String ((int) effects::catalogue().size()) + " effects", colours::faint);
    search.setFont (fonts::ui (12.0f));
    search.onTextChange = [this] { list->rebuild (search.getText().trim()); };
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (list.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
}

SidePanel::~SidePanel()
{
    viewport.setViewedComponent (nullptr, false);
}

void SidePanel::resized()
{
    auto r = getLocalBounds().withTrimmedTop (35);
    search.setBounds (r.removeFromTop (40).reduced (10, 7));
    viewport.setBounds (r);
    list->setSize (r.getWidth() - 8, list->getHeight());
    search.setVisible (current == 0);
    viewport.setVisible (current == 0);

    for (auto& [tab, comp] : tabContent)
        if (comp != nullptr)
        {
            comp->setBounds (getLocalBounds().withTrimmedTop (35).withTrimmedLeft (1));
            comp->setVisible (tab == current);
        }
}

void SidePanel::setTabContent (int tab, juce::Component* c)
{
    if (auto it = tabContent.find (tab); it != tabContent.end() && it->second != nullptr)
        removeChildComponent (it->second.getComponent());

    tabContent[tab] = c;

    if (c != nullptr)
        addChildComponent (c);

    resized();
    repaint();
}

juce::Rectangle<int> SidePanel::tabBounds (int index) const
{
    auto w = getWidth() / tabs.size();
    return { index * w, 0, w, 34 };
}

void SidePanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::line);
    g.drawVerticalLine (0, 0.0f, (float) getHeight());
    g.drawHorizontalLine (34, 0.0f, (float) getWidth());

    for (int i = 0; i < tabs.size(); ++i)
    {
        auto r = tabBounds (i);
        g.setColour (i == current ? colours::text : colours::dim);
        g.setFont (fonts::ui (11.0f, fonts::Weight::semibold));
        g.drawText (tabs[i], r, juce::Justification::centred);

        if (i == current)
        {
            g.setColour (colours::accent);
            g.fillRect (r.getX() + 8, r.getBottom() - 2, r.getWidth() - 16, 2);
        }
    }

    if (current == 0 || (tabContent.count (current) > 0 && tabContent[current] != nullptr))
        return; // the effects list and filled tabs draw themselves

    static const char* titles[] = { "Effects library", "Your plugins", "Drum styles", "Song files" };
    static const char* lines[] = { "",
                                   "Your VST3 and Audio Unit plugins will be scanned and listed here in the next milestone.",
                                   "Ready-made beats (rock, pop, funk, hip-hop and more) you drag onto a drum track.",
                                   "Audio files in this song. Drag them onto a track." };

    auto body = getLocalBounds().withTrimmedTop (35).reduced (20, 0);
    auto block = body.withSizeKeepingCentre (body.getWidth(), 120).translated (0, -40);

    // The logo's waveform bars as a quiet empty-state mark
    auto bars = block.removeFromTop (34).withSizeKeepingCentre (44, 30);
    const float heights[] = { 0.35f, 0.65f, 1.0f, 0.65f, 0.35f };

    for (int i = 0; i < 5; ++i)
    {
        auto h = bars.getHeight() * heights[i];
        g.setColour (colours::line2);
        g.fillRoundedRectangle ((float) bars.getX() + i * 9.0f, bars.getCentreY() - h / 2, 5.0f, h, 2.5f);
    }

    block.removeFromTop (12);
    g.setColour (colours::text);
    g.setFont (fonts::ui (13.0f, fonts::Weight::semibold));
    g.drawText (titles[current], block.removeFromTop (20), juce::Justification::centred);
    g.setColour (colours::dim);
    g.setFont (fonts::ui (11.5f));
    g.drawFittedText (lines[current], block.removeFromTop (54), juce::Justification::centredTop, 4, 1.0f);
}

void SidePanel::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < tabs.size(); ++i)
        if (tabBounds (i).contains (e.getPosition()))
            current = i;

    resized();
    repaint();
}
}
