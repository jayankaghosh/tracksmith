#include "EffectsRack.h"

namespace ts
{
namespace
{
    juce::Colour categoryColour (const juce::String& category)
    {
        auto i = effects::categories().indexOf (category);
        return i < 0 ? colours::dim : colours::trackColour (i);
    }
}

EffectsRack::EffectsRack (Session& s, Selection& sel) : session (s), selection (sel)
{
    selection.addChangeListener (this);
    addAndMakeVisible (masterButton);
    addChildComponent (openPluginButton);
    openPluginButton.setWantsKeyboardFocus (false);
    openPluginButton.onClick = [this] { if (open != nullptr && onOpenPlugin) onOpenPlugin (*open); };
    masterButton.setClickingTogglesState (true);
    masterButton.setWantsKeyboardFocus (false);
    masterButton.setTooltip ("Show the master chain (effects on the whole mix)");
    masterButton.onClick = [this] { showMaster = masterButton.getToggleState(); rebuild(); };
    rebuild();
    startTimerHz (4);
}

EffectsRack::~EffectsRack()
{
    selection.removeChangeListener (this);
}

te::Plugin* addToChosenChain (Session& session, Selection& selection, Session::ChainRef fallback,
                              const std::function<te::Plugin* (Session::ChainRef)>& add)
{
    auto tracks = selection.selectedTracks();
    auto onTrack = ! fallback.isSection() && fallback.track >= 0 && tracks.contains (fallback.track);

    // Several tracks, or an area dragged across tracks: every one of them gets it, as one undo step.
    if (onTrack && (tracks.size() > 1 || (selection.hasRange() && ! selection.hasClip())))
    {
        te::Plugin* first = nullptr;
        auto keep = [&] (te::Plugin* p) { if (first == nullptr) first = p; return p != nullptr; };

        session.beginGesture ("Effect on several tracks");

        for (auto t : tracks)
        {
            if (! selection.hasRange())
            {
                keep (add (t));
                continue;
            }

            juce::Array<te::Clip*> hit;
            if (auto* track = session.track (t))
                for (auto* c : track->getClips())
                    if (c->getPosition().time.overlaps (selection.selectedRange()))
                        hit.add (c);

            for (auto* c : hit)
                session.addToSection (*c, selection.selectedRange(), [&] (Session::ChainRef r) { return keep (add (r)); });
        }

        session.endGesture();
        return first;
    }

    if (selection.hasRange())
    {
        if (auto* clip = te::findClipForID (session.edit(), selection.selectedClip()))
        {
            te::Plugin* added = nullptr;

            if (auto* section = session.addToSection (*clip, selection.selectedRange(),
                                                      [&] (Session::ChainRef c) { added = add (c); return added != nullptr; }))
                selection.selectClip (section->itemID, selection.selectedTrack());

            return added;
        }
    }

    return add (fallback);
}

Session::ChainRef EffectsRack::target() const
{
    if (showMaster || ! selection.hasTrack())
        return -1;

    // A part being chosen, or a recording with effects of its own, shows that recording's chain.
    if (selection.hasClip())
        if (auto part = Session::ChainRef::section (selection.selectedClip()); selection.hasRange() || ! session.effectsOn (part).isEmpty())
            return part;

    return selection.selectedTrack();
}

void EffectsRack::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (selection.hasTrack())
    {
        showMaster = false;
        masterButton.setToggleState (false, juce::dontSendNotification);
    }

    rebuild();
}

void EffectsRack::timerCallback()
{
    // Pick up changes made elsewhere (undo, the browser, presets).
    auto ref = target();
    juce::String signature = juce::String (ref.track) + ref.clip.toString() + (selection.hasRange() ? "r" : "");

    for (auto* p : session.effectsOn (ref))
        signature << "|" << p->itemID.toString() << (session.isEffectBypassed (*p) ? "0" : "1")
                  << (dynamic_cast<Effect*> (p) != nullptr ? dynamic_cast<Effect*> (p)->presetName() : juce::String());

    if (signature != lastSignature)
        rebuild();
}

