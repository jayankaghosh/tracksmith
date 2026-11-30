#include "EffectsSheet.h"
#include "MobileLook.h"
#include "effects/Effect.h"

namespace ts::ios
{
/** One effect: its name, a bypass switch and a remove button; open, a slider (or choice) per control. */
class EffectsSheet::Card : public juce::Component
{
public:
    Card (EffectsSheet& o, te::Plugin& p, bool open) : owner (o), plugin (&p), isOpen (open)
    {
        addAndMakeVisible (power);
        power.setToggleState (! owner.session.isEffectBypassed (p), juce::dontSendNotification);
        power.onClick = [this] { owner.session.setEffectBypassed (*plugin, ! power.getToggleState()); };

        addAndMakeVisible (remove);
        MobileLook::setKind (remove, "ghost");
        remove.onClick = [this]
        {
            auto& s = owner.session;
            auto* self = &owner;
            juce::MessageManager::callAsync ([self, &s, p = plugin]
            {
                if (p != nullptr && s.removeEffect (*p))
                    self->rebuild();
            });
        };

        auto* effect = dynamic_cast<Effect*> (&p);

        if (! isOpen || effect == nullptr)
            return;

        for (auto& spec : effect->info().params)
        {
            auto param = p.getAutomatableParameterByID (spec.id);

            if (param == nullptr)
                continue;

            auto* label = labels.add (new juce::Label ({}, spec.name));
            label->setFont (type::ui (14.0f, type::Weight::medium));
            label->setColour (juce::Label::textColourId, colours::dim);
            addAndMakeVisible (label);

            auto* value = values.add (new juce::Label());
            value->setFont (type::mono (13.0f));
            value->setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (value);

            auto* slider = sliders.add (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox));
            auto range = spec.range();
            slider->setNormalisableRange ({ range.start, range.end, range.interval, range.skew });
            slider->setValue (param->getCurrentValue(), juce::dontSendNotification);
            value->setText (param->valueToString (param->getCurrentValue()), juce::dontSendNotification);
            slider->onValueChange = [param, slider, value]
            {
                param->setParameter ((float) slider->getValue(), juce::sendNotification);
                value->setText (param->valueToString (param->getCurrentValue()), juce::dontSendNotification);
            };
            addAndMakeVisible (slider);
        }

        if (! effect->info().presets.empty())
        {
            addAndMakeVisible (presets);
            presets.setButtonText (effect->presetName().isNotEmpty() ? "Preset: " + effect->presetName() : juce::String ("Presets"));
            presets.onClick = [this, effect]
            {
                juce::PopupMenu m;
                int id = 1;

                for (auto& preset : effect->info().presets)
                    m.addItem (id++, preset.name, true, preset.name == effect->presetName());

                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (presets), [this, effect] (int chosen)
                {
                    if (chosen > 0 && owner.session.applyPreset (*plugin, effect->info().presets[(size_t) chosen - 1].name))
                        owner.rebuild();
                });
            };
        }
    }

    int preferredHeight() const
    {
        return touch::row + (isOpen ? (int) sliders.size() * 66 + (presets.isVisible() ? 56 : 0) + 8 : 0);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.0f, 4.0f);
        g.setColour (colours::raised);
        g.fillRoundedRectangle (r, 14.0f);
        g.setColour (isOpen ? colours::accent.withAlpha (0.6f) : colours::line);
        g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);

        g.setColour (colours::text.withAlpha (power.getToggleState() ? 1.0f : 0.45f));
        g.setFont (type::ui (17.0f, type::Weight::semibold));
        g.drawText (plugin != nullptr ? plugin->getName() : juce::String(), getLocalBounds().removeFromTop (touch::row).reduced (touch::gutter, 0).withTrimmedRight (120),
                    juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (touch::gutter, 4);
        auto top = r.removeFromTop (touch::row - 8);
        remove.setButtonText (juce::String::fromUTF8 ("\xc3\x97"));
        remove.setBounds (top.removeFromRight (touch::minimum).withSizeKeepingCentre (touch::minimum, touch::minimum));
        power.setBounds (top.removeFromRight (60));

        for (int i = 0; i < sliders.size(); ++i)
        {
            auto row = r.removeFromTop (66);
            auto head = row.removeFromTop (24);
            values[i]->setBounds (head.removeFromRight (110));
            labels[i]->setBounds (head);
            sliders[i]->setBounds (row.removeFromTop (40));
        }

        if (presets.isVisible())
            presets.setBounds (r.removeFromTop (48).withTrimmedTop (4));
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        // Tapping the card's title opens or closes its controls.
        if (e.mouseWasClicked() && e.y < touch::row && plugin != nullptr)
        {
            auto id = plugin->itemID.toString();
            owner.expanded = owner.expanded == id ? juce::String() : id;
            auto* self = &owner;
            juce::MessageManager::callAsync ([self] { self->rebuild(); });
        }
    }

