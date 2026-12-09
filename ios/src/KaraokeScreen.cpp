#include "KaraokeScreen.h"
#include "EffectsSheet.h"
#include "WhisperModel.h"
#include "core/Exporter.h"
#include "karaoke/Takes.h"
#include "karaoke/Transcriber.h"
#include "karaoke/Transliterate.h"
#include "karaoke/VocalMatch.h"
#include "karaoke/VocalSeparator.h"

namespace ts::ios
{
namespace
{
    constexpr double analysisRate = 44100.0;   // the separated stems' rate

    /** A file, mixed to mono at the analysis rate (length in samples, or as long as it is). */
    juce::AudioBuffer<float> readMono (const juce::File& f, int length = -1)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));

        if (reader == nullptr)
            return {};

        auto n = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> raw ((int) juce::jmax (1u, reader->numChannels), n);
        reader->read (&raw, 0, n, 0, true, true);
        juce::AudioBuffer<float> mono (1, n);
        mono.clear();

        for (int ch = 0; ch < raw.getNumChannels(); ++ch)
            mono.addFrom (0, 0, raw, ch, 0, n, 1.0f / (float) raw.getNumChannels());

        if (std::abs (reader->sampleRate - analysisRate) > 1.0)
        {
            auto ratio = reader->sampleRate / analysisRate;
            juce::AudioBuffer<float> resampled (1, (int) (n / ratio));
            juce::LagrangeInterpolator interp;
            interp.process (ratio, mono.getReadPointer (0), resampled.getWritePointer (0), resampled.getNumSamples());
            mono = std::move (resampled);
        }

        if (length >= 0)
            mono.setSize (1, length, true, true);

        return mono;
    }

    juce::File findStem (const ProjectFolder& f, const juce::String& kind)
    {
        auto found = f.audioDir().findChildFiles (juce::File::findFiles, false, "* (" + kind + ").wav");
        return found.isEmpty() ? juce::File() : found[0];
    }
}

//==============================================================================
/** The lyrics, as big as the phone allows: the line being sung filling in as it goes, the lines around it fainter. */
class KaraokeScreen::LyricsView : public juce::Component
{
public:
    void set (const std::vector<LyricLine>* l, double now, const juce::String& empty)
    {
        lines = l;
        seconds = now;
        emptyText = empty;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (touch::gutter, 0);

        if (lines == nullptr || lines->empty())
        {
            g.setColour (colours::dim);
            g.setFont (type::ui (17.0f, type::Weight::medium));
            g.drawFittedText (emptyText, r, juce::Justification::centred, 5);
            return;
        }

        auto& l = *lines;
        auto current = lineAt (l, seconds);
        auto lineHeight = juce::jlimit (50, 96, getHeight() / 5);
        // The line being sung sits above the middle, so the two after it fit below.
        auto centre = juce::Rectangle<int> (r.getX(), r.getY() + juce::jmax (lineHeight, (r.getHeight() - lineHeight * 4) / 2), r.getWidth(), lineHeight * 2 - 10);

        if (current < 0)
        {
            auto wait = l.front().time - seconds;
            auto area = centre.translated (0, -lineHeight);

            if (wait < 4.0)
                for (int i = 0; i < 3; ++i)
                {
                    auto dot = juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ (float) area.getCentreX() + (i - 1) * 30.0f, (float) area.getCentreY() });
                    g.setColour (wait < 3.0 - i ? colours::pink : juce::Colours::white.withAlpha (0.15f));
                    g.fillEllipse (dot);
                }
            else
            {
                g.setColour (colours::dim);
                g.setFont (type::ui (20.0f, type::Weight::semibold));
                g.drawText ("Get ready", area, juce::Justification::centred);
            }
        }

        // The line being sung gets two lines of room (a phone is narrow); the next two follow.
        for (int offset = -1; offset <= 2; ++offset)
        {
            auto index = current + offset;

            if (! juce::isPositiveAndBelow (index, (int) l.size()))
                continue;

            auto& text = l[(size_t) index].text;

            if (offset == 0)
            {
                auto font = type::ui (juce::jmin (34.0f, lineHeight * 0.5f), type::Weight::bold);
                juce::GlyphArrangement glyphs;
                glyphs.addFittedText (font, text.isEmpty() ? juce::String ("~") : text, (float) centre.getX(), (float) centre.getY(),
                                      (float) centre.getWidth(), (float) centre.getHeight(), juce::Justification::centred, 2, 1.0f);
                juce::Path shape;
                glyphs.createPath (shape);
                auto bounds = shape.getBounds();
                auto through = progressThrough (l, index, seconds);

                juce::DropShadow (colours::accent.withAlpha (0.5f), 24, {}).drawForPath (g, shape);
                g.setColour (juce::Colours::white);
                g.fillPath (shape);

                // Sung so far: filled in reading order, line by line (two-line lyrics fill the top line first).
                juce::Graphics::ScopedSaveState save (g);
                auto rows = bounds.getHeight() > font.getHeight() * 1.6f ? 2 : 1;
                auto rowHeight = bounds.getHeight() / (float) rows;
                juce::RectangleList<int> sung;

                for (int row = 0; row < rows; ++row)
                {
                    auto part = juce::jlimit (0.0f, 1.0f, through * (float) rows - (float) row);
                    if (part > 0.0f)
                        sung.add (juce::Rectangle<float> (bounds.getX(), bounds.getY() + row * rowHeight, bounds.getWidth() * part, rowHeight).toNearestIntEdges());
                }

                if (sung.isEmpty())
                    continue;

                g.reduceClipRegion (sung);
                g.setGradientFill (juce::ColourGradient (colours::pink, bounds.getX(), 0.0f, colours::accent.brighter (0.3f), bounds.getRight(), 0.0f, false));
                g.fillPath (shape);
            }
            else
            {
                auto area = juce::Rectangle<int> (r.getX(), offset < 0 ? centre.getY() - lineHeight : centre.getBottom() + (offset - 1) * lineHeight,
                                                  r.getWidth(), lineHeight);
                g.setColour (juce::Colours::white.withAlpha (offset < 0 ? 0.22f : offset == 1 ? 0.55f : 0.3f));
                g.setFont (type::ui (juce::jmin (21.0f, lineHeight * 0.36f), type::Weight::semibold));
                g.drawFittedText (text, area, juce::Justification::centred, 2);
            }
        }
    }