void EffectsRack::rebuild()
{
    chain = session.effectsOn (target());
    held.clear();

    for (auto* p : chain)
        held.add (p);

    auto ref = target();
    juce::String signature = juce::String (ref.track) + ref.clip.toString() + (selection.hasRange() ? "r" : "");

    for (auto* p : chain)
        signature << "|" << p->itemID.toString() << (session.isEffectBypassed (*p) ? "0" : "1")
                  << (dynamic_cast<Effect*> (p) != nullptr ? dynamic_cast<Effect*> (p)->presetName() : juce::String());

    lastSignature = signature;

    // Keep the open effect if it's still in this chain, otherwise show the first one.
    if (open == nullptr || ! chain.contains (open))
        openPanel (chain.isEmpty() ? nullptr : chain.getFirst());

    resized();
    repaint();
}

void EffectsRack::openPanel (te::Plugin* p)
{
    open = p;
    panel = nullptr;
    openPluginButton.setVisible (dynamic_cast<te::ExternalPlugin*> (p) != nullptr && ! Session::isPluginMissing (*p));

    if (p != nullptr && dynamic_cast<Effect*> (p) != nullptr)
    {
        panel = std::make_unique<EffectPanel> (session, *p);
        addAndMakeVisible (*panel);
    }

    resized();
    repaint();
}

bool EffectsRack::refuseWhileRecording()
{
    if (! session.isRecording())
        return false;

    if (onMessage)
        onMessage ("Effects can't be added, removed or moved while recording.");

    return true;
}

juce::Rectangle<int> EffectsRack::cardBounds (int index) const
{
    return { cardsArea.getX() + index * (cardWidth + 8), cardsArea.getY(), cardWidth, cardHeight };
}

int EffectsRack::gapAt (int x) const
{
    return juce::jlimit (0, chain.size(), juce::roundToInt ((float) (x - cardsArea.getX() + 4) / (float) (cardWidth + 8)));
}

bool EffectsRack::isOutside (juce::Point<int> p) const
{
    return ! cardsArea.withRight (juce::jmax (cardsArea.getRight(), addCard.getRight())).expanded (24, 30).contains (p);
}

void EffectsRack::paintGap (juce::Graphics& g, int gap) const
{
    // A glowing accent bar where the effect will land.
    auto x = (float) (cardsArea.getX() + gap * (cardWidth + 8)) - 4.0f;
    auto bar = juce::Rectangle<float> (x - 1.5f, (float) cardsArea.getY() - 4.0f, 3.0f, (float) cardHeight + 8.0f);
    g.setColour (colours::accent.withAlpha (0.25f));
    g.fillRoundedRectangle (bar.expanded (3.0f, 0.0f), 3.0f);
    g.setColour (colours::accent);
    g.fillRoundedRectangle (bar, 1.5f);
}

int EffectsRack::cardAt (juce::Point<int> p) const
{
    for (int i = 0; i < chain.size(); ++i)
        if (cardBounds (i).contains (p))
            return i;

    return -1;
}