private:
    EffectsSheet& owner;
    te::Plugin::Ptr plugin;
    bool isOpen;
    juce::ToggleButton power;
    juce::TextButton remove, presets;
    juce::OwnedArray<juce::Label> labels, values;
    juce::OwnedArray<juce::Slider> sliders;
};

//==============================================================================
EffectsSheet::EffectsSheet (Session& s, int t, const juce::String& ti, const juce::String& sub)
    : session (s), track (t), title (ti), subtitle (sub)
{
    for (auto* b : { &done, &add, &chains })
        addAndMakeVisible (b);

    MobileLook::setKind (done, "ghost");
    MobileLook::setKind (add, "primary");
    done.onClick = [this] { if (onClose) onClose(); };
    add.onClick = [this] { addEffectMenu(); };
    chains.onClick = [this] { chainMenu(); };

    view.setViewedComponent (&list, false);
    view.setScrollBarsShown (true, false);
    view.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);
    addAndMakeVisible (view);
    rebuild();
}

EffectsSheet::~EffectsSheet() = default;

void EffectsSheet::rebuild()
{
    cards.clear();

    for (auto* p : session.effectsOn (track))
    {
        auto* card = cards.add (new Card (*this, *p, p->itemID.toString() == expanded));
        list.addAndMakeVisible (card);
    }

    resized();
    repaint();
}

void EffectsSheet::addEffectMenu()
{
    if (session.isRecording())
        return;

    juce::PopupMenu menu;
    auto& all = effects::catalogue();

    for (auto& category : effects::categories())
    {
        juce::PopupMenu sub;

        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].category == category)
                sub.addItem ((int) i + 1, all[i].name);

        menu.addSubMenu (category, sub);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (add), [this] (int chosen)
    {
        if (chosen <= 0)
            return;

        auto& info = effects::catalogue()[(size_t) chosen - 1];

        if (auto* p = session.addEffect (track, info.id))
            expanded = p->itemID.toString();
        else
            juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions().withTitle ("Couldn't add " + info.name)
                                                   .withMessage (session.whyCantAddEffect (track)).withButton ("OK", 0), nullptr);

        rebuild();
    });
}

void EffectsSheet::chainMenu()
{
    if (session.isRecording())
        return;

    juce::PopupMenu menu;
    auto& all = effects::chains();

    for (size_t i = 0; i < all.size(); ++i)
        menu.addItem ((int) i + 1, all[i].name);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (chains), [this] (int chosen)
    {
        if (chosen > 0 && session.applyChain (track, effects::chains()[(size_t) chosen - 1].name))
            rebuild();
    });
}

void EffectsSheet::paint (juce::Graphics& g)
{
    g.fillAll (colours::base);
    auto r = getLocalBounds().reduced (touch::gutter, 0);
    r.removeFromTop (getProperties()["safeTop"]);
    auto head = r.removeFromTop (touch::row);
    g.setColour (colours::text);
    g.setFont (type::ui (22.0f, type::Weight::bold));
    g.drawText (title, head.withTrimmedRight (90), juce::Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (type::ui (14.0f));
    g.drawFittedText (subtitle, r.removeFromTop (40), juce::Justification::topLeft, 2, 1.0f);

    if (cards.isEmpty())
    {
        g.setFont (type::ui (16.0f, type::Weight::medium));
        g.drawFittedText ("No effects yet. Add one, or start from a ready chain such as Vocal.",
                          view.getBounds().withHeight (120), juce::Justification::centred, 3);
    }
}

void EffectsSheet::resized()
{
    auto safeTop = (int) getProperties()["safeTop"], safeBottom = (int) getProperties()["safeBottom"];
    auto r = getLocalBounds().reduced (touch::gutter, 0).withTrimmedTop (safeTop).withTrimmedBottom (safeBottom);
    done.setBounds (r.removeFromTop (touch::row).removeFromRight (84).withSizeKeepingCentre (84, touch::minimum));
    r.removeFromTop (40);
    auto bottom = r.removeFromBottom (touch::row + 8).withTrimmedTop (8);
    add.setBounds (bottom.removeFromLeft (bottom.getWidth() / 2 - 4));
    chains.setBounds (bottom.withTrimmedLeft (8));
    view.setBounds (r);

    int y = 0;
    for (auto* c : cards)
    {
        c->setBounds (0, y, r.getWidth(), c->preferredHeight());
        y += c->getHeight();
    }

    list.setSize (r.getWidth(), y);
}
}