private:
    const std::vector<LyricLine>* lines = nullptr;
    double seconds = 0.0;
    juce::String emptyText;
};

//==============================================================================
/** Songs prepared before, newest first: tap one to sing it straight away (nothing is processed again). */
class KaraokeScreen::LibraryList : public juce::Component
{
public:
    std::function<void (const juce::File&)> onOpen;
    std::function<void (const juce::File&)> onDelete;
    static constexpr int rowHeight = 68;

    void setSongs (std::vector<LibrarySong> s, int width)
    {
        songs = std::move (s);
        setSize (width, juce::jmax (1, (int) songs.size() * rowHeight));
        repaint();
    }

    bool isEmpty() const { return songs.empty(); }

    void paint (juce::Graphics& g) override
    {
        auto now = juce::Time::getCurrentTime();
        auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");

        for (size_t i = 0; i < songs.size(); ++i)
        {
            auto row = juce::Rectangle<int> (0, (int) i * rowHeight, getWidth(), rowHeight).reduced (0, 4);
            auto& s = songs[i];
            g.setColour ((int) i == pressed ? colours::raised2 : colours::raised);
            g.fillRoundedRectangle (row.toFloat(), 14.0f);

            auto badge = row.removeFromLeft (rowHeight - 8).reduced (10).toFloat();
            g.setGradientFill (juce::ColourGradient (colours::pink, badge.getX(), badge.getY(), colours::accent, badge.getRight(), badge.getBottom(), false));
            g.fillRoundedRectangle (badge, 10.0f);
            g.setColour (juce::Colours::white);
            g.setFont (type::ui (20.0f, type::Weight::bold));
            g.drawText (juce::String::charToString (s.title.isEmpty() ? '?' : s.title.toUpperCase()[0]), badge, juce::Justification::centred);

            row.removeFromLeft (4);
            g.setColour (colours::text);
            g.setFont (type::ui (17.0f, type::Weight::semibold));
            g.drawText (s.title, row.removeFromTop (row.getHeight() / 2).withTrimmedRight (12), juce::Justification::bottomLeft, true);
            g.setColour (colours::dim);
            g.setFont (type::ui (13.5f));
            g.drawText (clockText (s.seconds) + (s.hasLyrics ? dot + "Lyrics ready" : juce::String()) + dot + whenText (s.lastSung, now),
                        row.withTrimmedTop (3).withTrimmedRight (12), juce::Justification::topLeft, true);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { pressed = e.y / rowHeight; repaint(); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto i = e.y / rowHeight;
        pressed = -1;
        repaint();

        if (! juce::isPositiveAndBelow (i, (int) songs.size()) || e.mouseWasDraggedSinceMouseDown())
            return;

        // A long press offers to delete it; a tap opens it.
        if (e.getLengthOfMousePress() > 600 && onDelete)
            onDelete (songs[(size_t) i].folder);
        else if (onOpen)
            onOpen (songs[(size_t) i].folder);
    }

private:
    std::vector<LibrarySong> songs;
    int pressed = -1;
};

//==============================================================================
/** Your takes and levels, as a sheet over the song: the live voice (what you sing into next), each take
    with on/off, volume, effects, Sound like the record, rename and delete, and the music and guide levels. */
class KaraokeScreen::VoicesSheet : public juce::Component, private juce::Timer
{
public:
    explicit VoicesSheet (KaraokeScreen& o) : owner (o)
    {
        addAndMakeVisible (done);
        MobileLook::setKind (done, "ghost");
        done.onClick = [this] { if (owner.context.showSheet) owner.context.showSheet (nullptr); };

        for (auto* s : { &music, &guide })
        {
            addAndMakeVisible (s);
            s->setRange (0.0, 100.0);
        }

        auto& session = *owner.session;
        music.setRange (-30.0, 6.0);

        if (auto* v = owner.backingTrack >= 0 ? session.track (owner.backingTrack)->getVolumePlugin() : nullptr)
            music.setValue (v->getVolumeDb(), juce::dontSendNotification);

        music.onValueChange = [this]
        {
            if (auto* v = owner.backingTrack >= 0 ? owner.session->track (owner.backingTrack)->getVolumePlugin() : nullptr)
                v->setVolumeDb ((float) music.getValue());
        };

        auto* g = owner.guideTrack >= 0 ? session.track (owner.guideTrack) : nullptr;
        guide.setValue (g != nullptr && ! g->isMuted (false) ? 30.0 : 0.0, juce::dontSendNotification);
        guide.onValueChange = [this] { owner.setGuideLevel (guide.getValue()); };

        view.setViewedComponent (&list, false);
        view.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (view);
        rebuild();
        startTimerHz (20);
    }

    void rebuild()
    {
        rows.clear();
        auto& s = *owner.session;
        auto takes = karaokeTakes (s);

        for (auto it = takes.rbegin(); it != takes.rend(); ++it)
        {
            auto t = *it;
            auto live = t.track == owner.vocalTrack;
            auto* row = rows.add (new TakeRow (*this, t, live));
            list.addAndMakeVisible (row);
        }

        resized();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::base);
        auto r = getLocalBounds().reduced (touch::gutter, 0).withTrimmedTop (getProperties()["safeTop"]);
        g.setColour (colours::text);
        g.setFont (type::ui (22.0f, type::Weight::bold));
        g.drawText ("Voices", r.removeFromTop (touch::row), juce::Justification::centredLeft);

        g.setColour (colours::dim);
        g.setFont (type::ui (14.0f, type::Weight::medium));
        g.drawText ("Music", musicLabel, juce::Justification::centredLeft);
        g.drawText ("Original singer", guideLabel, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (touch::gutter, 0)
                     .withTrimmedTop (getProperties()["safeTop"]).withTrimmedBottom (getProperties()["safeBottom"]);
        done.setBounds (r.removeFromTop (touch::row).removeFromRight (84).withSizeKeepingCentre (84, touch::minimum));

        auto levels = r.removeFromTop (100);
        auto row1 = levels.removeFromTop (50), row2 = levels;
        musicLabel = row1.removeFromLeft (120);
        music.setBounds (row1);
        guideLabel = row2.removeFromLeft (120);
        guide.setBounds (row2);
        view.setBounds (r.withTrimmedTop (8));

        int y = 0;
        for (auto* row : rows)
        {
            row->setBounds (0, y, view.getWidth() - 4, row->live ? 150 : 140);
            y += row->getHeight() + 8;
        }
        list.setSize (view.getWidth() - 4, y);
    }

private:
    struct TakeRow : public juce::Component
    {
        TakeRow (VoicesSheet& s, const Take& t, bool isLive) : sheet (s), take (t), live (isLive)
        {
            addAndMakeVisible (on);
            addAndMakeVisible (volume);
            addAndMakeVisible (effects);
            addAndMakeVisible (fx);
            addAndMakeVisible (menu);
            MobileLook::setKind (menu, "ghost");
            on.setButtonText (live ? "Hear yourself" : "Heard");
            volume.setRange (-30.0, 12.0);
            volume.setValue (take.volumeDb, juce::dontSendNotification);
            effects.setButtonText (take.effects > 0 ? "Effects (" + juce::String (take.effects) + ")" : juce::String ("Effects"));

            auto& owner = sheet.owner;
            on.setToggleState (live ? owner.session->liveMonitoring() : take.on, juce::dontSendNotification);
            on.onClick = [this, &owner]
            {
                if (live) owner.setHearYourself (on.getToggleState());
                else      setTakeOn (*owner.session, take.track, on.getToggleState());
            };
            volume.onValueChange = [this, &owner] { setTakeVolume (*owner.session, take.track, (float) volume.getValue()); };
            fx.setButtonText ("FX");
            fx.setToggleState (take.effectsOn, juce::dontSendNotification);
            fx.setEnabled (take.effects > 0);
            fx.onClick = [this, &owner]
            {
                setTakeEffectsOn (*owner.session, take.track, fx.getToggleState());
                if (! owner.session->isRecording()) owner.session->save();
            };
            effects.onClick = [this, &owner]
            {
                auto* o = &owner;
                auto sheetFor = std::make_unique<EffectsSheet> (*o->session, take.track,
                                                                live ? juce::String ("Effects on your voice") : "Effects on " + take.name,
                                                                live ? juce::String ("Heard as you sing (with Hear yourself on); recording keeps them on the take.")
                                                                     : juce::String ("On this take when it plays, and in the export."));
                sheetFor->onClose = [o] { o->session->save(); o->showVoices(); };
                o->context.showSheet (std::move (sheetFor));
            };
            menu.setButtonText (juce::String::fromUTF8 ("\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2"));
            menu.onClick = [this, &owner] { showMenu (owner); };
            menu.setVisible (! live);
        }

        void showMenu (KaraokeScreen& owner)
        {
            juce::PopupMenu m;
            m.addItem ("Sound like the record", take.recorded(), false, [&owner, t = take.track] { owner.matchToRecord (t); });
            m.addItem ("Rename...", [this, &owner]
            {
                auto* w = new juce::AlertWindow ("Name this take", "Who sang it?", juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", take.name);
                w->addButton ("Save", 1);
                w->addButton ("Cancel", 0);
                auto* o = &owner;
                auto track = take.track;
                w->enterModalState (true, juce::ModalCallbackFunction::create ([o, w, track] (int result)
                {
                    if (result == 1 && o->session != nullptr && renameTake (*o->session, track, w->getTextEditorContents ("name")))
                        o->session->save();
                    o->showVoices();
                }), true);
            });
            m.addSeparator();
            m.addItem ("Delete take", [&owner, t = take.track]
            {
                auto* o = &owner;
                juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions().withTitle ("Delete this take?")
                                                       .withMessage ("It's taken out of the song.").withButton ("Delete", 1).withButton ("Cancel", 0),
                                                   [o, t] (int result)
                {
                    if (result != 1 || o->session == nullptr || o->session->isRecording() || t == o->vocalTrack)
                        return;

                    o->session->deleteTrack (t);
                    for (auto* index : { &o->vocalTrack, &o->guideTrack, &o->backingTrack })
                        if (*index > t) --*index;
                    o->session->save();
                    o->showVoices();
                });
            });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menu));
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (live ? colours::accent.withAlpha (0.14f) : colours::raised);
            g.fillRoundedRectangle (r, 16.0f);
            g.setColour (live ? colours::accent.withAlpha (0.6f) : colours::line);
            g.drawRoundedRectangle (r.reduced (0.5f), 16.0f, 1.0f);

            auto head = getLocalBounds().reduced (touch::gutter, 10).removeFromTop (28);
            if (live)
            {
                drawMeter (g, head.removeFromLeft (8).toFloat(), peak);
                head.removeFromLeft (10);
            }
            g.setColour (colours::text);
            g.setFont (type::ui (18.0f, type::Weight::semibold));
            g.drawText (live ? juce::String ("Your voice (live)") : take.name, head, juce::Justification::centredLeft);
            g.setColour (colours::dim);
            g.setFont (type::ui (13.0f));
            g.drawText (live ? juce::String ("Sing and record: a new take each time") : take.recorded() ? clockText (take.start) + " - " + clockText (take.end) : juce::String ("Empty"),
                        getLocalBounds().reduced (touch::gutter, 10).withTrimmedTop (28).removeFromTop (20), juce::Justification::centredLeft);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (touch::gutter, 10);
            menu.setBounds (r.removeFromTop (28).removeFromRight (touch::minimum).withSizeKeepingCentre (touch::minimum, touch::minimum));
            r.removeFromTop (20);
            volume.setBounds (r.removeFromTop (40));
            auto bottom = r.removeFromBottom (44);
            effects.setBounds (bottom.removeFromRight (150));
            fx.setBounds (bottom.removeFromRight (96).withTrimmedRight (8));
            on.setBounds (bottom.withTrimmedRight (8));
        }

        VoicesSheet& sheet;
        Take take;
        bool live;
        float peak = 0.0f;
        juce::ToggleButton on, fx;   // fx: all of this voice's effects on or off
        juce::Slider volume { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
        juce::TextButton effects, menu;
    };

    void timerCallback() override
    {
        if (owner.session == nullptr)
            return;

        for (auto* row : rows)
            if (row->live)
            {
                row->peak = juce::jmax (owner.session->takeInputPeak (row->take.track), row->peak * 0.85f);
                row->repaint();
            }
    }

    KaraokeScreen& owner;
    juce::TextButton done { "Done" };
    juce::Slider music { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox }, guide { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Rectangle<int> musicLabel, guideLabel;
    juce::Viewport view;
    juce::Component list;
    juce::OwnedArray<TakeRow> rows;
};

//==============================================================================
KaraokeScreen::KaraokeScreen (MobileContext& c) : context (c)
{
    englishLetters = context.properties.getUserSettings()->getBoolValue ("lyricsInEnglishLetters", true);

    MobileLook::setKind (fromFiles, "primary");
    fromFiles.onClick = [this] { pickSongFromFiles ([this, a = alive] (PickedSong s) { if (*a) open (s); }); };
    fromMusic.onClick = [this] { pickSongFromMusicLibrary ([this, a = alive] (PickedSong s) { if (*a) open (s); }); };

    library = std::make_unique<LibraryList>();
    library->onOpen = [this] (const juce::File& f)
    {
        ProjectFolder p;
        if (ProjectFolder::open (f, p).wasOk())
            openPrepared (p, false);
    };
    library->onDelete = [this] (const juce::File& f)
    {
        juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions().withTitle ("Delete " + f.getFileNameWithoutExtension() + "?")
                                               .withMessage ("The prepared song and its takes are deleted from this phone.")
                                               .withButton ("Delete", 1).withButton ("Cancel", 0),
                                           [this, f, a = alive] (int result)
        {
            if (*a && result == 1)
            {
                f.deleteRecursively();
                refreshHome();
            }
        });
    };
    libraryView.setViewedComponent (library.get(), false);
    libraryView.setScrollBarsShown (true, false);
    libraryView.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::all);