void EffectsRack::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);

    // Title: whose chain this is
    auto title = getLocalBounds().reduced (12, 0).removeFromTop (28);
    auto ref = target();
    auto* t = session.track (ref.track);
    auto* part = ref.isSection() ? te::findClipForID (session.edit(), ref.clip) : nullptr;
    g.setColour (selection.hasRange() || part != nullptr ? colours::accent : colours::faint);
    g.setFont (fonts::caps());
    g.drawText (selection.hasRange() ? juce::String ("SELECTED PART: EFFECTS YOU ADD GO ON IT ONLY")
                : part != nullptr     ? "EFFECTS ON THIS PART OF " + part->getName().toUpperCase()
                : ref.track < 0       ? juce::String ("MASTER  EFFECTS")
                                      : (t != nullptr ? t->getName().toUpperCase() : juce::String()) + "  EFFECTS",
                title, juce::Justification::centredLeft);

    if (! chain.isEmpty() && ! selection.hasRange())
    {
        g.setColour (colours::faint);
        g.setFont (fonts::ui (10.5f));
        g.drawText ("Drag to reorder, drag off to remove, drop new effects between cards",
                    title.withTrimmedRight (masterButton.getWidth() + 12), juce::Justification::centredRight, true);
    }

    for (int i = 0; i < chain.size(); ++i)
    {
        auto* p = chain[i];
        if (draggingCard && i == dragFrom)
            continue;   // drawn under the pointer below

        auto r = cardBounds (i).toFloat();
        auto* fx = dynamic_cast<Effect*> (p);
        auto colour = fx != nullptr ? categoryColour (fx->info().category) : colours::dim;
        auto selected = p == open;
        auto on = ! session.isEffectBypassed (*p);

        g.setColour (selected ? colours::raised2 : colours::raised);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (selected ? colours::accent : colours::line);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, selected ? 1.5f : 1.0f);
        g.setColour (on ? colour : colours::faint);
        g.fillRoundedRectangle (r.withWidth (3.0f).reduced (0, 6), 1.5f);

        auto text = r.toNearestInt().reduced (12, 6).withTrimmedRight (40);
        g.setColour (on ? colours::text : colours::faint);
        g.setFont (fonts::ui (12.0f, fonts::Weight::semibold));
        g.drawText (p->getName(), text.removeFromTop (18), juce::Justification::centredLeft, true);
        g.setColour (colours::dim);
        g.setFont (fonts::ui (10.5f));
        auto* ext = dynamic_cast<te::ExternalPlugin*> (p);
        auto missing = ext != nullptr && Session::isPluginMissing (*p);
        auto subtitle = fx != nullptr ? (fx->presetName().isNotEmpty() ? fx->presetName() : juce::String ("Custom"))
                      : missing ? juce::String ("Not installed")
                      : ext != nullptr ? ext->desc.manufacturerName + (ext->desc.pluginFormatName.containsIgnoreCase ("AudioUnit") ? "  AU" : "  " + ext->desc.pluginFormatName)
                      : juce::String();
        g.setColour (missing ? colours::meterHi : colours::dim);
        g.drawText (subtitle, text, juce::Justification::centredLeft, true);

        // Power (bypass) and remove buttons drawn on the card
        auto power = r.toNearestInt().removeFromRight (36).removeFromTop (cardHeight / 2).withSizeKeepingCentre (16, 16).toFloat();
        g.setColour (on ? colours::accent : colours::faint);
        g.drawEllipse (power.reduced (2.0f), 1.6f);
        g.fillRect (power.getCentreX() - 0.8f, power.getY(), 1.6f, power.getHeight() * 0.5f);

        auto cross = r.toNearestInt().removeFromRight (36).removeFromBottom (cardHeight / 2).withSizeKeepingCentre (12, 12).toFloat();
        g.setColour (colours::faint);
        g.drawLine (cross.getX(), cross.getY(), cross.getRight(), cross.getBottom(), 1.5f);
        g.drawLine (cross.getRight(), cross.getY(), cross.getX(), cross.getBottom(), 1.5f);
    }

    if (draggingCard && ! dragOutside && dragTo >= 0)
        paintGap (g, dragTo);

    if (dropGap >= 0)
        paintGap (g, dropGap);

    // "+ Add effect" card
    g.setColour (colours::line2);
    g.drawRoundedRectangle (addCard.toFloat().reduced (0.5f), 6.0f, 1.0f);
    g.setColour (colours::dim);
    g.setFont (fonts::ui (12.0f, fonts::Weight::semibold));
    g.drawText ("+  Add effect", addCard, juce::Justification::centred);

    // The card being dragged follows the pointer; pulled off the rack it turns red: release to remove.
    if (draggingCard && juce::isPositiveAndBelow (dragFrom, chain.size()))
    {
        auto r = juce::Rectangle<float> ((float) cardWidth, (float) cardHeight).withPosition ((dragPos - grabOffset).toFloat());
        juce::DropShadow (juce::Colours::black.withAlpha (0.5f), 14, { 0, 4 }).drawForRectangle (g, r.toNearestInt());
        g.setColour ((dragOutside ? colours::record.withAlpha (0.22f) : colours::raised2).withMultipliedAlpha (0.97f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (dragOutside ? colours::record : colours::accent);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.5f);
        g.setColour (colours::text);
        g.setFont (fonts::ui (12.0f, fonts::Weight::semibold));
        g.drawText (chain[dragFrom]->getName(), r.toNearestInt().reduced (12, 6).removeFromTop (18), juce::Justification::centredLeft, true);
        g.setColour (dragOutside ? colours::record.brighter (0.3f) : colours::dim);
        g.setFont (fonts::ui (10.5f, dragOutside ? fonts::Weight::semibold : fonts::Weight::regular));
        g.drawText (dragOutside ? "Release to remove" : "Drop between effects to move", r.toNearestInt().reduced (12, 6).withTrimmedTop (18),
                    juce::Justification::centredLeft, true);
    }

    if (chain.isEmpty())
    {
        g.setColour (colours::faint);
        g.setFont (fonts::ui (12.0f));
        auto ref = target();
        g.drawText (selection.hasRange() ? "Drag an effect here, or double-click one in the library, to put it on just the selected part."
                    : ref.track < 0 && ! ref.isSection() ? "No effects on the master yet."
                    : "No effects on this track yet. Drag one here from the Effects library on the right, or click Add effect.",
                    getLocalBounds().withTrimmedTop (cardsArea.getBottom() + 10).withHeight (30), juce::Justification::centred);
    }
}

