#include "App.h"

namespace ts::mobile
{
using namespace colours;
using fonts::Weight;

namespace
{
    juce::String chainSummary (const Chain& chain)
    {
        juce::StringArray names;

        for (auto& step : chain)
            if (auto* info = effects::find (step.effectId); info != nullptr && ! step.bypassed)
                names.add (info->name);

        return names.isEmpty() ? juce::String ("No effects") : names.joinIntoString (", ");
    }

    /** Text that wraps, for notes in a panel. */
    struct Note : juce::Component
    {
        explicit Note (juce::String t, juce::Colour c = colours::dim) : text (t), colour (c) {}
        void paint (juce::Graphics& g) override
        {
            g.setColour (colour);
            g.setFont (fonts::ui (13.5f));
            g.drawFittedText (text, getLocalBounds().reduced (6, 0), juce::Justification::centredLeft, 4);
        }
        juce::String text;
        juce::Colour colour;
    };

    /** The mic's level, live. */
    struct MicMeter : juce::Component, private juce::Timer
    {
        explicit MicMeter (AudioEngine& e) : engine (e) { addAndMakeVisible (meter); startTimerHz (30); }
        void timerCallback() override { meter.push (engine.takeInputPeak()); }
        void resized() override { meter.setBounds (getLocalBounds().withSizeKeepingCentre (getWidth() - 12, 10)); }
        AudioEngine& engine;
        LevelMeter meter;
    };

    //==============================================================================
    /** One take: its name (tap to rename), on/off, level, effects, matching and deleting. */
    class TakeRow : public juce::Component
    {
    public:
        TakeRow (Host& h, int i, std::function<void()> changed) : host (h), index (i), onStructureChanged (std::move (changed))
        {
            auto& t = track();
            on.setButtonText (t.name);
            on.setToggleState (t.on, juce::dontSendNotification);
            on.onClick = [this]
            {
                track().on = on.getToggleState();
                host.engine().setTrack (index, track().on, track().volumeDb);
                host.songChanged (false);
            };

            level.onChange = [this] (double v)
            {
                track().volumeDb = (float) v;
                host.engine().setTrack (index, track().on, track().volumeDb);
            };
            level.slider.onDragEnd = [this] { host.songChanged (false); };

            fx.onClick = [this] { host.showSheet (track().name + " effects", makeEffectsPanel (host, index)); };
            rename.onClick = [this] { askName(); };
            like.onClick = [this] { matchToRecord(); };
            remove.onClick = [this] { askDelete(); };

            for (auto* c : std::initializer_list<juce::Component*> { &on, &level, &fx, &rename, &remove })
                addAndMakeVisible (c);

            if (host.song().isKaraoke() && host.song().vocalsFile().existsAsFile())
                addAndMakeVisible (like);
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (raised);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 16.0f);
            g.setColour (dim);
            g.setFont (fonts::ui (12.5f));
            g.drawText (chainSummary (track().chain), summary, juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12, 8);
            on.setBounds (r.removeFromTop (40));
            summary = r.removeFromTop (18).reduced (2, 0);
            level.setBounds (r.removeFromTop (54));
            r.removeFromTop (6);
            auto buttons = r.removeFromTop (44);
            auto n = like.isVisible() ? 4 : 3;
            auto w = buttons.getWidth() / n;
            fx.setBounds (buttons.removeFromLeft (w).reduced (3, 0));
            if (like.isVisible())
                like.setBounds (buttons.removeFromLeft (w).reduced (3, 0));
            rename.setBounds (buttons.removeFromLeft (w).reduced (3, 0));
            remove.setBounds (buttons.reduced (3, 0));
        }

    private:
        Track& track() { return host.song().tracks[(size_t) index]; }

        void askName()
        {
            auto* w = new juce::AlertWindow ("Name this take", "Whose voice is it?", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", track().name);
            w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<TakeRow> safe (this);

            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
            {
                auto name = w->getTextEditorContents ("name").trim();

                if (result == 1 && name.isNotEmpty() && safe != nullptr)
                {
                    safe->track().name = name;
                    safe->on.setButtonText (name);
                    safe->host.songChanged (false);
                }
            }), true);
        }

        void askDelete()
        {
            auto options = juce::MessageBoxOptions::makeOptionsOkCancel (juce::MessageBoxIconType::WarningIcon, "Delete " + track().name + "?",
                                                                         "The recording is deleted from the phone.", "Delete", "Keep");
            juce::Component::SafePointer<TakeRow> safe (this);

            juce::NativeMessageBox::showForOptionsAsync (options, [safe] (int result)
            {
                if (result != 1 || safe == nullptr)
                    return;

                auto& song = safe->host.song();
                auto index = safe->index;
                auto file = song.fileOf (song.tracks[(size_t) index]);
                song.tracks.erase (song.tracks.begin() + index);
                safe->host.songChanged (true);
                file.deleteFile();
                auto changed = safe->onStructureChanged;
                changed();   // rebuilds the panel, and with it this row
            });
        }