    cancel.onClick = [this] { if (preparing != nullptr) preparing->cancelled = true; };
    MobileLook::setKind (cancel, "ghost");

    for (auto* b : { &back, &more, &letters })
        MobileLook::setKind (*b, "ghost");

    back.onClick = [this] { closeSong(); };
    more.onClick = [this] { showMenu(); };
    voices.onClick = [this] { showVoices(); };
    share.onClick = [this] { exportSong(); };
    letters.onClick = [this]
    {
        englishLetters = ! englishLetters;
        context.properties.getUserSettings()->setValue ("lyricsInEnglishLetters", englishLetters);
        setLyrics (lyrics, {});
    };
    play.onClick = [this] { togglePlay(); };
    rec.onClick = [this] { record(); };
    hear.onClick = [this] { setHearYourself (hear.getToggleState()); };

    position.setRange (0.0, 1.0);
    position.onDragStart = [this] { if (session != nullptr && session->isPlaying()) session->stop(); };
    position.onValueChange = [this]
    {
        if (session != nullptr && ! session->isRecording() && position.isMouseButtonDown())
            session->setPosition (te::TimePosition::fromSeconds (position.getValue()));
    };

    lyricsView = std::make_unique<LyricsView>();
    lyricsView->setInterceptsMouseClicks (false, false);