void EffectsRack::resized()
{
    auto r = getLocalBounds().reduced (12, 0);
    auto top = r.removeFromTop (28);
    masterButton.setBounds (top.removeFromRight (70).withSizeKeepingCentre (70, 22));

    cardsArea = r.removeFromTop (cardHeight);
    addCard = cardBounds (chain.size()).withWidth (120);
    r.removeFromTop (8);

    if (panel != nullptr)
        panel->setBounds (r.withTrimmedBottom (6));

    openPluginButton.setBounds (r.removeFromTop (30).removeFromLeft (170));
}

void EffectsRack::mouseDown (const juce::MouseEvent& e)
{
    dragFrom = dragTo = -1;

    if (addCard.contains (e.getPosition()))
    {
        showAddMenu();
        return;
    }

    auto i = cardAt (e.getPosition());

    if (i < 0)
        return;

    auto* p = chain[i];
    auto local = e.getPosition() - cardBounds (i).getPosition();

    if (local.x > cardWidth - 36)
    {
        if (refuseWhileRecording())
            return;

        if (local.y < cardHeight / 2)
            session.setEffectBypassed (*p, ! session.isEffectBypassed (*p));
        else
            session.removeEffect (*p);

        rebuild();
        return;
    }

    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.addSectionHeader (p->getName());
        m.addItem (! session.isEffectBypassed (*p) ? "Bypass" : "Turn on", ! session.isRecording(), false,
                   [this, p] { session.setEffectBypassed (*p, ! session.isEffectBypassed (*p)); rebuild(); });
        m.addSeparator();
        m.addItem ("Delete effect", ! session.isRecording(), false, [this, p] { session.removeEffect (*p); rebuild(); });
        m.showMenuAsync ({});
        return;
    }

    openPanel (p);
    dragFrom = i;
}

void EffectsRack::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (auto i = cardAt (e.getPosition()); i >= 0 && dynamic_cast<te::ExternalPlugin*> (chain[i]) != nullptr && onOpenPlugin)
        onOpenPlugin (*chain[i]);
}

void EffectsRack::mouseDrag (const juce::MouseEvent& e)
{
    if (dragFrom < 0 || (! draggingCard && e.getDistanceFromDragStart() < 6))
        return;

    if (! draggingCard)
    {
        draggingCard = true;
        grabOffset = e.getMouseDownPosition() - cardBounds (dragFrom).getPosition();
    }

    dragPos = e.getPosition();
    dragOutside = isOutside (dragPos);
    dragTo = dragOutside ? -1 : gapAt (dragPos.x - grabOffset.x + cardWidth / 2);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    repaint();
}

void EffectsRack::mouseUp (const juce::MouseEvent&)
{
    if (draggingCard && juce::isPositiveAndBelow (dragFrom, chain.size()) && ! refuseWhileRecording())
    {
        auto* p = chain[dragFrom];

        if (dragOutside)
        {
            auto name = p->getName();

            if (p == open)
                openPanel (nullptr);

            session.removeEffect (*p);

            if (onMessage)
                onMessage ("Removed " + name + ". Cmd+Z brings it back.");
        }
        else if (dragTo >= 0)
        {
            // A gap after the card's own place means one less once it has moved out of the way.
            auto position = dragTo > dragFrom ? dragTo - 1 : dragTo;

            if (position != dragFrom)
                session.moveEffect (*p, position);
        }
    }

    draggingCard = dragOutside = false;
    dragFrom = dragTo = -1;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    rebuild();
}