        void matchToRecord()
        {
            auto copy = std::make_shared<Song> (host.song());
            auto chain = std::make_shared<Chain>();
            auto volume = std::make_shared<float> (0.0f);
            auto i = index;
            auto& h = host;
            auto changed = onStructureChanged;

            h.runJob ("Sound like the record", [copy, i, chain, volume] (Job& job) { return matchTake (job, *copy, i, *chain, *volume); },
                      [&h, i, chain, volume, changed] (const juce::String& error)
                      {
                          if (error.isNotEmpty())
                          {
                              h.toast (error);
                              return;
                          }

                          if (! juce::isPositiveAndBelow (i, (int) h.song().tracks.size()))
                              return;

                          auto& t = h.song().tracks[(size_t) i];
                          t.chain = *chain;
                          t.volumeDb = *volume;
                          h.engine().setTrackChain (i, t.chain);
                          h.engine().setTrack (i, t.on, t.volumeDb);
                          h.songChanged (false);
                          h.toast (t.name + " now sounds like the record: " + chainSummary (t.chain));
                          changed();
                      });
        }

        Host& host;
        int index;
        std::function<void()> onStructureChanged;
        juce::ToggleButton on;
        LevelRow level { "Level", -30.0, 12.0, (double) host.song().tracks[(size_t) index].volumeDb };
        PillButton fx { "Effects" }, like { "Like the record" }, rename { "Rename" }, remove { "Delete" };
        juce::Rectangle<int> summary;
    };

    //==============================================================================
    class VoicesPanel : public Column
    {
    public:
        explicit VoicesPanel (Host& h) : host (h)
        {
            juce::Component::SafePointer<VoicesPanel> safe (this);
            host.engine().onDevicesChanged = [safe] { if (safe != nullptr) safe->rebuildLater(); };
            build();
        }

        ~VoicesPanel() override { host.engine().onDevicesChanged = nullptr; }

    private:
        void build()
        {
            clear();
            auto& s = host.song();
            auto& e = host.engine();

            addHeading ("Your mic");
            addOwned (std::make_unique<MicMeter> (e), 24);

            auto voice = std::make_unique<LevelRow> ("Your voice", -30.0, 12.0, (double) s.voiceDb);
            voice->onChange = [this] (double v) { host.song().voiceDb = (float) v; host.engine().setVoiceDb ((float) v); };
            voice->slider.onDragEnd = [this] { host.songChanged (false); };
            addOwned (std::move (voice), 56);

            auto fx = std::make_unique<PillButton> ("Voice effects (" + juce::String ((int) s.voiceChain.size()) + ")");
            fx->onClick = [this] { host.showSheet ("Voice effects", makeEffectsPanel (host, -1)); };
            addOwned (std::move (fx), 50);
            addOwned (std::make_unique<Note> ("Effects that would delay what you hear (pitch, auto-tune) are left out while you sing "
                                              "and put back on the take."), 40);

            addHeading ("Song");

            if (s.hasBacking())
            {
                auto music = std::make_unique<LevelRow> ("Music", -60.0, 6.0, (double) s.musicDb);
                music->onChange = [this] (double v) { host.song().musicDb = (float) v; host.engine().setMusicDb ((float) v); };
                music->slider.onDragEnd = [this] { host.songChanged (false); };
                addOwned (std::move (music), 56);
            }

            if (s.isKaraoke() && s.vocalsFile().existsAsFile())
            {
                auto original = std::make_unique<LevelRow> ("Original singer (a guide while you learn it)", -60.0, 0.0, (double) s.originalDb);
                original->onChange = [this] (double v) { host.song().originalDb = (float) v; host.engine().setOriginalDb ((float) v); };
                original->slider.onDragEnd = [this] { host.songChanged (false); };
                addOwned (std::move (original), 56);
            }

            if (! s.isKaraoke())
            {
                auto click = std::make_unique<juce::ToggleButton> ("Click");
                click->setToggleState (s.click, juce::dontSendNotification);
                auto* c = click.get();
                click->onClick = [this, c]
                {
                    host.song().click = c->getToggleState();
                    host.engine().setClick (host.song().click, host.song().bpm);
                    host.songChanged (false);
                };
                addOwned (std::move (click), 44);

                auto tempo = std::make_unique<LevelRow> ("Tempo", 40.0, 220.0, s.bpm, " BPM");
                tempo->slider.setRange (40.0, 220.0, 1.0);
                tempo->onChange = [this] (double v) { host.song().bpm = v; host.engine().setClick (host.song().click, v); };
                tempo->slider.onDragEnd = [this] { host.songChanged (false); };
                addOwned (std::move (tempo), 56);

                auto music = std::make_unique<PillButton> (s.hasBacking() ? "Replace the music" : "Add music to play along with");
                music->onClick = [this] { pickMusic(); };
                addOwned (std::move (music), 50);
            }

            addHeading (s.isKaraoke() ? "Takes" : "Tracks");

            if (s.tracks.empty())
                addOwned (std::make_unique<Note> ("Nothing recorded yet. Press the red button to record a take; each one is kept, "
                                                  "never recorded over."), 44);

            for (int i = 0; i < (int) s.tracks.size(); ++i)
                addOwned (std::make_unique<TakeRow> (host, i, [this] { rebuildLater(); }), 190);

            addHeading ("Audio");
            addOwned (routePicker (false), 50);
            addOwned (routePicker (true), 50);
            addOwned (std::make_unique<Note> (e.describe() + "\nTakes are placed where you sang them, allowing for this delay."), 48);
            addOwned (std::make_unique<Note> ("Bluetooth adds a delay (often a fifth of a second), so you hear yourself late: wired or "
                                              "USB headphones are best for singing. A Bluetooth mic records at phone-call quality, "
                                              "and the earbuds switch to it too."), 62);

            layout (getWidth());
        }

        /** Where the sound goes, or which mic records: a menu of what's connected. */
        std::unique_ptr<juce::Component> routePicker (bool input)
        {
            auto& e = host.engine();
            auto list = input ? e.inputs() : e.outputs();
            auto current = input ? e.inputChoice() : e.outputChoice();
            juce::String shown = "Automatic";

            for (auto& c : list)
                if (c.name == current)
                    shown = c.label;

            auto button = std::make_unique<PillButton> ((input ? "Mic: " : "Sound out: ") + shown);
            auto* b = button.get();

            button->onClick = [this, b, input, list, current]
            {
                juce::PopupMenu menu;

                for (int i = 0; i < (int) list.size(); ++i)
                    menu.addItem (i + 1, list[(size_t) i].label, true, list[(size_t) i].name == current);

                juce::Component::SafePointer<VoicesPanel> safe (this);

                menu.showMenuAsync (juce::PopupMenu::Options().withParentComponent (getTopLevelComponent()).withTargetComponent (b)
                                                          .withMinimumWidth (b->getWidth()), [safe, input, list] (int picked)
                {
                    if (safe == nullptr || picked <= 0)
                        return;

                    auto& engine = safe->host.engine();
                    auto name = list[(size_t) picked - 1].name;
                    engine.choose (input ? engine.outputChoice() : name, input ? name : engine.inputChoice());
                    safe->rebuildLater();
                });
            };

            return button;
        }

        void rebuildLater()
        {
            juce::Component::SafePointer<VoicesPanel> safe (this);
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->build(); });
        }

        void pickMusic()
        {
            chooser = std::make_unique<juce::FileChooser> ("Music to play along with", juce::File(), "*.mp3;*.m4a;*.aac;*.wav;*.flac;*.ogg;*.opus");
            juce::Component::SafePointer<VoicesPanel> safe (this);
            auto& h = host;

            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, &h] (const juce::FileChooser& fc)
            {
                auto url = fc.getURLResult();

                if (url.isEmpty())
                    return;

                auto picked = h.song().folder.getChildFile ("picked");

                if (auto error = copyFromUrl (url, picked); error.isNotEmpty())
                {
                    h.toast (error);
                    return;
                }

                auto copy = std::make_shared<Song> (h.song());
                h.runJob ("Adding the music", [copy, picked] (Job& job) { return importBacking (job, *copy, picked); },
                          [&h, copy, safe] (const juce::String& error)
                          {
                              if (error.isNotEmpty())
                              {
                                  h.toast (error);
                                  return;
                              }

                              h.song().lengthSeconds = copy->lengthSeconds;
                              h.songChanged (true);
                              h.toast ("The music is in.");

                              if (safe != nullptr)
                                  safe->rebuildLater();
                          });
            });
        }

        Host& host;
        std::unique_ptr<juce::FileChooser> chooser;
    };

    //==============================================================================
    /** One effect in a chain: name, preset, on/off, remove, and its controls. */
    class StepCard : public juce::Component
    {
    public:
        StepCard (Host& h, int t, int s, std::function<void()> structureChanged)
            : host (h), trackIndex (t), stepIndex (s), changed (std::move (structureChanged))
        {
            auto& st = step();
            info = effects::find (st.effectId);

            power.setClickingTogglesState (true);
            power.setToggleState (! st.bypassed, juce::dontSendNotification);
            power.setButtonText (info->name);
            power.onClick = [this] { step().bypassed = ! power.getToggleState(); commitStructure(); };
            addAndMakeVisible (power);

            presets.addItem ("Custom", 1);
            for (int i = 0; i < (int) info->presets.size(); ++i)
                presets.addItem (info->presets[(size_t) i].name, i + 2);

            auto current = 1;
            for (int i = 0; i < (int) info->presets.size(); ++i)
                if (info->presets[(size_t) i].name == st.presetName)
                    current = i + 2;

            presets.setSelectedId (current, juce::dontSendNotification);
            presets.onChange = [this]
            {
                auto id = presets.getSelectedId();

                if (id >= 2)
                {
                    auto fresh = makeStep (info->id, info->presets[(size_t) id - 2].name);
                    fresh.bypassed = step().bypassed;
                    step() = fresh;
                    commitStructure();
                }
            };
            addAndMakeVisible (presets);

            remove.onClick = [this]
            {
                auto& c = chain();
                c.erase (c.begin() + stepIndex);
                commitStructure();
            };
            addAndMakeVisible (remove);

            for (int i = 0; i < (int) info->params.size(); ++i)
            {
                auto& spec = info->params[(size_t) i];

                if (! spec.choices.isEmpty())
                {
                    auto box = std::make_unique<juce::ComboBox>();
                    for (int c = 0; c < spec.choices.size(); ++c)
                        box->addItem (spec.name + ": " + spec.choices[c], c + 1);
                    box->setSelectedId (juce::roundToInt (st.values[(size_t) i]) + 1, juce::dontSendNotification);
                    auto* b = box.get();
                    box->onChange = [this, b, i] { setValue (i, (float) (b->getSelectedId() - 1)); host.songChanged (false); };
                    addAndMakeVisible (*box);
                    controls.push_back (std::move (box));
                }
                else
                {
                    auto row = std::make_unique<LevelRow> (spec.name, spec.min, spec.max, st.values[(size_t) i], spec.unit.isEmpty() ? "" : " " + spec.unit);
                    auto range = spec.range();
                    row->slider.setNormalisableRange ({ range.start, range.end, 0.0, range.skew });
                    row->slider.setValue (st.values[(size_t) i], juce::dontSendNotification);
                    row->slider.setDoubleClickReturnValue (true, spec.def);
                    row->onChange = [this, i] (double v) { setValue (i, (float) v); };
                    row->slider.onDragEnd = [this] { host.songChanged (false); };
                    addAndMakeVisible (*row);
                    controls.push_back (std::move (row));
                }
            }
        }

        int idealHeight() const
        {
            auto h = 16 + 44 + 46;

            for (auto& c : controls)
                h += dynamic_cast<juce::ComboBox*> (c.get()) != nullptr ? 50 : 56;

            return h;
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (raised);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 16.0f);
            auto category = effects::categories().indexOf (info->category);
            g.setColour (categoryColour (category));
            g.fillRoundedRectangle (getLocalBounds().toFloat().removeFromLeft (5.0f).reduced (0.0f, 14.0f), 2.5f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12, 8);
            auto head = r.removeFromTop (44);
            remove.setBounds (head.removeFromRight (44).reduced (4));
            power.setBounds (head);
            presets.setBounds (r.removeFromTop (46).reduced (0, 4));

            for (auto& c : controls)
                c->setBounds (r.removeFromTop (dynamic_cast<juce::ComboBox*> (c.get()) != nullptr ? 50 : 56).reduced (0, 3));
        }

    private:
        Chain& chain()     { return trackIndex < 0 ? host.song().voiceChain : host.song().tracks[(size_t) trackIndex].chain; }
        ChainStep& step()  { return chain()[(size_t) stepIndex]; }

        void setValue (int param, float v)
        {
            step().values[(size_t) param] = v;
            step().presetName = {};
            presets.setSelectedId (1, juce::dontSendNotification);
            host.engine().setValue (trackIndex, stepIndex, param, v);
        }

        void commitStructure()
        {
            if (trackIndex < 0)
                host.engine().setVoiceChain (chain());
            else
                host.engine().setTrackChain (trackIndex, chain());

            host.songChanged (false);
            auto c = changed;
            c();   // the panel is rebuilt, and this card with it
        }

        Host& host;
        int trackIndex, stepIndex;
        std::function<void()> changed;
        const EffectInfo* info = nullptr;
        juce::ToggleButton power;
        juce::ComboBox presets;
        IconButton remove { IconButton::Icon::close };
        std::vector<std::unique_ptr<juce::Component>> controls;
    };

    class EffectsPanel : public Column
    {
    public:
        EffectsPanel (Host& h, int t) : host (h), trackIndex (t) { build(); }

    private:
        Chain& chain() { return trackIndex < 0 ? host.song().voiceChain : host.song().tracks[(size_t) trackIndex].chain; }

        void build()
        {
            clear();

            if (trackIndex >= (int) host.song().tracks.size())
                return;

            auto buttons = std::make_unique<juce::Component>();
            auto add = std::make_unique<PillButton> ("Add effect", true);
            auto chains = std::make_unique<PillButton> ("Ready-made");
            add->onClick = [this] { showAddMenu(); };
            chains->onClick = [this] { showChainMenu(); };

            struct Pair : juce::Component
            {
                std::unique_ptr<juce::Component> a, b;
                void resized() override
                {
                    auto r = getLocalBounds();
                    a->setBounds (r.removeFromLeft (r.getWidth() / 2).withTrimmedRight (5));
                    b->setBounds (r.withTrimmedLeft (5));
                }
            };

            auto pair = std::make_unique<Pair>();
            pair->a = std::move (add);
            pair->b = std::move (chains);
            pair->addAndMakeVisible (*pair->a);
            pair->addAndMakeVisible (*pair->b);
            addOwned (std::move (pair), 50);

            if (chain().empty())
                addOwned (std::make_unique<Note> ("No effects yet. Add one, or start from a ready-made chain like Karaoke Voice."), 44);

            for (int i = 0; i < (int) chain().size(); ++i)
            {
                if (effects::find (chain()[(size_t) i].effectId) == nullptr)
                    continue;

                auto card = std::make_unique<StepCard> (host, trackIndex, i, [this] { rebuildLater(); });
                auto h = card->idealHeight();
                addOwned (std::move (card), h);
            }

            layout (getWidth());
            resized();
        }

        void rebuildLater()
        {
            juce::Component::SafePointer<EffectsPanel> safe (this);
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->build(); });
        }

        void commit()
        {
            if (trackIndex < 0)
                host.engine().setVoiceChain (chain());
            else
                host.engine().setTrackChain (trackIndex, chain());

            host.songChanged (false);
            rebuildLater();
        }

        void showAddMenu()
        {
            juce::PopupMenu menu;
            auto& all = effects::catalogue();

            for (auto& category : effects::categories())
            {
                juce::PopupMenu sub;

                for (int i = 0; i < (int) all.size(); ++i)
                    if (all[(size_t) i].category == category)
                        sub.addItem (i + 1, all[(size_t) i].name);

                menu.addSubMenu (category, sub);
            }

            juce::Component::SafePointer<EffectsPanel> safe (this);
            menu.showMenuAsync (juce::PopupMenu::Options().withParentComponent (getTopLevelComponent()), [safe] (int id)
            {
                if (safe == nullptr || id <= 0)
                    return;

                auto& info = effects::catalogue()[(size_t) id - 1];
                safe->chain().push_back (makeStep (info.id, info.presets.empty() ? juce::String() : info.presets.front().name));
                safe->commit();
            });
        }

        void showChainMenu()
        {
            juce::PopupMenu menu;
            auto& list = effects::chains();

            for (int i = 0; i < (int) list.size(); ++i)
                menu.addItem (i + 1, list[(size_t) i].name);

            menu.addSeparator();
            menu.addItem (1000, "No effects");

            juce::Component::SafePointer<EffectsPanel> safe (this);
            menu.showMenuAsync (juce::PopupMenu::Options().withParentComponent (getTopLevelComponent()), [safe] (int id)
            {
                if (safe == nullptr || id <= 0)
                    return;

                safe->chain() = id == 1000 ? Chain() : makeChain (effects::chains()[(size_t) id - 1].name);
                safe->commit();
            });
        }

        Host& host;
        int trackIndex;
    };
}

std::unique_ptr<juce::Component> makeVoicesPanel (Host& host)
{
    return std::make_unique<VoicesPanel> (host);
}

std::unique_ptr<juce::Component> makeEffectsPanel (Host& host, int track)
{
    return std::make_unique<EffectsPanel> (host, track);
}
}