    for (juce::Component* comp : std::initializer_list<juce::Component*> { &fromFiles, &fromMusic, &libraryView, &ring, &cancel, &back, &more, &voices, &share,
                                                                          &letters, &play, &rec, &position, &hear, lyricsView.get() })
        addChildComponent (comp);

    // iOS ends an app without warning (memory, a forced quit): a song it was still preparing is left
    // half-made, and the copies of picked songs stay. Both are cleared here, where nothing is running yet.
    juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Picked").deleteRecursively();

    for (auto& f : MobileContext::karaokeDir().findChildFiles (juce::File::findDirectories, false, juce::String ("*") + ProjectFolder::folderExtension))
        if (! f.getChildFile (ProjectFolder::editFileName).existsAsFile())
            f.deleteRecursively();

    route = context.audio.currentRoute();
    refreshHome();
    startTimerHz (30);
}

KaraokeScreen::~KaraokeScreen()
{
    *alive = false;
    closeSong();
}

//==============================================================================
void KaraokeScreen::refreshHome()
{
    library->setSongs (karaokeLibrary (MobileContext::karaokeDir()), libraryView.getWidth());
    resized();
}

void KaraokeScreen::open (const PickedSong& picked)
{
    if (picked.file == juce::File())
    {
        if (picked.problem.isNotEmpty())
            say (picked.problem);
        return;
    }

    if (! VocalSeparator::isAvailable())
    {
        say ("This build has no vocal remover (run tools/fetch-ios.sh and build again).");
        return;
    }

    // The library's tags name the song best; then the file's own tags; then its file name.
    juce::String tagTitle = picked.title, tagArtist = picked.artist;
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        if (std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (picked.file)); reader != nullptr && tagTitle.isEmpty())
            for (auto& key : reader->metadataValues.getAllKeys())
            {
                if (key.equalsIgnoreCase ("title") || key.equalsIgnoreCase ("TIT2"))  tagTitle = reader->metadataValues[key];
                if (key.equalsIgnoreCase ("artist") || key.equalsIgnoreCase ("TPE1")) tagArtist = reader->metadataValues[key];
            }
    }

    auto title = searchTextFor (tagTitle.isNotEmpty() ? tagTitle : picked.file.getFileNameWithoutExtension());
    auto query = (tagArtist + " " + title).trim();
    title = ProjectFolder::sanitiseName (title.isEmpty() ? picked.file.getFileNameWithoutExtension() : title).substring (0, 80);
    auto dir = MobileContext::karaokeDir();
    dir.createDirectory();

    if (auto made = dir.getChildFile (title + ProjectFolder::folderExtension); made.isDirectory())
    {
        auto songs = karaokeLibrary (dir);

        if (std::any_of (songs.begin(), songs.end(), [&] (auto& s) { return s.folder == made; }))
        {
            ProjectFolder p;
            ProjectFolder::open (made, p);
            picked.file.deleteFile();
            openPrepared (p, false);
            return;
        }

        made.deleteRecursively();   // left half-made: start again
    }

    ProjectFolder created;

    if (auto r = ProjectFolder::create (dir, title, created); r.failed())
    {
        say (r.getErrorMessage());
        return;
    }

    created.root.getChildFile ("Search.txt").replaceWithText (query);
    closeSong();
    songName = title;
    auto backing = created.audioDir().getChildFile (title + " (backing).wav");
    auto vocals = created.audioDir().getChildFile (title + " (vocals).wav");
    stage = Stage::preparing;
    prepareText = "Taking the vocals out of\n" + title;
    keepScreenOn (true);   // a locked phone would pause the work

    preparing = Job::run ([file = picked.file, backing, vocals] (Job& job)
    {
        juce::String error;
        auto model = VocalSeparator::loadModel (VocalSeparator::modelFile(), error);

        if (! model)
        {
            job.error = error;
            return;
        }

        auto result = separateSongFile (file, backing, vocals, model, [&job] (float p) { job.progress = p; return ! job.cancelled.load(); });
        file.deleteFile();

        if (! result.ok)
            job.error = result.error.isNotEmpty() ? result.error : juce::String ("The vocals couldn't be taken out.");
    },
    [this, a = alive, created] (Job& job)
    {
        if (! *a)
            return;

        preparing = nullptr;
        keepScreenOn (false);

        if (job.error.isNotEmpty() || job.cancelled)
        {
            created.root.deleteRecursively();
            stage = Stage::home;
            if (! job.cancelled) say ("Couldn't take the vocals out: " + job.error);
            refreshHome();
            return;
        }

        openPrepared (created, true);
    });

    resized();
}