bool EffectsRack::isInterestedInDragSource (const SourceDetails& d)
{
    return d.description.toString().startsWith ("effect:");
}

void EffectsRack::itemDragEnter (const SourceDetails& d)  { itemDragMove (d); }

void EffectsRack::itemDragMove (const SourceDetails& d)
{
    auto gap = gapAt (d.localPosition.x);

    if (gap != dropGap)
    {
        dropGap = gap;
        repaint();
    }
}

void EffectsRack::itemDragExit (const SourceDetails&)
{
    dropGap = -1;
    repaint();
}

void EffectsRack::itemDropped (const SourceDetails& d)
{
    auto gap = dropGap >= 0 ? dropGap : chain.size();
    dropGap = -1;
    auto key = d.description.toString().fromFirstOccurrenceOf ("effect:", false, false);

    if (refuseWhileRecording())
    {
        repaint();
        return;
    }

    auto ref = target();

    if (key.startsWith ("chain:"))
    {
        addToChosenChain (session, selection, ref, [this, name = key.fromFirstOccurrenceOf ("chain:", false, false)] (Session::ChainRef c)
                          { return session.applyChain (c, name) ? session.effectsOn (c).getLast() : nullptr; });
        rebuild();
        return;
    }

    if (key.startsWith ("plugin:"))
    {
        auto desc = findPlugin ? findPlugin (key.fromFirstOccurrenceOf ("plugin:", false, false)) : nullptr;
        auto* p = desc != nullptr ? addToChosenChain (session, selection, ref, [&] (Session::ChainRef c) { return session.addPlugin (c, *desc, gap); })
                                  : nullptr;

        if (p != nullptr)
        {
            rebuild();
            openPanel (p);
            if (onOpenPlugin) onOpenPlugin (*p);
        }
        else if (onMessage)
        {
            onMessage (desc == nullptr ? juce::String ("That plugin is no longer installed.") : session.whyCantAddEffect (target()));
        }

        repaint();
        return;
    }

    if (auto* p = addToChosenChain (session, selection, ref, [&] (Session::ChainRef c) { return session.addEffect (c, key, gap); }))
    {
        rebuild();
        openPanel (p);
    }
    else if (onMessage)
    {
        onMessage (session.whyCantAddEffect (ref));
    }

    repaint();
}

void EffectsRack::showAddMenu()
{
    if (refuseWhileRecording())
        return;

    juce::PopupMenu menu;
    auto chainTarget = target();

    if (! effects::chains().empty())
    {
        juce::PopupMenu chains;

        for (auto& c : effects::chains())
            chains.addItem (c.name, [this, chainTarget, name = c.name]
            {
                addToChosenChain (session, selection, chainTarget, [this, name] (Session::ChainRef t)
                                  { return session.applyChain (t, name) ? session.effectsOn (t).getLast() : nullptr; });
                rebuild();
            });

        menu.addSubMenu ("Chains", chains);
        menu.addSeparator();
    }

    for (auto& category : effects::categories())
    {
        juce::PopupMenu sub;

        for (auto& info : effects::catalogue())
        {
            if (info.category != category)
                continue;

            juce::PopupMenu presets;
            auto id = info.id;
            presets.addItem ("Default", [this, chainTarget, id]
            {
                if (auto* p = addToChosenChain (session, selection, chainTarget, [&] (Session::ChainRef t) { return session.addEffect (t, id); }))
                    { rebuild(); openPanel (p); }
                else if (onMessage) onMessage (session.whyCantAddEffect (chainTarget));
            });
            presets.addSeparator();

            for (auto& preset : info.presets)
                presets.addItem (preset.name, [this, chainTarget, id, name = preset.name]
                {
                    if (auto* p = addToChosenChain (session, selection, chainTarget, [&] (Session::ChainRef t) { return session.addEffect (t, id); }))
                        { session.applyPreset (*p, name); rebuild(); openPanel (p); }
                    else if (onMessage) onMessage (session.whyCantAddEffect (chainTarget));
                });

            sub.addSubMenu (info.name, presets);
        }

        menu.addSubMenu (category, sub);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (addCard)).withMinimumWidth (200));
}
}