void KaraokeScreen::openPrepared (const ProjectFolder& f, bool setUp)
{
    closeSong();
    folder = f;
    songName = f.name();
    backingFile = findStem (f, "backing");
    vocalsFile = findStem (f, "vocals");
    auto saved = f.root.getChildFile ("Search.txt");
    searchQuery = saved.existsAsFile() ? saved.loadFileAsString().trim() : searchTextFor (songName);
    session = Session::open (context.engine, folder);

    if (session == nullptr)
    {
        stage = Stage::home;
        say ("Couldn't open " + songName + ".");
        refreshHome();
        return;
    }

    session->setLive (true);

    if (setUp)
    {
        session->setLiveMonitoring (false);
        vocalTrack = session->setUpKaraoke (backingFile, vocalsFile, songName);
        session->save();
    }

    for (int i = 0; i < session->numTracks(); ++i)
    {
        auto name = session->track (i)->getName();
        if (name.startsWith ("Original vocal")) guideTrack = i;
        else if (name.startsWith ("Backing - ")) backingTrack = i;
    }

    // The live take: an empty one to sing into, with Studio's vocal chain.
    if (auto takes = karaokeTakes (*session); ! takes.empty() || guideTrack >= 0)
        vocalTrack = startNewTake (*session, -1);

    // Songs made before karaoke used Studio's chain: an untouched live voice gets Studio's now.
    if (useStudioVoiceIfUntouched (*session, vocalTrack))
        session->save();

    if (vocalTrack < 0)
    {
        say ("This isn't a karaoke song.");
        closeSong();
        return;
    }

    // The phone's mic (or the headset's): the first input, if the take has none.
    if (auto inputs = session->availableInputs(); session->trackInput (vocalTrack).isEmpty() && ! inputs.isEmpty())
        session->setTrackInput (vocalTrack, inputs[0]);

    session->setArmed (vocalTrack, true);
    session->onRecordingStopped = [this, a = alive]
    {
        if (! *a || session == nullptr) return;
        auto name = karaokeTakes (*session).back().name;
        makeLiveTake();
        say (name + " kept. Sing again for another take.");
    };
    session->onTakeClipped = [this] (const juce::String& advice) { say (advice); };
    session->onRecordingInterrupted = [this] (const juce::String& reason) { say (reason); };

    routeChanged (context.audio.currentRoute());
    position.setRange (0.0, juce::jmax (1.0, session->edit().getLength().inSeconds()), 0.0);
    stage = Stage::singing;
    lyricsNote = {};

    if (auto lrc = folder.root.getChildFile ("Lyrics.lrc"); lrc.existsAsFile())
        setLyrics (parseLrc (lrc.loadFileAsString()), {});
    else
        findLyrics();

    resized();
}

void KaraokeScreen::closeSong()
{
    lyricsJob = nullptr;

    if (session != nullptr)
    {
        handOver (session.get(), nullptr);
        keepScreenOn (false);
    }

    if (context.showSheet)
        context.showSheet (nullptr);

    session = nullptr;
    vocalTrack = guideTrack = backingTrack = -1;
    lyrics.clear();
    shownLyrics.clear();
    stage = Stage::home;
    refreshHome();
}

void KaraokeScreen::keepEverythingSafe (bool stopRecording)
{
    if (session == nullptr)
        return;

    if (stopRecording && session->isRecording())
    {
        session->toggleRecord();   // the take so far is kept
        say ("Recording stopped: your take is kept.");
    }

    if (stopRecording)
        session->stop();

    if (! session->isRecording())
        session->save();
}

void KaraokeScreen::routeChanged (const Route& r)
{
    route = r;

    if (session == nullptr || session->isRecording())
        return;

    // Hear yourself only through wired headphones: Bluetooth is too late to sing with, the speaker feeds back.
    auto canHear = r.headphones && ! r.bluetooth;
    hear.setEnabled (canHear);

    if (! canHear && session->liveMonitoring())
        session->setLiveMonitoring (false);
    else if (canHear && ! session->liveMonitoring() && context.properties.getUserSettings()->getBoolValue ("hearYourself", true))
        session->setLiveMonitoring (true);

    hear.setToggleState (session->liveMonitoring(), juce::dontSendNotification);

    if (r.bluetooth)
        say ("Bluetooth headphones: about " + juce::String (juce::roundToInt (r.outputLatencyMs)) + " ms late. Your takes are lined up, "
             "but wired headphones keep you in time.");
    else if (r.builtInSpeaker)
        say ("Use headphones to sing: on the speaker the music goes into your take.");

    repaint();
}

//==============================================================================
void KaraokeScreen::findLyrics()
{
    if (session == nullptr || searchQuery.isEmpty())
        return;

    auto length = session->edit().getLength().inSeconds();
    lyricsNote = "Looking for the lyrics...";

    lyricsJob = Job::run ([query = searchQuery, length, vocals = vocalsFile] (Job& job)
    {
        auto results = searchLyricsOnline (query);
        auto chosen = chooseLyrics (results, length, readMono (vocals), analysisRate);

        if (! chosen)
        {
            job.note = results.empty() ? "No lyrics found online for \"" + query + "\"." : "The lyrics online are for another version of this song.";
            return;
        }

        job.lines = chosen->lines;
        job.note = chosen->title + " - " + chosen->artist;
    },
    [this, a = alive, f = folder.root] (Job& job)
    {
        if (! *a || session == nullptr || folder.root != f)
            return;

        lyricsJob = nullptr;

        if (! job.lines.empty())
            folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (job.lines));

        setLyrics (job.lines, job.note + (job.lines.empty() ? juce::String::fromUTF8 ("\nTap \xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2 > Listen for the lyrics.") : juce::String()));
    });
}

void KaraokeScreen::listenForLyrics()
{
    if (session == nullptr || lyricsJob != nullptr)
        return;

    if (! Transcriber::isBuiltIn())
    {
        say ("This build has no lyrics listener.");
        return;
    }

    if (Transcriber::isAvailable())
    {
        transcribe();
        return;
    }

    juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions().withTitle ("Listen for the lyrics?")
                                           .withMessage ("Tracksmith writes down the words by listening to the singer, on this phone. "
                                                         "It needs Whisper's listening model once: " + WhisperModel::sizeText() + ", best over Wi-Fi.")
                                           .withButton ("Download", 1).withButton ("Not now", 0),
                                       [this, a = alive] (int result)
    {
        if (! *a || result != 1 || session == nullptr)
            return;

        lyricsNote = "Downloading the listening model...";
        lyricsJob = Job::run ([] (Job& job) { job.error = WhisperModel::download (job); },
                              [this, a] (Job& job)
        {
            if (! *a)
                return;

            lyricsJob = nullptr;

            if (job.error.isNotEmpty())
            {
                lyricsNote = {};
                say (job.error);
                return;
            }

            transcribe();
        });
    });
}

void KaraokeScreen::transcribe()
{
    lyricsNote = "Listening to the singer...";

    lyricsJob = Job::run ([vocals = vocalsFile] (Job& job)
    {
        juce::String language, error;
        auto heard = Transcriber::transcribe (readMono (vocals), analysisRate, Transcriber::modelFile(), {},
                                              [&job] (float p) { job.progress = p; return ! job.cancelled.load(); }, language, error);

        if (! heard || heard->empty())
        {
            job.error = error.isNotEmpty() ? error : juce::String ("No words could be heard.");
            return;
        }

        job.lines = *heard;
        job.note = "Heard by listening (" + language + "): there may be mistakes.";
    },
    [this, a = alive, f = folder.root] (Job& job)
    {
        if (! *a || session == nullptr || folder.root != f)
            return;

        lyricsJob = nullptr;

        if (! job.lines.empty())
            folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (job.lines));

        setLyrics (job.lines, job.lines.empty() ? job.error : job.note);
    });
}

void KaraokeScreen::setLyrics (std::vector<LyricLine> lines, const juce::String& note)
{
    lyrics = std::move (lines);
    shownLyrics = lyrics;
    auto indic = std::any_of (lyrics.begin(), lyrics.end(), [] (auto& l) { return hasIndicLetters (l.text); });

    if (englishLetters && indic)
        for (auto& l : shownLyrics)
            l.text = inEnglishLetters (l.text);

    letters.setVisible (indic && stage == Stage::singing);
    letters.setButtonText (englishLetters ? juce::String::fromUTF8 ("\xe0\xa6\x85") : juce::String ("Aa"));

    if (note.isNotEmpty())
        lyricsNote = note;

    if (! lyrics.empty() && note.isNotEmpty())
        say ("Lyrics: " + note.upToFirstOccurrenceOf ("\n", false, false));
}

void KaraokeScreen::shiftLyrics (double seconds)
{
    for (auto& l : lyrics)
        l.time = juce::jmax (0.0, l.time + seconds);

    folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (lyrics));
    setLyrics (lyrics, {});
}

//==============================================================================
void KaraokeScreen::togglePlay()
{
    if (session == nullptr || session->isRecording())
        return;

    if (! session->isPlaying() && session->position().inSeconds() >= position.getMaximum() - 0.5)
        session->setPosition ({});

    session->togglePlay();
}

void KaraokeScreen::record()
{
    if (session == nullptr || vocalTrack < 0)
        return;

    if (session->isRecording())
    {
        session->toggleRecord();
        return;
    }

    if (route.builtInSpeaker)
        say ("Tip: headphones keep the music out of your take.");

    if (karaokeTakes (*session).back().recorded())
        makeLiveTake();

    session->setArmed (vocalTrack, true);
    setTakeOn (*session, vocalTrack, true);
    recordStartedAt = session->position().inSeconds();
    session->toggleRecord();

    if (! session->isRecording())
        say (session->recordProblem());
}

void KaraokeScreen::makeLiveTake()
{
    if (session == nullptr || session->isRecording())
        return;

    auto input = session->trackInput (vocalTrack);
    auto live = startNewTake (*session, vocalTrack);

    if (live < 0)
        return;

    vocalTrack = live;
    if (input.isNotEmpty()) session->setTrackInput (live, input);
    session->setArmed (live, true);
    session->save();
}

void KaraokeScreen::setHearYourself (bool on)
{
    if (session == nullptr || session->isRecording())
        return;

    if (on && (route.bluetooth || ! route.headphones))
    {
        say (route.bluetooth ? "Bluetooth is too late to hear yourself in time: use wired headphones."
                             : "Plug in headphones first, or your voice will feed back.");
        on = false;
    }

    session->setLiveMonitoring (on);
    hear.setToggleState (on, juce::dontSendNotification);
    context.properties.getUserSettings()->setValue ("hearYourself", on);
}

void KaraokeScreen::setGuideLevel (double percent)
{
    if (session == nullptr || guideTrack < 0)
        return;

    auto* t = session->track (guideTrack);
    t->setMute (percent <= 0.0);

    if (auto* vol = t->getVolumePlugin(); vol != nullptr && percent > 0.0)
        vol->setVolumeDb ((float) juce::jmap (percent, 1.0, 100.0, -30.0, 0.0));
}

void KaraokeScreen::showMenu()
{
    if (session == nullptr)
        return;

    juce::PopupMenu m;
    m.addItem ("Find the lyrics again", lyricsJob == nullptr, false, [this] { findLyrics(); });
    m.addItem ("Listen for the lyrics", lyricsJob == nullptr && Transcriber::isBuiltIn(), false, [this] { listenForLyrics(); });
    m.addItem ("Lyrics earlier (0.5 s)", ! lyrics.empty(), false, [this] { shiftLyrics (-0.5); });
    m.addItem ("Lyrics later (0.5 s)", ! lyrics.empty(), false, [this] { shiftLyrics (0.5); });
    m.addSeparator();
    m.addItem ("Share as MP3", ! session->isRecording(), false, [this] { exportSong(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (more));
}

void KaraokeScreen::showVoices()
{
    if (session != nullptr && context.showSheet)
        context.showSheet (std::make_unique<VoicesSheet> (*this));
}

void KaraokeScreen::exportSong()
{
    if (session == nullptr || session->isRecording())
        return;

    session->stop();
    auto settings = exportPresets()[1].settings;   // an MP3 to send to people
    MobileContext::exportsDir().createDirectory();
    settings.destination = MobileContext::exportsDir().getChildFile (safeFileName (songName + " (karaoke)") + ExportSettings::extensionFor (settings.format));

    // Rendering reads the song, so it runs here on the message thread and the screen waits: say so first.
    say ("Making the MP3: a few seconds...");
    juce::Timer::callAfterDelay (120, [this, a = alive, settings]
    {
        if (! *a || session == nullptr)
            return;

        auto job = std::make_shared<ExportJob>();

        if (! renderForExport (*session, settings, *job))
        {
            say ("Nothing to share yet: record a take first.");
            return;
        }

        Job::run ([job] (Job&) { finishExport (*job); },
                  [this, a = alive, job, destination = settings.destination] (Job&)
        {
            if (! *a)
                return;

            if (job->result.ok)
                shareFile (destination);
            else
                say ("Couldn't export: " + job->result.error);
        });
    });
}

void KaraokeScreen::matchToRecord (int take)
{
    if (session == nullptr || session->track (take) == nullptr || matching != nullptr)
        return;

    auto* clip = dynamic_cast<te::WaveAudioClip*> (session->track (take)->getClips().getFirst());

    if (clip == nullptr || ! vocalsFile.existsAsFile())
    {
        say ("Record a take first, then your voice can be matched to the record.");
        return;
    }

    auto takeFile = clip->getOriginalFile();
    auto start = clip->getPosition().getStart().inSeconds(), offset = clip->getPosition().getOffset().inSeconds();
    auto length = clip->getPosition().getLength().inSeconds();
    say ("Making your voice sound like the record...");

    matching = Job::run ([=, vocals = vocalsFile, backing = backingFile] (Job& job)
    {
        auto reference = readMono (vocals);
        auto music = readMono (backing, reference.getNumSamples());
        auto raw = readMono (takeFile);
        juce::AudioBuffer<float> sung (1, reference.getNumSamples());
        sung.clear();
        auto at = (int) (start * analysisRate), from = (int) (offset * analysisRate);
        auto n = juce::jmin ((int) (length * analysisRate), raw.getNumSamples() - from, sung.getNumSamples() - at);

        if (n > 0)
            sung.copyFrom (0, at, raw, 0, from, n);

        if (auto m = matchVocal (sung, reference, music, analysisRate, [&job] (float p) { job.progress = p; return ! job.cancelled.load(); }))
            job.match = *m;
        else
            job.error = "Couldn't match this take: was anything sung in it?";
    },
    [this, a = alive, take] (Job& job)
    {
        if (! *a)
            return;

        matching = nullptr;
        auto takes = session != nullptr ? karaokeTakes (*session) : std::vector<Take>();

        if (session == nullptr || session->isRecording() || std::none_of (takes.begin(), takes.end(), [take] (auto& t) { return t.track == take; }))
            return;

        if (job.error.isEmpty() && session->applyVocalSettings (take, job.match))
        {
            session->save();
            say ("Your voice now sounds like the record. Press Play to hear it.");
        }
        else
        {
            say (job.error);
        }
    });
}

//==============================================================================
void KaraokeScreen::timerCallback()
{
    if (preparing != nullptr)
    {
        ring.setProgress (preparing->progress.load());
        return;
    }

    if (session == nullptr)
        return;

    auto now = session->position().inSeconds();
    auto recording = session->isRecording();

    if (! position.isMouseButtonDown())
        position.setValue (now, juce::dontSendNotification);

    play.setActive (session->isPlaying() && ! recording);
    rec.setActive (recording);
    play.setEnabled (! recording);
    back.setEnabled (! recording);
    share.setEnabled (! recording);
    keepScreenOn (session->isPlaying() || recording);

    if (recording != wasRecording)
    {
        wasRecording = recording;
        repaint();
    }

    inputPeak = juce::jmax (session->takeInputPeak (vocalTrack), inputPeak * 0.85f);
    auto empty = lyricsJob != nullptr && lyricsJob->progress > 0.0f
                   ? lyricsNote + " " + juce::String (juce::roundToInt (lyricsJob->progress * 100.0f)) + "%"
                   : lyricsNote.isNotEmpty() ? lyricsNote : juce::String ("No lyrics yet.");
    lyricsView->set (&shownLyrics, now, empty);
    repaint (getLocalBounds().removeFromBottom (getHeight() / 3));
}

void KaraokeScreen::paint (juce::Graphics& g)
{
    g.fillAll (colours::base);
    auto r = getLocalBounds().reduced (touch::gutter, 0).withTrimmedTop (getProperties()["safeTop"]);

    if (stage == Stage::home)
    {
        g.setColour (colours::text);
        g.setFont (type::ui (34.0f, type::Weight::bold));
        g.drawText ("Karaoke", r.removeFromTop (60), juce::Justification::bottomLeft);
        g.setColour (colours::dim);
        g.setFont (type::ui (15.0f));
        g.drawFittedText ("Any song: the singer is taken out on your phone, the words scroll in time, and you sing.",
                          r.removeFromTop (48), juce::Justification::topLeft, 2, 1.0f);

        if (libraryView.isVisible())
        {
            g.setColour (colours::text);
            g.setFont (type::ui (20.0f, type::Weight::bold));
            g.drawText (library->isEmpty() ? juce::String() : juce::String ("Your songs"),
                        libraryView.getBounds().translated (0, -36).withHeight (30), juce::Justification::bottomLeft);
        }

        if (library->isEmpty())
        {
            g.setColour (colours::faint);
            g.setFont (type::ui (15.0f));
            g.drawFittedText ("Songs you prepare stay here, ready to sing again.", libraryView.getBounds().withHeight (60), juce::Justification::centred, 2);
        }
        return;
    }

    if (stage == Stage::preparing)
    {
        g.setColour (colours::text);
        g.setFont (type::ui (20.0f, type::Weight::semibold));
        g.drawFittedText (prepareText, getLocalBounds().reduced (touch::gutter, 0).withBottom (ring.getY() - 12).withTrimmedTop (getProperties()["safeTop"]),
                          juce::Justification::centredBottom, 4, 1.0f);
        g.setColour (colours::dim);
        g.setFont (type::ui (14.0f));
        g.drawFittedText ("Keep Tracksmith open: it takes a few minutes. Next time this song opens straight away.",
                          ring.getBounds().translated (0, ring.getHeight() + 6).withHeight (44).withX (touch::gutter).withWidth (getWidth() - 2 * touch::gutter),
                          juce::Justification::centredTop, 2, 1.0f);
        return;
    }

    // Singing: the song's name, the time, the live mic meter, a red frame while recording.
    g.setColour (colours::text);
    g.setFont (type::ui (17.0f, type::Weight::semibold));
    g.drawText (songName, back.getBounds().withLeft (back.getRight() + 8).withRight (more.getX() - 8), juce::Justification::centred, true);

    auto times = position.getBounds().translated (0, 26).withHeight (18);
    g.setColour (colours::dim);
    g.setFont (type::mono (13.0f));
    g.drawText (clockText (position.getValue()), times, juce::Justification::centredLeft);
    g.drawText (clockText (position.getMaximum()), times, juce::Justification::centredRight);

    if (session != nullptr && session->isRecording())
    {
        g.setColour (colours::record);
        g.setFont (type::ui (15.0f, type::Weight::bold));
        g.drawText ("Recording  " + clockText (session->position().inSeconds() - recordStartedAt), times, juce::Justification::centred);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 20.0f, 3.0f);
    }

    auto meter = rec.getBounds().withX (rec.getRight() + 14).withWidth (8).reduced (0, 10).toFloat();
    drawMeter (g, meter, inputPeak);
}

void KaraokeScreen::resized()
{
    auto safeTop = (int) getProperties()["safeTop"];
    auto r = getLocalBounds().reduced (touch::gutter, 0).withTrimmedTop (safeTop);

    repaint();   // a stage change redraws everything, not just the controls that moved

    for (auto* c : getChildren())
        c->setVisible (false);

    if (stage == Stage::home)
    {
        r.removeFromTop (108);
        fromFiles.setBounds (r.removeFromTop (60));
        r.removeFromTop (10);
        fromMusic.setBounds (r.removeFromTop (52));
        r.removeFromTop (52);
        libraryView.setBounds (r.withTrimmedBottom (8));
        library->setSize (libraryView.getWidth() - 4, library->getHeight());

        for (auto* c : std::initializer_list<juce::Component*> { &fromFiles, &fromMusic, &libraryView })
            c->setVisible (true);
        return;
    }

    if (stage == Stage::preparing)
    {
        ring.setBounds (r.withSizeKeepingCentre (220, 220).translated (0, -30));
        cancel.setBounds (r.removeFromBottom (80).withSizeKeepingCentre (160, 48));
        ring.setVisible (true);
        cancel.setVisible (true);
        return;
    }

    auto top = r.removeFromTop (touch::row);
    back.setBounds (top.removeFromLeft (100).withSizeKeepingCentre (100, touch::minimum));
    more.setBounds (top.removeFromRight (touch::minimum + 8).withSizeKeepingCentre (touch::minimum + 8, touch::minimum));

    auto bottom = r.removeFromBottom (232);
    lyricsView->setBounds (r);
    letters.setBounds (r.removeFromTop (touch::minimum).removeFromRight (touch::minimum + 8));

    position.setBounds (bottom.removeFromTop (30));
    bottom.removeFromTop (26);
    auto transport = bottom.removeFromTop (96);
    rec.setBounds (transport.withSizeKeepingCentre (88, 88));
    play.setBounds (transport.withSizeKeepingCentre (64, 64).translated (-112, 0));
    voices.setBounds (transport.withSizeKeepingCentre (96, 48).translated (122, 0).withRight (transport.getRight()));
    bottom.removeFromTop (12);
    auto row = bottom.removeFromTop (48);
    share.setBounds (row.removeFromRight (100));
    hear.setBounds (row.withTrimmedRight (16));

    for (juce::Component* c : std::initializer_list<juce::Component*> { &back, &more, lyricsView.get(), &position, &rec, &play, &voices, &share, &hear })
        c->setVisible (true);

    letters.setVisible (std::any_of (lyrics.begin(), lyrics.end(), [] (auto& l) { return hasIndicLetters (l.text); }));
}
}
