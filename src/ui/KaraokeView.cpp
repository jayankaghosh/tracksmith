#include "KaraokeView.h"
#include "karaoke/Takes.h"
#include "karaoke/Transliterate.h"
#include "LyricsFinder.h"
#include "Theme.h"
#include "core/Exporter.h"
#include "core/InputPeaks.h"
#include "karaoke/VocalMatch.h"
#include "karaoke/VocalSeparator.h"
#include "karaoke/SongDownload.h"
#include "karaoke/Transcriber.h"

#include "core/ThreadPriority.h"

namespace ts
{
namespace
{
    constexpr double analysisRate = 44100.0;   // the separated stems' rate

    /** A file, mixed to mono and resampled to the analysis rate. */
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

    juce::String clock (double seconds)
    {
        auto s = juce::jmax (0, (int) seconds);
        return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
    }
}

//==============================================================================
struct KaraokeView::Job
{
    std::atomic<float> progress { 0.0f };
    std::atomic<bool> cancelled { false }, done { false };
    std::function<void (Job&)> onDone;
    juce::String error;

    // Results, filled by the work and read when it is done.
    SeparationResult separation;
    std::optional<VocalSettings> match;
    std::vector<LyricLine> lines;
    juce::String note;
    ExportJob exportJob;
};

void KaraokeView::runJob (std::shared_ptr<Job> job, std::function<void (Job&)> work, std::function<void (Job&)> done)
{
    job->onDone = std::move (done);
    jobs.push_back (job);

    std::thread ([job, work = std::move (work)]
    {
        runBelowAudio();   // below the audio engine, always

        try { work (*job); }
        catch (const std::exception& e) { job->error = e.what(); }
        catch (...) { job->error = "Something went wrong."; }

        job->done = true;
    }).detach();
}

//==============================================================================
/** The lyrics, large: the line being sung, filling in as it goes, with the lines around it. */
class KaraokeView::LyricsView : public juce::Component
{
public:
    void set (const std::vector<LyricLine>* l, double now)
    {
        lines = l;
        seconds = now;
        repaint();
    }

    juce::String emptyText;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (32, 0);

        if (lines == nullptr || lines->empty())
        {
            stage::drawIcon (g, "lyrics", r.toFloat().withSizeKeepingCentre (34.0f, 34.0f).translated (0.0f, -40.0f), colours::dim.withAlpha (0.6f));
            g.setColour (colours::dim);
            g.setFont (fonts::ui (17.0f, fonts::Weight::medium));
            g.drawFittedText (emptyText, r.withSizeKeepingCentre (r.getWidth(), 80).translated (0, 20), juce::Justification::centred, 3);
            return;
        }

        auto& l = *lines;
        auto current = lineAt (l, seconds);
        auto lineHeight = juce::jlimit (44, 90, getHeight() / 5);
        auto centre = r.withSizeKeepingCentre (r.getWidth(), lineHeight);

        // Before the singing starts: a countdown of dots in the last seconds.
        if (current < 0)
        {
            auto wait = l.front().time - seconds;
            auto area = centre.translated (0, -lineHeight);

            if (wait < 4.0)
            {
                for (int i = 0; i < 3; ++i)
                {
                    auto lit = wait < 3.0 - i;
                    auto dot = juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ (float) area.getCentreX() + (i - 1) * 30.0f, (float) area.getCentreY() });
                    g.setColour (lit ? colours::pink : juce::Colours::white.withAlpha (0.15f));
                    g.fillEllipse (dot);
                }
            }
            else
            {
                g.setColour (colours::dim);
                g.setFont (fonts::ui (20.0f, fonts::Weight::semibold));
                g.drawText ("Get ready", area, juce::Justification::centred);
            }
        }

        // A line too long for one row wraps onto a second; the lines around it make room.
        auto bigFont = fonts::ui (juce::jmin (52.0f, lineHeight * 0.66f), fonts::Weight::bold);
        auto currentText = juce::isPositiveAndBelow (current, (int) l.size()) ? l[(size_t) current].text : juce::String();
        auto wraps = juce::GlyphArrangement::getStringWidth (bigFont, currentText) > (float) r.getWidth();
        auto extra = wraps ? juce::roundToInt (lineHeight * 0.8f) : 0;

        for (int offset = -1; offset <= 2; ++offset)
        {
            auto index = current + offset;

            if (! juce::isPositiveAndBelow (index, (int) l.size()))
                continue;

            auto area = centre.translated (0, offset * lineHeight + (offset < 0 ? -extra / 2 : offset > 0 ? extra / 2 : 0));
            auto& text = l[(size_t) index].text;

            if (area.getBottom() > getHeight())
                continue;   // pushed off the bottom by a wrapped line

            if (offset == 0)
            {
                area = area.withSizeKeepingCentre (area.getWidth(), area.getHeight() + extra);
                juce::GlyphArrangement glyphs;
                glyphs.addFittedText (bigFont, text.isEmpty() ? juce::String ("~") : text, (float) area.getX(), (float) area.getY(),
                                      (float) area.getWidth(), (float) area.getHeight(), juce::Justification::centred, 3, 0.9f);
                juce::Path shape;
                glyphs.createPath (shape);
                auto bounds = shape.getBounds();

                // Each row's ink, top to bottom, so the fill runs along the first row, then the next.
                juce::Array<juce::Rectangle<float>> rows;
                for (int i = 0; i < glyphs.getNumGlyphs(); ++i)
                {
                    auto& gl = glyphs.getGlyph (i);
                    auto box = gl.getBounds();
                    if (rows.isEmpty() || std::abs (rows.getLast().getBottom() - box.getBottom()) > box.getHeight() * 0.5f)
                        rows.add (box);
                    else
                        rows.getReference (rows.size() - 1) = rows.getLast().getUnion (box);
                }

                auto total = 0.0f;
                for (auto& row : rows) total += row.getWidth();
                auto left = total * progressThrough (l, index, seconds);

                juce::RectangleList<int> sung;
                for (auto& row : rows)
                {
                    auto w = juce::jlimit (0.0f, row.getWidth(), left);
                    left -= w;
                    if (w > 0.0f)
                        sung.add (row.withWidth (w).expanded (0.0f, row.getHeight() * 0.3f).withX (row.getX() - 20.0f).withWidth (w + 20.0f).toNearestInt());
                }

                // A soft glow under the line being sung.
                juce::DropShadow (colours::accent.withAlpha (0.55f), 28, {}).drawForPath (g, shape);

                g.setColour (juce::Colours::white);
                g.fillPath (shape);

                if (! sung.isEmpty())
                {
                    juce::Graphics::ScopedSaveState save (g);
                    g.reduceClipRegion (sung);
                    g.setGradientFill (juce::ColourGradient (colours::pink, bounds.getX(), 0.0f, colours::accent.brighter (0.3f), bounds.getRight(), 0.0f, false));
                    g.fillPath (shape);
                }
            }
            else
            {
                g.setColour (juce::Colours::white.withAlpha (offset < 0 ? 0.22f : offset == 1 ? 0.55f : 0.32f));
                g.setFont (fonts::ui (juce::jmin (28.0f, lineHeight * 0.4f), fonts::Weight::semibold));
                g.drawFittedText (text, area, juce::Justification::centred, 2, 0.9f);
            }
        }
    }

private:
    const std::vector<LyricLine>* lines = nullptr;
    double seconds = 0.0;
};

//==============================================================================
/** The songs prepared before: one row each, newest first; click one to sing it. */
class KaraokeView::LibraryList : public juce::Component
{
public:
    std::function<void (const juce::File&)> onOpen;

    void setSongs (std::vector<LibrarySong> s)
    {
        songs = std::move (s);
        setSize (getWidth(), juce::jmax (1, (int) songs.size() * rowHeight));
        repaint();
    }

    bool isEmpty() const { return songs.empty(); }
    static constexpr int rowHeight = 60;

    void paint (juce::Graphics& g) override
    {
        auto now = juce::Time::getCurrentTime();

        for (size_t i = 0; i < songs.size(); ++i)
        {
            auto row = juce::Rectangle<int> (0, (int) i * rowHeight, getWidth(), rowHeight).reduced (0, 4);
            auto& s = songs[i];

            if ((int) i == hover)
                stage::paintGlass (g, row.toFloat(), 12.0f);

            auto badge = row.removeFromLeft (rowHeight - 8).reduced (8).toFloat();
            g.setGradientFill (stage::brandGradient (badge));
            g.fillRoundedRectangle (badge, 10.0f);
            stage::drawIcon (g, "note", badge.reduced (badge.getWidth() * 0.28f), juce::Colours::white);
            row.removeFromLeft (8);

            g.setColour (colours::text);
            g.setFont (fonts::ui (15.0f, fonts::Weight::semibold));
            g.drawText (s.title, row.removeFromTop (row.getHeight() / 2).withTrimmedRight (40), juce::Justification::bottomLeft, true);

            auto minutes = (int) s.seconds / 60, secs = (int) s.seconds % 60;
            g.setColour (colours::dim);
            g.setFont (fonts::ui (12.5f));
            g.drawText (juce::String (minutes) + ":" + juce::String (secs).paddedLeft ('0', 2)
                          + "   " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "   " + (s.hasLyrics ? "Lyrics ready" : "No lyrics yet")
                          + "   " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + "   Sung " + whenText (s.lastSung, now),
                        row.withTrimmedTop (2), juce::Justification::topLeft, true);

            juce::Path chevron;
            auto cx = (float) getWidth() - 22.0f, cy = (float) i * rowHeight + rowHeight / 2.0f;
            chevron.startNewSubPath (cx - 3.0f, cy - 6.0f);
            chevron.lineTo (cx + 3.0f, cy);
            chevron.lineTo (cx - 3.0f, cy + 6.0f);
            g.setColour (juce::Colours::white.withAlpha ((int) i == hover ? 0.8f : 0.3f));
            g.strokePath (chevron, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void mouseMove (const juce::MouseEvent& e) override  { setHover (e.y / rowHeight); }
    void mouseExit (const juce::MouseEvent&) override    { setHover (-1); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto i = e.y / rowHeight;
        if (juce::isPositiveAndBelow (i, (int) songs.size()) && onOpen && ! e.mouseWasDraggedSinceMouseDown())
            onOpen (songs[(size_t) i].folder);
    }

private:
    void setHover (int i)
    {
        if (i == hover) return;
        hover = juce::isPositiveAndBelow (i, (int) songs.size()) ? i : -1;
        setMouseCursor (hover >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }

    std::vector<LibrarySong> songs;
    int hover = -1;
};

//==============================================================================
KaraokeView::KaraokeView (AppContext& a) : app (a)
{
    setLookAndFeel (&look);
    setWantsKeyboardFocus (true);
    lyricsView = std::make_unique<LyricsView>();
    lyricsView->setInterceptsMouseClicks (false, false);
    addChildComponent (*lyricsView);

    // Header
    stage::style (newSongButton, "glass", "plus");
    stage::style (studioButton, "glass", "external");
    studioButton.setTooltip ("Opens Studio in its own window");
    newSongButton.onClick = [this]
    {
        // One way in for another song: one sung before, a file, or a link.
        juce::PopupMenu menu;
        menu.addItem ("From your library", [this] { showLibrary(); });
        menu.addItem ("Choose a song file...", [this] { chooseSong(); });
        menu.addItem ("From a link...", [this] { pasteLink(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&newSongButton).withMinimumWidth (newSongButton.getWidth()));
    };
    studioButton.onClick = [this] { if (onSwitchToStudio) onSwitchToStudio(); };

    for (auto* b : { &newSongButton, &studioButton })
        addAndMakeVisible (b);

    // Home
    stage::style (chooseCard, "primary", "note");
    stage::style (linkCard, "glass", "link");
    stage::style (cancelButton, "glass");
    chooseCard.onClick = [this] { chooseSong(); };
    linkCard.onClick = [this] { pasteLink(); };
    cancelButton.onClick = [this] { if (preparing != nullptr) preparing->cancelled = true; };

    library = std::make_unique<LibraryList>();
    library->onOpen = [this] (const juce::File& f) { openSong (f); };
    libraryView.setViewedComponent (library.get(), false);
    libraryView.setScrollBarsShown (true, false);
    libraryView.setScrollBarThickness (6);

    librarySearch.setTextToShowWhenEmpty ("Search your songs", colours::dim);
    librarySearch.setFont (fonts::ui (14.0f));
    librarySearch.setColour (juce::TextEditor::backgroundColourId, juce::Colours::white.withAlpha (0.06f));
    librarySearch.setColour (juce::TextEditor::outlineColourId, juce::Colours::white.withAlpha (0.12f));
    librarySearch.setColour (juce::TextEditor::focusedOutlineColourId, colours::accent);
    librarySearch.setColour (juce::TextEditor::textColourId, colours::text);
    librarySearch.setIndents (14, 9);
    librarySearch.onTextChange = [this] { refreshHome(); };

    // Singing
    stage::style (exportButton, "primary", "export");
    stage::style (matchButton, "glass", "sparkle");
    stage::style (searchLyricsButton, "glass", "lyrics");
    stage::style (pasteLyricsButton, "glass", "lyrics");
    stage::style (earlierButton, "glass", "earlier");
    stage::style (laterButton, "glass", "later");

    for (auto* c : std::initializer_list<juce::Component*> { &chooseCard, &linkCard, &cancelButton, &librarySearch, &libraryView,
                                                             &playButton, &recordButton, &exportButton, &position, &timeLabel, &lengthLabel,
                                                             &inputDevice, &micBox, &outputDevice, &guide, &guideLabel, &music, &musicLabel,
                                                             &searchLyricsButton, &pasteLyricsButton, &earlierButton, &laterButton, &matchButton,
                                                             &scriptButton, &takesPanel })
        addChildComponent (c);

    takesPanel.onEffects = [this] (int t) { openEffects (t); };
    takesPanel.onRename = [this] (int t) { renameTakeAsk (t); };
    takesPanel.onDelete = [this] (int t) { deleteTakeAsk (t); };
    takesPanel.onMatch = [this] (int t) { matchToRecord (t); };
    takesPanel.onSwitch = [this] (int t, bool on)
    {
        if (session == nullptr) return;
        if (t == vocalTrack) { setHearYourself (on); refreshTakes(); return; }
        if (session->isRecording()) return;
        setTakeOn (*session, t, on);
        session->save();
        refreshTakes();
    };
    takesPanel.onVolume = [this] (int t, float db) { if (session != nullptr) { setTakeVolume (*session, t, db); refreshTakes(); } };
    takesPanel.onEffectsSwitch = [this] (int t, bool on)
    {
        if (session == nullptr) return;
        setTakeEffectsOn (*session, t, on);
        if (! session->isRecording()) session->save();
        refreshTakes();
    };
    takesPanel.onVolumeDone = [this] { if (session != nullptr && ! session->isRecording()) session->save(); };

    playButton.onClick = [this] { togglePlay(); };
    recordButton.onClick = [this] { record(); };
    exportButton.onClick = [this] { exportSong(); };
    searchLyricsButton.onClick = [this] { searchLyricsDialog(); };
    pasteLyricsButton.onClick = [this] { pasteLyrics(); };
    matchButton.onClick = [this]
    {
        // The newest recorded take.
        auto takes = session != nullptr ? karaokeTakes (*session) : std::vector<Take>();
        for (auto it = takes.rbegin(); it != takes.rend(); ++it)
            if (it->recorded()) { matchToRecord (it->track); return; }
        setStatus ("Record a take first, then it can be made to sound like the record.");
    };
    playButton.setTooltip ("Play or pause (Space)");
    recordButton.setTooltip ("Record your voice (R)");
    matchButton.setTooltip ("Sets your voice's level, EQ, compression, reverb and echo to match the original singer");
    earlierButton.setTooltip ("Move the lyrics a quarter second earlier");
    laterButton.setTooltip ("Move the lyrics a quarter second later");

    auto nudge = [this] (double by)
    {
        for (auto& l : lyrics) l.time += by;
        folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (lyrics));
        setStatus (by < 0 ? "Lyrics moved earlier." : "Lyrics moved later.");
    };
    earlierButton.onClick = [nudge] { nudge (-0.25); };

    // Bengali or Hindi lyrics in English letters, or in their own script.
    englishLetters = app.properties.getUserSettings()->getBoolValue ("lyricsInEnglishLetters", false);
    stage::style (scriptButton, "glass", "lyrics");
    scriptButton.setAlwaysOnTop (true);
    scriptButton.setTooltip ("Show the lyrics in English letters, or in the song's own script");
    scriptButton.onClick = [this]
    {
        englishLetters = ! englishLetters;
        app.properties.getUserSettings()->setValue ("lyricsInEnglishLetters", englishLetters);
        shownKey = {};
        resized();
    };
    laterButton.onClick = [nudge] { nudge (0.25); };

    position.setRange (0.0, 1.0);
    position.onDragEnd = [this] { setPosition (position.getValue()); };

    for (auto* l : { &timeLabel, &lengthLabel })
    {
        l->setFont (fonts::mono (13.0f));
        l->setColour (juce::Label::textColourId, colours::dim);
    }

    timeLabel.setJustificationType (juce::Justification::centredRight);

    guide.setRange (0.0, 100.0, 1.0);
    guide.setValue (0.0, juce::dontSendNotification);
    guide.onValueChange = [this] { setGuideLevel (guide.getValue()); };
    guide.setTooltip ("Hear the original singer quietly, to sing along with");
    guideLabel.setText ("Original voice", juce::dontSendNotification);
    guideLabel.setFont (fonts::ui (13.5f, fonts::Weight::medium));
    guideLabel.setColour (juce::Label::textColourId, colours::text);

    // Which devices: the microphone (and which of its inputs), and where the sound goes.
    inputDevice.getProperties().set ("icon", "mic");
    outputDevice.getProperties().set ("icon", "headphones");
    inputDevice.setTooltip ("Your microphone or audio interface");
    outputDevice.setTooltip ("Where you hear the song: headphones, speakers or your interface");
    micBox.setTooltip ("Which input of the device your microphone is plugged into");
    inputDevice.onChange = [this] { useDevice (true, inputDevice.getText()); };
    outputDevice.onChange = [this] { useDevice (false, outputDevice.getText()); };

    micBox.setTextWhenNothingSelected ("Choose input");
    micBox.onChange = [this]
    {
        if (session != nullptr && vocalTrack >= 0 && ! session->isRecording())
        {
            session->setTrackInput (vocalTrack, micBox.getText());
            session->setArmed (vocalTrack, true);
        }
    };

    hearYourself.setTooltip ("Hear your voice through the effects while you sing. Use headphones, or the speakers will howl.");
    hearYourself.onClick = [this] { setHearYourself (hearYourself.getToggleState()); };

    // The song without its singer: its level.
    music.setRange (TakesPanel::minDb, 6.0, 0.5);
    music.setDoubleClickReturnValue (true, 0.0);
    music.onValueChange = [this]
    {
        if (session != nullptr && backingTrack >= 0)
            if (auto* v = session->track (backingTrack)->getVolumePlugin())
                v->setVolumeDb ((float) music.getValue());
    };
    music.onDragEnd = [this] { if (session != nullptr && ! session->isRecording()) session->save(); };
    music.setTooltip ("How loud the music is (double-click for 0 dB)");
    musicLabel.setText ("Music", juce::dontSendNotification);
    musicLabel.setFont (fonts::ui (13.5f, fonts::Weight::medium));
    musicLabel.setColour (juce::Label::textColourId, colours::text);

    app.notify = [this] (const juce::String& message) { setStatus (message); };
    refreshHome();
    startTimerHz (30);
}

KaraokeView::~KaraokeView()
{
    for (auto& j : jobs)
        j->cancelled = true;

    app.notify = nullptr;
    closeSong();
    setLookAndFeel (nullptr);
}

juce::File KaraokeView::karaokeDir()
{
    return ProjectFolder::defaultSongsDir().getChildFile ("Karaoke");
}

void KaraokeView::refreshHome()
{
    library->setSongs (filterLibrary (karaokeLibrary (karaokeDir()), librarySearch.getText()));

    // Songs downloaded lately that haven't been sung yet: one click each.
    newButtons.clear();
    auto downloads = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads");

    for (auto& f : recentSongs (downloads, juce::Time::getCurrentTime(), juce::RelativeTime::days (3)))
    {
        auto title = ProjectFolder::sanitiseName (searchTextFor (f.getFileNameWithoutExtension()));

        if (newButtons.size() >= 4 || karaokeDir().getChildFile (title + ProjectFolder::folderExtension).isDirectory())
            continue;

        auto* b = newButtons.add (new juce::TextButton (title));
        stage::style (*b, "glass", "download");
        b->setTooltip ("Sing " + f.getFileName());
        b->onClick = [this, f] { openSong (f); };
        addChildComponent (b);
    }

    resized();
    repaint();
}

void KaraokeView::showLibrary()
{
    if (session != nullptr && session->isRecording())
        return;

    closeSong();
    status = {};
    refreshHome();
}

//==============================================================================
void KaraokeView::chooseSong()
{
    if (session != nullptr && session->isRecording())
        return;

    chooser = std::make_unique<juce::FileChooser> ("Choose a song to sing", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"),
                                                   "*.mp3;*.m4a;*.aac;*.wav;*.aif;*.aiff;*.flac;*.caf;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<KaraokeView> (this)] (const juce::FileChooser& fc)
    {
        if (safe != nullptr && fc.getResult().existsAsFile())
            safe->openSong (fc.getResult());
    });
}

void KaraokeView::openSong (const juce::File& file)
{
    if (preparing != nullptr || (session != nullptr && session->isRecording()))
        return;

    // A karaoke song made before opens as it was.
    ProjectFolder existing;

    if (file.isDirectory() && ProjectFolder::open (file, existing).wasOk())
    {
        auto audio = existing.audioDir();
        auto backing = audio.findChildFiles (juce::File::findFiles, false, "* (backing).wav");
        auto vocals = audio.findChildFiles (juce::File::findFiles, false, "* (vocals).wav");
        searchQuery = searchTextFor (existing.name());
        openPrepared (existing, backing.isEmpty() ? juce::File() : backing[0], vocals.isEmpty() ? juce::File() : vocals[0], false);
        return;
    }

    if (! VocalSeparator::isAvailable())
    {
        juce::String why;
        VocalSeparator::loadModel ({}, why);
        setStatus ("Karaoke needs the vocal model: " + why);
        return;
    }

    // The file's own tags name the song best; downloads often carry them.
    juce::String tagTitle, tagArtist;
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        if (std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file)); reader != nullptr)
            for (auto& key : reader->metadataValues.getAllKeys())
            {
                if (key.equalsIgnoreCase ("title") || key.equalsIgnoreCase ("TIT2"))  tagTitle = reader->metadataValues[key];
                if (key.equalsIgnoreCase ("artist") || key.equalsIgnoreCase ("TPE1")) tagArtist = reader->metadataValues[key];
            }
    }

    auto title = searchTextFor (tagTitle.isNotEmpty() ? tagTitle : file.getFileNameWithoutExtension());
    searchQuery = (tagArtist + " " + title).trim();
    title = ProjectFolder::sanitiseName (title.isEmpty() ? file.getFileNameWithoutExtension() : title).substring (0, 80);
    auto dir = karaokeDir();
    dir.createDirectory();

    if (auto made = dir.getChildFile (title + ProjectFolder::folderExtension); made.isDirectory())
    {
        // Prepared before: straight from the library. Left half-made (the app quit midway): start again.
        auto songs = karaokeLibrary (dir);
        auto finished = std::any_of (songs.begin(), songs.end(), [&] (auto& song) { return song.folder == made; });

        if (finished)
        {
            openSong (made);
            return;
        }

        made.deleteRecursively();
    }

    ProjectFolder created;

    if (auto r = ProjectFolder::create (dir, title, created); r.failed())
    {
        setStatus (r.getErrorMessage());
        return;
    }

    closeSong();
    songName = title;
    auto backing = created.audioDir().getChildFile (title + " (backing).wav");
    auto vocals = created.audioDir().getChildFile (title + " (vocals).wav");

    stage = Stage::preparing;
    prepareText = "Taking the vocals out of " + title + "...";
    preparing = std::make_shared<Job>();

    runJob (preparing,
            [file, backing, vocals] (Job& job)
            {
                juce::String error;
                auto model = VocalSeparator::loadModel (VocalSeparator::modelFile(), error);

                if (! model)
                {
                    job.error = error;
                    return;
                }

                job.separation = separateSongFile (file, backing, vocals, model, [&job] (float p)
                {
                    job.progress = p;
                    return ! job.cancelled.load();
                });
            },
            [this, created, backing, vocals] (Job& job)
            {
                preparing = nullptr;

                if (! job.separation.ok)
                {
                    created.root.deleteRecursively();   // nothing of a song that never got made
                    stage = Stage::empty;
                    setStatus (job.cancelled ? juce::String() : "Couldn't take the vocals out: "
                                                                 + (job.error.isNotEmpty() ? job.error : job.separation.error));
                    refreshHome();
                    return;
                }

                openPrepared (created, backing, vocals, true);
            });

    resized();
}

void KaraokeView::openPrepared (const ProjectFolder& f, const juce::File& backing, const juce::File& vocals, bool setUp)
{
    closeSong();
    lyricsJob = nullptr;
    folder = f;
    songName = f.name();
    backingFile = backing;
    vocalsFile = vocals;
    session = Session::open (app.engine, folder);

    if (session == nullptr)
    {
        stage = Stage::empty;
        setStatus ("Couldn't open " + songName + ".");
        return;
    }

    if (setUp)
    {
        session->setLiveMonitoring (false);
        vocalTrack = session->setUpKaraoke (backing, vocals, songName);
        session->save();
    }

    // The karaoke tracks, by name: the original singer's, and the takes (the latest one chosen).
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
        setStatus ("This isn't a karaoke song.");
        closeSong();
        return;
    }

    session->canStart = [this]
    {
        if (session != nullptr && app.activeSong.requestStart (*session))
            return true;

        setStatus ("Another song is recording. Stop it there first.");
        return false;
    };
    app.activeSong.focus (*session);

    auto hear = app.properties.getUserSettings()->getBoolValue ("hearYourself", false) && ! session->outputIsBuiltInSpeaker();
    session->setLiveMonitoring (hear);
    hearYourself.setToggleState (hear, juce::dontSendNotification);
    session->onRecordingStopped = [this]
    {
        if (session == nullptr) return;
        auto name = karaokeTakes (*session).back().name;
        makeLiveTake();
        setStatus (name + " kept. Sing again for another take; Sound like the record is in its menu.");
    };
    session->onTakeClipped = [this] (const juce::String& advice) { setStatus (advice); };
    session->onRecordingInterrupted = [this] (const juce::String& reason) { setStatus (reason); };

    guide.setValue (guideTrack >= 0 && ! session->track (guideTrack)->isMuted (false) ? 30.0 : 0.0, juce::dontSendNotification);

    if (auto* v = backingTrack >= 0 ? session->track (backingTrack)->getVolumePlugin() : nullptr)
        music.setValue (v->getVolumeDb(), juce::dontSendNotification);
    position.setRange (0.0, juce::jmax (1.0, session->edit().getLength().inSeconds()));
    refreshInputs();
    stage = Stage::ready;
    status = {};

    // Lyrics: saved with the song once found.
    if (auto saved = folder.root.getChildFile ("Lyrics.lrc"); saved.existsAsFile())
        setLyrics (parseLrc (saved.loadFileAsString()), {});
    else
        findLyrics (searchQuery);

    refreshDevices();
    resized();
    grabKeyboardFocus();
}

void KaraokeView::closeSong()
{
    effectsSheet = nullptr;   // it shows this song's effects

    if (session != nullptr)
    {
        session->stop();
        session->save();
        app.activeSong.forget (*session);
    }

    session = nullptr;
    vocalTrack = guideTrack = backingTrack = -1;
    lyrics.clear();
    stage = Stage::empty;
}

//==============================================================================
void KaraokeView::findLyrics (const juce::String& query)
{
    if (query.isEmpty())
        return;

    lyricsView->emptyText = "Looking for the lyrics of \"" + query + "\"...";
    auto length = backingFile.existsAsFile() ? session->edit().getLength().inSeconds() : 0.0;
    auto vocals = vocalsFile;

    lyricsJob = std::make_shared<Job>();
    runJob (lyricsJob,
            [query, length, vocals] (Job& job)
            {
                auto results = searchLyricsOnline (query);
                auto voice = readMono (vocals);
                auto chosen = chooseLyrics (results, length, voice, analysisRate);

                if (! chosen)
                {
                    // Not online (a Bengali or lesser-known song): listen to the singer instead.
                    if (Transcriber::isAvailable())
                    {
                        juce::String language, error;

                        if (auto heard = Transcriber::transcribe (voice, analysisRate, Transcriber::modelFile(), {},
                                                                  [&job] (float p) { job.progress = p; return ! job.cancelled.load(); },
                                                                  language, error); heard && ! heard->empty())
                        {
                            job.lines = *heard;
                            job.note = "heard by listening (" + language + "). They may have mistakes: Paste lyrics to correct them.";
                            return;
                        }
                    }

                    job.note = (results.empty() ? "No lyrics found for \"" + query + "\"." : "Lyrics for \"" + query + "\" are for a different version of the song.")
                             + (Transcriber::isBuiltIn() && ! Transcriber::isAvailable() ? " Install Lyrics by listening in Setup to have them written down for you." : "");
                    return;
                }

                job.lines = chosen->lines;
                job.note = chosen->title + " - " + chosen->artist
                         + (chosen->timedToPhrases ? juce::String (" (timed to the singing)")
                            : chosen->fit < 0.35f ? juce::String (" (they may not fit this recording: try Find lyrics)") : juce::String());
            },
            [this] (Job& job)
            {
                if (session == nullptr)
                    return;

                lyricsJob = nullptr;

                if (! job.lines.empty())
                    folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (job.lines));

                setLyrics (job.lines, job.note.isNotEmpty() ? "Lyrics: " + job.note : job.error);
            });
}

void KaraokeView::setLyrics (std::vector<LyricLine> lines, const juce::String& note)
{
    lyrics = std::move (lines);
    lyricsSource = lyrics.empty() ? juce::String() : note;
    lyricsView->emptyText = lyrics.empty() ? (note.isNotEmpty() ? note + "\nFind them by another name, or paste them." : "No lyrics yet.") : juce::String();

    if (note.isNotEmpty())
        setStatus (note);

    resized();
}

void KaraokeView::searchLyricsDialog()
{
    if (session == nullptr)
        return;

    auto* finder = new LyricsFinder (searchQuery, Transcriber::isAvailable());
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (finder);
    o.dialogTitle = "Find lyrics";
    o.dialogBackgroundColour = colours::base;
    o.useNativeTitleBar = true;
    o.resizable = false;
    auto* window = o.launchAsync();
    juce::Component::SafePointer<juce::DialogWindow> safeWindow (window);
    juce::Component::SafePointer<KaraokeView> safe (this);
    auto close = [safeWindow] { if (safeWindow != nullptr) safeWindow->exitModalState (0); };
    finder->onClose = close;
    finder->onPaste = [safe, close] { close(); if (safe != nullptr) safe->pasteLyrics(); };

    finder->onSearch = [safe, finder = juce::Component::SafePointer<LyricsFinder> (finder)] (const juce::String& q)
    {
        if (safe == nullptr) return;
        safe->searchQuery = q;
        auto job = std::make_shared<Job>();
        auto found = std::make_shared<std::vector<LyricsResult>>();
        auto length = safe->position.getMaximum();
        safe->runJob (job, [q, found, length] (Job&)
                      {
                          // Synced versions as long as this recording first.
                          *found = searchLyricsOnline (q);
                          std::stable_sort (found->begin(), found->end(), [length] (auto& a, auto& b)
                          {
                              auto score = [length] (const LyricsResult& r) { return std::abs (r.duration - length) + (r.synced.isEmpty() ? 60.0 : 0.0); };
                              return score (a) < score (b);
                          });
                      },
                      [finder, found, q] (Job&)
                      {
                          if (finder != nullptr)
                              finder->setResults (*found, found->empty() ? "Nothing found for \"" + q + "\". Try the singer's name too, or listen to the singer."
                                                                         : juce::String());
                      });
    };

    // A chosen version: lined up with this recording's singing, line by line.
    finder->onPick = [safe, close] (const LyricsResult& r)
    {
        close();
        if (safe == nullptr || safe->session == nullptr) return;
        safe->setStatus ("Lining the lyrics up with the singing...");
        auto chosen = std::make_shared<std::optional<ChosenLyrics>>();
        auto vocals = safe->vocalsFile;
        safe->runJob (std::make_shared<Job>(),
                      [r, vocals, chosen] (Job&) { *chosen = chooseLyrics ({ r }, r.duration, readMono (vocals), analysisRate); },
                      [safe, chosen] (Job&)
                      {
                          if (safe == nullptr || safe->session == nullptr || ! chosen->has_value()) return;
                          auto& c = **chosen;
                          safe->folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (c.lines));
                          safe->setLyrics (c.lines, "Lyrics: " + c.title + " - " + c.artist);
                      });
    };

    // Listening: Whisper writes down what the singer sings, in the language chosen.
    finder->onListen = [safe, close] (const juce::String& language)
    {
        close();
        if (safe == nullptr || safe->session == nullptr) return;
        safe->lyrics.clear();
        safe->lyricsView->emptyText = "Listening for the lyrics...";
        safe->lyricsJob = std::make_shared<Job>();
        auto vocals = safe->vocalsFile;
        safe->runJob (safe->lyricsJob,
                      [vocals, language] (Job& job)
                      {
                          juce::String detected, error;
                          if (auto heard = Transcriber::transcribe (readMono (vocals), analysisRate, Transcriber::modelFile(), language,
                                                                    [&job] (float p) { job.progress = p; return ! job.cancelled.load(); },
                                                                    detected, error))
                          {
                              job.lines = *heard;
                              job.note = "Lyrics heard by listening. They may have mistakes: Paste lyrics to correct them.";
                          }
                          else
                          {
                              job.note = error.isNotEmpty() ? error : juce::String ("Nothing could be heard.");
                          }
                      },
                      [safe] (Job& job)
                      {
                          if (safe == nullptr || safe->session == nullptr) return;
                          safe->lyricsJob = nullptr;
                          if (! job.lines.empty())
                              safe->folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (job.lines));
                          safe->setLyrics (job.lines, job.note);
                      });
    };

    // Start with a search for the song's name.
    finder->search();
}

void KaraokeView::pasteLyrics()
{
    auto ask = std::make_unique<stage::Sheet> ("lyrics", "Paste lyrics",
                                               "One line per sung line. Tracksmith times them to the singing.", "Use these", "check");
    ask->addEditor (juce::SystemClipboard::getTextFromClipboard(), "Paste the words here", true);
    ask->onResult = [safe = juce::Component::SafePointer<KaraokeView> (this)] (bool ok, const juce::String& text)
    {
        if (safe == nullptr || ! ok || safe->session == nullptr)
            return;

        auto texts = juce::StringArray::fromLines (text);
        texts.trim();
        texts.removeEmptyStrings();
        auto lines = timeToPhrases (texts, readMono (safe->vocalsFile), analysisRate);
        safe->folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (lines));
        safe->setLyrics (lines, "Lyrics pasted and timed to the singing. Nudge them with Earlier and Later if they're off.");
    };
    showSheet (std::move (ask));
}

void KaraokeView::showSheet (std::unique_ptr<stage::Sheet> s)
{
    auto answer = std::move (s->onResult);
    s->onResult = [safe = juce::Component::SafePointer<KaraokeView> (this), answer] (bool ok, const juce::String& text)
    {
        // Closed after this click is over, then answered.
        juce::MessageManager::callAsync ([safe, answer, ok, text]
        {
            if (safe == nullptr) return;
            safe->sheet = nullptr;
            if (answer) answer (ok, text);
        });
    };
    sheet = std::move (s);
    sheet->setAlwaysOnTop (true);   // the home screen rebuilds its download buttons while this is open
    addAndMakeVisible (*sheet);
}

//==============================================================================
void KaraokeView::setPosition (double seconds)
{
    if (session != nullptr && ! session->isRecording())
        session->setPosition (te::TimePosition::fromSeconds (seconds));
}

void KaraokeView::togglePlay()
{
    if (session == nullptr || session->isRecording())
        return;

    if (! session->isPlaying() && session->position().inSeconds() >= position.getMaximum() - 0.5)
        session->setPosition ({});

    session->togglePlay();
}

void KaraokeView::record()
{
    if (session == nullptr || vocalTrack < 0)
        return;

    if (session->isRecording())
    {
        session->toggleRecord();
        return;
    }

    if (session->trackInput (vocalTrack).isEmpty())
    {
        setStatus ("Choose your microphone first (bottom left).");
        return;
    }

    // The live take is recorded; when it stops, a fresh live take takes its place.
    if (karaokeTakes (*session).back().recorded())
        makeLiveTake();

    session->setArmed (vocalTrack, true);
    setTakeOn (*session, vocalTrack, true);
    recordStartedAt = session->position().inSeconds();
    session->toggleRecord();

    auto name = karaokeTakes (*session).back().name;
    setStatus (session->isRecording() ? "Recording " + name + ". Press Record (or R) again to stop." : session->recordProblem());
    refreshTakes();
}

void KaraokeView::makeLiveTake()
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
    refreshInputs();
    refreshTakes();
}

void KaraokeView::setHearYourself (bool on)
{
    if (session == nullptr)
        return;

    if (on && session->outputIsBuiltInSpeaker())
        setStatus ("You're on the Mac's speakers: plug in headphones first, or your voice will feed back.");

    if (session->isRecording())
        return;   // changing it now would end the take

    session->setLiveMonitoring (on);
    hearYourself.setToggleState (on, juce::dontSendNotification);
    app.properties.getUserSettings()->setValue ("hearYourself", on);
}

void KaraokeView::openEffects (int track)
{
    if (session == nullptr)
        return;

    juce::String name;
    for (auto& t : karaokeTakes (*session))
        if (t.track == track) name = t.name;

    auto live = track == vocalTrack;
    effectsSheet = std::make_unique<EffectsSheet> (*session, track, live ? juce::String ("Effects on your voice") : "Effects on " + name,
                                                   live ? juce::String ("Heard live as you sing (with Hear yourself on). Recording keeps them on the take.")
                                                        : juce::String ("On this take when it plays, and in the export. Add, reorder, switch off or drag one away."));
    effectsSheet->getRack().onMessage = [this] (const juce::String& m) { setStatus (m); };
    effectsSheet->onClose = [safe = juce::Component::SafePointer<KaraokeView> (this)]
    {
        juce::MessageManager::callAsync ([safe]
        {
            if (safe == nullptr) return;
            safe->effectsSheet = nullptr;
            if (safe->session != nullptr && ! safe->session->isRecording()) safe->session->save();
            safe->grabKeyboardFocus();
        });
    };
    effectsSheet->setAlwaysOnTop (true);
    addAndMakeVisible (*effectsSheet);
}

void KaraokeView::refreshTakes()
{
    if (session == nullptr)
        return;

    TakesPanel::State st;
    st.takes = karaokeTakes (*session);
    st.liveTrack = vocalTrack;
    st.recording = session->isRecording();
    st.hearing = session->liveMonitoring();
    st.recordedSeconds = st.recording ? session->position().inSeconds() - recordStartedAt : 0.0;
    st.songSeconds = position.getMaximum();

    if (takesPanel.set (std::move (st)))
        repaint (dockArea());   // the takes' lanes under the timeline
}

void KaraokeView::renameTakeAsk (int track)
{
    if (session == nullptr || session->isRecording())
        return;

    juce::String current;
    for (auto& t : karaokeTakes (*session))
        if (t.track == track) current = t.name;

    auto ask = std::make_unique<stage::Sheet> ("mic", "Name this take", "Who sang it? The name shows in the list of takes.", "Save", "check");
    ask->addEditor (current, "A name, like the singer's", false);
    ask->onResult = [safe = juce::Component::SafePointer<KaraokeView> (this), track] (bool ok, const juce::String& text)
    {
        if (safe == nullptr || ! ok || safe->session == nullptr)
            return;

        if (renameTake (*safe->session, track, text))
            safe->session->save();

        safe->refreshTakes();
    };
    showSheet (std::move (ask));
}

void KaraokeView::deleteTakeAsk (int track)
{
    if (session == nullptr || session->isRecording())
        return;

    juce::String name;
    for (auto& t : karaokeTakes (*session))
        if (t.track == track) name = t.name;

    auto ask = std::make_unique<stage::Sheet> ("stop", "Delete " + name + "?",
                                               "It's taken out of this song. The recording itself stays in the song's Audio folder.", "Delete", "check");
    ask->onResult = [safe = juce::Component::SafePointer<KaraokeView> (this), track] (bool ok, const juce::String&)
    {
        if (safe == nullptr || ! ok || safe->session == nullptr || safe->session->isRecording() || track == safe->vocalTrack)
            return;

        auto& s = *safe->session;
        s.deleteTrack (track);

        for (auto* index : { &safe->vocalTrack, &safe->guideTrack, &safe->backingTrack })
            if (*index > track)
                --*index;   // the tracks after it move down by one

        s.save();
        safe->refreshInputs();
        safe->refreshTakes();
    };
    showSheet (std::move (ask));
}

void KaraokeView::matchToRecord (int take)
{
    if (session == nullptr || session->track (take) == nullptr)
        return;

    // Your take, placed where it sits in the song, at the stems' rate.
    auto* clip = dynamic_cast<te::WaveAudioClip*> (session->track (take)->getClips().getFirst());

    if (clip == nullptr || ! vocalsFile.existsAsFile())
    {
        setStatus ("Record a take first, then your voice can be matched to the record.");
        return;
    }

    auto takeFile = clip->getOriginalFile();
    auto start = clip->getPosition().getStart().inSeconds(), offset = clip->getPosition().getOffset().inSeconds();
    auto length = clip->getPosition().getLength().inSeconds();
    auto vocals = vocalsFile, backing = backingFile;
    setStatus ("Making your voice sound like the record...");
    matchButton.setEnabled (false);

    runJob (std::make_shared<Job>(),
            [=] (Job& job)
            {
                auto reference = readMono (vocals);
                auto music = readMono (backing, reference.getNumSamples());
                auto raw = readMono (takeFile);
                juce::AudioBuffer<float> take (1, reference.getNumSamples());
                take.clear();
                auto at = (int) (start * analysisRate), from = (int) (offset * analysisRate);
                auto n = juce::jmin ((int) (length * analysisRate), raw.getNumSamples() - from, take.getNumSamples() - at);

                if (n > 0)
                    take.copyFrom (0, at, raw, 0, from, n);

                job.match = matchVocal (take, reference, music, analysisRate, [&job] (float p) { job.progress = p; return ! job.cancelled.load(); });
            },
            [this, track = take] (Job& job)
            {
                matchButton.setEnabled (true);

                // The take it was started on, wherever that is now (another may have been deleted).
                auto takes = session != nullptr ? karaokeTakes (*session) : std::vector<Take>();
                if (session == nullptr || session->isRecording()
                    || std::none_of (takes.begin(), takes.end(), [track] (auto& t) { return t.track == track; }))
                    return;

                if (job.match && session->applyVocalSettings (track, *job.match))
                {
                    session->save();
                    setStatus ("Your voice now sounds like the record: level, EQ, compression, reverb"
                               + juce::String (job.match->effects.size() > 3 ? " and echo" : "") + " matched. Press Play to hear it.");
                }
                else if (! job.cancelled)
                {
                    setStatus ("Couldn't match this take: was anything sung in it?");
                }
            });
}

void KaraokeView::pasteLink()
{
    if (preparing != nullptr || (session != nullptr && session->isRecording()))
        return;

    if (app.properties.getUserSettings()->getBoolValue ("youtubeAgreed"))
    {
        askForLink();
        return;
    }

    auto ask = std::make_unique<stage::Sheet> ("link", "Songs from YouTube",
        juce::String::fromUTF8 ("Tracksmith can download a song's audio from a YouTube link so you can sing along to it. By clicking I agree you confirm that:\n\n"
                                "\xe2\x80\xa2  you'll use downloaded songs for your own personal practice only;\n"
                                "\xe2\x80\xa2  you won't publish, share, sell or monetize them, or anything you make with them;\n"
                                "\xe2\x80\xa2  you're responsible for following YouTube's terms and the songs' copyright."),
        "I agree", "check");
    ask->onResult = [safe = juce::Component::SafePointer<KaraokeView> (this)] (bool ok, const juce::String&)
    {
        if (safe == nullptr || ! ok)
            return;

        safe->app.properties.getUserSettings()->setValue ("youtubeAgreed", true);
        safe->app.properties.saveIfNeeded();
        safe->askForLink();
    };
    showSheet (std::move (ask));
}

void KaraokeView::askForLink()
{
    if (! findDownloader())
    {
        setStatus ("Song links need yt-dlp. Install it in Setup, then paste the link again.");
        if (app.openSetup) app.openSetup();
        return;
    }

    auto clipboard = juce::SystemClipboard::getTextFromClipboard().trim();
    auto ask = std::make_unique<stage::Sheet> ("link", "Sing a song from a link", "Paste a link to the song (YouTube for now: any kind of YouTube link works). Its audio is downloaded, then the vocals are taken out.",
                                               "Get song", "download");
    ask->addEditor (isVideoLink (clipboard) ? clipboard : juce::String(), "https://youtu.be/...", false);
    ask->onResult = [safe = juce::Component::SafePointer<KaraokeView> (this)] (bool ok, const juce::String& text)
    {
        if (safe == nullptr || ! ok)
            return;

        auto link = text.trim();

        if (isVideoLink (link))
            safe->startDownload (link);
        else
            safe->setStatus ("Tracksmith can't get a song from that link yet. YouTube links work.");
    };
    showSheet (std::move (ask));
}

void KaraokeView::startDownload (const juce::String& link)
{
    closeSong();
    stage = Stage::preparing;
    prepareText = "Downloading the song from YouTube...";
    preparing = std::make_shared<Job>();
    auto folder = karaokeDir().getChildFile ("Downloads");

    runJob (preparing,
            [link, folder] (Job& job)
            {
                auto result = downloadSong (link, folder, [&job] (float p) { job.progress = p; return ! job.cancelled.load(); });
                job.error = result.error;
                job.note = result.file.getFullPathName();
            },
            [this] (Job& job)
            {
                preparing = nullptr;

                if (job.note.isEmpty())
                {
                    stage = Stage::empty;
                    setStatus (job.cancelled ? juce::String() : "Couldn't get the song: " + job.error);
                    refreshHome();
                    return;
                }

                openSong (juce::File (job.note));
            });

    resized();
}

void KaraokeView::exportSong()
{
    if (session == nullptr || session->isRecording())
        return;

    session->stop();
    auto settings = exportPresets()[1].settings;   // an MP3 to send to people
    settings.destination = defaultExportsDir().getChildFile (safeFileName (songName + " (karaoke)") + ExportSettings::extensionFor (settings.format));
    defaultExportsDir().createDirectory();

    auto job = std::make_shared<Job>();
    setStatus ("Exporting...");

    if (! renderForExport (*session, settings, job->exportJob))
    {
        setStatus ("Nothing to export yet.");
        return;
    }

    runJob (job,
            [] (Job& j) { finishExport (j.exportJob); },
            [this, destination = settings.destination] (Job& j)
            {
                if (j.exportJob.result.ok)
                {
                    lastExport = destination;
                    setStatus ("Saved to Music > Tracksmith Exports > " + destination.getFileName() + ".");
                    destination.revealToUser();
                }
                else
                {
                    setStatus ("Couldn't export: " + j.exportJob.result.error);
                }
            });
}

//==============================================================================
void KaraokeView::setGuideLevel (double percent)
{
    if (session == nullptr || guideTrack < 0)
        return;

    auto* t = session->track (guideTrack);
    t->setMute (percent <= 0.0);

    if (auto* vol = t->getVolumePlugin(); vol != nullptr && percent > 0.0)
        vol->setVolumeDb ((float) juce::jmap (percent, 1.0, 100.0, -30.0, 0.0));
}

void KaraokeView::refreshInputs()
{
    micBox.clear (juce::dontSendNotification);

    if (session == nullptr)
        return;

    auto inputs = session->availableInputs();

    for (int i = 0; i < inputs.size(); ++i)
        micBox.addItem (inputs[i], i + 1);

    // A new device: the vocal goes to its first input rather than to nothing.
    if (vocalTrack >= 0 && ! inputs.contains (session->trackInput (vocalTrack)) && ! inputs.isEmpty() && ! session->isRecording())
    {
        session->setTrackInput (vocalTrack, inputs[0]);
        session->setArmed (vocalTrack, true);
    }

    micBox.setText (session->trackInput (vocalTrack), juce::dontSendNotification);
    resized();
}

void KaraokeView::refreshDevices()
{
    auto& dm = app.engine.getDeviceManager().deviceManager;
    auto setup = dm.getAudioDeviceSetup();
    inputDevice.clear (juce::dontSendNotification);
    outputDevice.clear (juce::dontSendNotification);

    if (auto* type = dm.getCurrentDeviceTypeObject())
    {
        auto ins = type->getDeviceNames (true), outs = type->getDeviceNames (false);
        for (int i = 0; i < ins.size(); ++i)  inputDevice.addItem (ins[i], i + 1);
        for (int i = 0; i < outs.size(); ++i) outputDevice.addItem (outs[i], i + 1);
    }

    inputDevice.setText (setup.inputDeviceName, juce::dontSendNotification);
    outputDevice.setText (setup.outputDeviceName, juce::dontSendNotification);
}

void KaraokeView::useDevice (bool input, const juce::String& name)
{
    if (name.isEmpty() || (session != nullptr && session->isRecording()))
    {
        refreshDevices();
        return;
    }

    auto& dm = app.engine.getDeviceManager().deviceManager;
    auto setup = dm.getAudioDeviceSetup();

    if ((input ? setup.inputDeviceName : setup.outputDeviceName) == name)
        return;

    if (session != nullptr)
        session->stop();

    (input ? setup.inputDeviceName : setup.outputDeviceName) = name;
    setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;

    if (auto error = dm.setAudioDeviceSetup (setup, true); error.isNotEmpty())
        setStatus ("Couldn't use " + name + ": " + error);
    else
        setStatus (input ? "Listening to " + name + "." : "Playing through " + name + ".");

    // The engine lists the new device's inputs a moment later.
    juce::Timer::callAfterDelay (600, [safe = juce::Component::SafePointer<KaraokeView> (this)]
    {
        if (safe != nullptr)
        {
            safe->refreshDevices();
            safe->refreshInputs();
        }
    });
}

void KaraokeView::setStatus (const juce::String& s)
{
    status = s;
    statusAt = juce::Time::getMillisecondCounterHiRes();
    repaint();
}

//==============================================================================
void KaraokeView::timerCallback()
{
    // Finished background work comes back here, on the message thread.
    // Taken off the list first: a finished job often starts the next one.
    std::vector<std::shared_ptr<Job>> finished;
    for (auto& job : jobs)
        if (job->done) finished.push_back (job);

    for (auto& job : finished)
    {
        jobs.erase (std::find (jobs.begin(), jobs.end(), job));
        if (job->onDone) job->onDone (*job);
    }

    if (preparing != nullptr)
    {
        // The ring only moves when it's redrawn: redraw it whenever the progress changes.
        if (auto p = (double) preparing->progress.load(); std::abs (p - prepareProgress) > 0.001)
        {
            prepareProgress = p;
            repaint();
        }
        return;
    }

    // While waiting for a song, notice new downloads (every few seconds).
    if (stage == Stage::empty && ++framesSinceDownloadsCheck > 150)
    {
        framesSinceDownloadsCheck = 0;
        refreshHome();
        repaint();
    }

    if (session == nullptr || stage != Stage::ready)
        return;

    auto now = session->position().inSeconds();

    if (lyricsJob != nullptr && lyrics.empty() && lyricsJob->progress > 0.0f)
        lyricsView->emptyText = "Listening for the lyrics... " + juce::String (juce::roundToInt (lyricsJob->progress * 100.0f)) + "%";

    // The shown lines are rebuilt when the lyrics or the script change; their times follow every frame (Earlier, Later).
    auto key = juce::String ((int) lyrics.size()) + (englishLetters ? "e" : "o")
             + (lyrics.empty() ? juce::String() : lyrics.front().text + lyrics.back().text);

    if (key != shownKey)
    {
        shownKey = key;
        shownLyrics = lyrics;

        if (englishLetters)
            for (auto& l : shownLyrics)
                l.text = inEnglishLetters (l.text);

        auto indic = std::any_of (lyrics.begin(), lyrics.end(), [] (auto& l) { return hasIndicLetters (l.text); });
        // Back to the song's own script by its own name (বাংলা, हिन्दी).
        auto bengali = std::any_of (lyrics.begin(), lyrics.end(), [] (auto& l)
                                    { return l.text.containsAnyOf (juce::String::fromUTF8 ("অআইউএওকখগচজটডতদনপবমরলসহ")); });
        scriptButton.setButtonText (englishLetters ? juce::String::fromUTF8 (bengali ? "বাংলা" : "हिन्दी") : juce::String ("English letters"));

        resized();   // the button's width follows its label
    }

    for (size_t i = 0; i < shownLyrics.size() && i < lyrics.size(); ++i)
        shownLyrics[i].time = lyrics[i].time;

    lyricsView->set (&shownLyrics, now);

    if (! position.isMouseButtonDown())
        position.setValue (now, juce::dontSendNotification);

    refreshTakes();
    timeLabel.setText (clock (now), juce::dontSendNotification);
    lengthLabel.setText (clock (position.getMaximum()), juce::dontSendNotification);
    playButton.setActive (session->isPlaying() && ! session->isRecording());
    recordButton.setActive (session->isRecording());

    if (session->isRecording() != wasRecording)
    {
        wasRecording = session->isRecording();
        micBox.setEnabled (! wasRecording);
        inputDevice.setEnabled (! wasRecording);
        outputDevice.setEnabled (! wasRecording);
        exportButton.setEnabled (! wasRecording);
    }

    // The input light, as on the track headers: green, amber when loud, red (held) when clipping.
    inputPeak = session->takeInputPeak (vocalTrack);
    if (inputLightFor (inputPeak) == InputLight::clipping)
        clipUntil = juce::Time::getMillisecondCounterHiRes() + 3000.0;
    repaint (lightArea);

    // Messages fade out after a few seconds.
    if (status.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() - statusAt > 7000.0)
    {
        status = {};
        repaint();
    }
}

bool KaraokeView::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey) { togglePlay(); return true; }
    if (key.getTextCharacter() == 'r' || key.getTextCharacter() == 'R') { record(); return true; }
    return false;
}

bool KaraokeView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("mp3;m4a;aac;wav;aif;aiff;flac;caf;ogg"))
            return true;

    return false;
}

void KaraokeView::fileDragEnter (const juce::StringArray&, int, int) { draggingOver = true; repaint(); }
void KaraokeView::fileDragExit (const juce::StringArray&)            { draggingOver = false; repaint(); }

void KaraokeView::filesDropped (const juce::StringArray& files, int, int)
{
    draggingOver = false;
    repaint();

    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("mp3;m4a;aac;wav;aif;aiff;flac;caf;ogg"))
        {
            openSong (juce::File (f));
            return;
        }
}

//==============================================================================
juce::Rectangle<int> KaraokeView::dockArea() const
{
    return getLocalBounds().reduced (20, 0).removeFromBottom (158).withTrimmedBottom (18);
}

void KaraokeView::paint (juce::Graphics& g)
{
    stage::paintBackdrop (g, getLocalBounds());
    auto r = getLocalBounds();
    auto header = r.removeFromTop (76).reduced (24, 16);

    // Header: the logo with a soft glow, the song, and where its lyrics came from.
    auto logo = header.removeFromLeft (44).withSizeKeepingCentre (44, 44).toFloat();
    juce::DropShadow (colours::accent.withAlpha (0.6f), 18, {}).drawForRectangle (g, logo.toNearestInt());
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (logo, 11.0f);
        g.reduceClipRegion (clip);
        g.drawImage (logoImage(), logo, juce::RectanglePlacement::fillDestination);
    }
    header.removeFromLeft (14);

    auto titleArea = header.withTrimmedRight (560);
    g.setColour (colours::text);
    g.setFont (fonts::ui (20.0f, fonts::Weight::bold));
    auto title = stage == Stage::ready ? songName : juce::String ("Karaoke");
    g.drawText (title, titleArea.removeFromTop (titleArea.getHeight() / 2 + 3), juce::Justification::bottomLeft, true);
    g.setColour (colours::dim);
    g.setFont (fonts::ui (12.5f));
    g.drawText (stage == Stage::ready ? (lyricsSource.isNotEmpty() ? lyricsSource : juce::String ("Sing along"))
                                      : juce::String ("Sing anything. The vocals come out, the lyrics come in."),
                titleArea, juce::Justification::topLeft, true);

    if (stage == Stage::empty)
    {
        auto body = r.reduced (40, 10);

        // A drop target the size of the window while a file hovers over it.
        if (draggingOver)
        {
            g.setColour (colours::pink.withAlpha (0.12f));
            g.fillRoundedRectangle (body.toFloat(), 20.0f);
            g.setColour (colours::pink);
            g.drawRoundedRectangle (body.toFloat().reduced (1.0f), 20.0f, 2.0f);
        }

        auto hero = body.removeFromTop (150);
        g.setFont (fonts::ui (40.0f, fonts::Weight::bold));
        auto headline = juce::String ("Sing anything.");
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (g.getCurrentFont(), headline, 0.0f, 0.0f);
        juce::Path shape;
        glyphs.createPath (shape);
        auto bounds = shape.getBounds();
        shape.applyTransform (juce::AffineTransform::translation (hero.getCentreX() - bounds.getCentreX(), hero.getY() + 34.0f - bounds.getY()));
        g.setGradientFill (stage::brandGradient (shape.getBounds()));
        g.fillPath (shape);
        g.setColour (colours::dim);
        g.setFont (fonts::ui (15.0f));
        g.drawText ("Drop a song anywhere here, choose one, or paste a link to it.", hero.withTrimmedTop (92).withHeight (24), juce::Justification::centredTop);

        auto captions = [&] (const juce::String& text, juce::Rectangle<int> above)
        {
            g.setColour (colours::faint.brighter (0.4f));
            g.setFont (fonts::caps (10.5f));
            g.drawText (text, above.withHeight (18).translated (0, -24), juce::Justification::centredLeft);
        };

        if (! newButtons.isEmpty() && newButtons[0]->isVisible())
            captions ("NEW IN YOUR DOWNLOADS", newButtons[0]->getBounds().withWidth (300));

        if (libraryView.isVisible())
        {
            g.setColour (colours::text);
            g.setFont (fonts::ui (18.0f, fonts::Weight::bold));
            g.drawText ("Your library", librarySearch.getBounds().withX (libraryView.getX()).withWidth (300), juce::Justification::centredLeft);

            if (library->isEmpty())
            {
                g.setColour (colours::dim);
                g.setFont (fonts::ui (14.0f));
                g.drawText (librarySearch.isEmpty() ? "Songs you prepare are kept here, ready to sing again without waiting."
                                                    : "No songs match.",
                            libraryView.getBounds().withHeight (40), juce::Justification::centredLeft);
            }
        }
    }
    else if (stage == Stage::preparing)
    {
        // A ring that fills as the song is prepared, placed from Cancel below it so the two never meet.
        auto centre = cancelButton.getBounds().toFloat().getCentre().translated (0.0f, -210.0f);
        auto ring = juce::Rectangle<float> (150.0f, 150.0f).withCentre (centre);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawEllipse (ring, 10.0f);
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, 75.0f, 75.0f, 0.0f, 0.0f,
                           juce::MathConstants<float>::twoPi * (float) juce::jlimit (0.02, 1.0, prepareProgress), true);
        g.setGradientFill (stage::brandGradient (ring));
        g.strokePath (arc, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colours::text);
        g.setFont (fonts::ui (30.0f, fonts::Weight::bold));
        g.drawText (juce::String (juce::roundToInt (prepareProgress * 100.0)) + "%", ring, juce::Justification::centred);
        g.setFont (fonts::ui (17.0f, fonts::Weight::semibold));
        g.drawText (prepareText, juce::Rectangle<float> ((float) getWidth(), 30.0f).withCentre ({ centre.x, centre.y + 110.0f }), juce::Justification::centred);
        g.setColour (colours::dim);
        g.setFont (fonts::ui (13.0f));
        g.drawText ("Done once per song: next time it opens straight away from your library.",
                    juce::Rectangle<float> ((float) getWidth(), 24.0f).withCentre ({ centre.x, centre.y + 138.0f }), juce::Justification::centred);
    }
    else
    {
        // The dock: transport, timeline and the singer's settings on frosted glass.
        stage::paintGlass (g, dockArea().toFloat(), 22.0f);

        // Under the timeline, a lane per take that plays: where in the song each one sang.
        if (session != nullptr)
        {
            auto takes = karaokeTakes (*session);
            auto line = position.getBounds().toFloat().reduced (10.0f, 0.0f);
            auto y = line.getCentreY() + 12.0f;
            auto length = juce::jmax (1.0, position.getMaximum());
            int lane = 0;

            for (size_t i = 0; i < takes.size() && lane < 3; ++i)
            {
                auto& t = takes[i];
                auto end = session->isRecording() && t.track == vocalTrack ? session->position().inSeconds() : t.end;
                auto start = session->isRecording() && t.track == vocalTrack ? recordStartedAt : t.start;

                if (end <= start || ! t.on)
                    continue;

                auto x0 = line.getX() + line.getWidth() * (float) (start / length);
                auto x1 = line.getX() + line.getWidth() * (float) juce::jmin (1.0, end / length);
                g.setColour (TakesPanel::colourFor ((int) i).withAlpha (0.9f));
                g.fillRoundedRectangle ({ x0, y + (float) lane * 5.0f, juce::jmax (3.0f, x1 - x0), 3.0f }, 1.5f);
                ++lane;
            }
        }

        auto peak = inputLightFor (inputPeak);
        if (juce::Time::getMillisecondCounterHiRes() < clipUntil) peak = InputLight::clipping;
        auto dot = lightArea.toFloat().withSizeKeepingCentre (12.0f, 12.0f);
        auto c = peak == InputLight::clipping ? colours::record : peak == InputLight::hot ? colours::amber
               : peak == InputLight::good ? colours::ok : juce::Colours::white.withAlpha (0.18f);
        if (peak != InputLight::off) { g.setColour (c.withAlpha (0.35f)); g.fillEllipse (dot.expanded (4.0f)); }
        g.setColour (c);
        g.fillEllipse (dot);
    }

    // A message, briefly, as a pill above the dock (or the bottom of the window).
    if (status.isNotEmpty())
    {
        auto font = fonts::ui (13.5f, fonts::Weight::medium);
        auto width = juce::jmin ((float) getWidth() - 80.0f, juce::GlyphArrangement::getStringWidth (font, status) + 40.0f);
        auto bottom = stage == Stage::ready ? (float) dockArea().getY() - 14.0f : (float) getHeight() - 24.0f;
        auto pill = juce::Rectangle<float> (width, 36.0f).withCentre ({ getWidth() / 2.0f, bottom - 18.0f });
        g.setColour (juce::Colour (0xee1d1730));
        g.fillRoundedRectangle (pill, 18.0f);
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawRoundedRectangle (pill.reduced (0.5f), 18.0f, 1.0f);
        g.setColour (colours::text);
        g.setFont (font);
        g.drawFittedText (status, pill.reduced (18.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1);
    }
}

void KaraokeView::resized()
{
    if (sheet != nullptr)
        sheet->setBounds (getLocalBounds());

    if (effectsSheet != nullptr)
        effectsSheet->setBounds (getLocalBounds());

    auto ready = stage == Stage::ready, home = stage == Stage::empty, preparingNow = stage == Stage::preparing;
    auto r = getLocalBounds();
    auto header = r.removeFromTop (76).reduced (24, 20);

    for (auto* b : { &studioButton, &newSongButton })
    {
        auto w = juce::GlyphArrangement::getStringWidthInt (fonts::ui (13.0f, fonts::Weight::semibold), b->getButtonText()) + 58;
        b->setBounds (header.removeFromRight (w));
        header.removeFromRight (10);
    }

    newSongButton.setVisible (! home);   // the home screen is already these three ways in
    newSongButton.setEnabled (! preparingNow);

    for (auto* c : std::initializer_list<juce::Component*> { &playButton, &recordButton, &exportButton, &position, &timeLabel, &lengthLabel,
                                                             &inputDevice, &outputDevice, &guide, &guideLabel, &music, &musicLabel, &matchButton,
                                                             &searchLyricsButton, &pasteLyricsButton, lyricsView.get(), &takesPanel })
        c->setVisible (ready);

    micBox.setVisible (ready && micBox.getNumItems() > 1);
    earlierButton.setVisible (ready && ! lyrics.empty());
    scriptButton.setVisible (ready && std::any_of (lyrics.begin(), lyrics.end(), [] (auto& l) { return hasIndicLetters (l.text); }));
    laterButton.setVisible (ready && ! lyrics.empty());
    cancelButton.setVisible (preparingNow);

    for (auto* c : std::initializer_list<juce::Component*> { &chooseCard, &linkCard, &librarySearch, &libraryView })
        c->setVisible (home);

    for (auto* b : newButtons)
        b->setVisible (home);

    if (preparingNow)
        cancelButton.setBounds (juce::Rectangle<int> (120, 38).withCentre ({ r.getCentreX(), r.getCentreY() + 150 }));

    if (home)
    {
        auto body = r.reduced (40, 10);
        body.removeFromTop (150);

        // Two big ways in.
        auto cards = body.removeFromTop (58).withSizeKeepingCentre (juce::jmin (body.getWidth(), 620), 58);
        chooseCard.setBounds (cards.removeFromLeft (cards.getWidth() / 2 - 8));
        cards.removeFromLeft (16);
        linkCard.setBounds (cards);
        body.removeFromTop (46);

        auto column = body.withSizeKeepingCentre (juce::jmin (body.getWidth(), 760), body.getHeight());

        if (! newButtons.isEmpty())
        {
            auto row = column.removeFromTop (38);
            for (auto* b : newButtons)
            {
                auto w = juce::jmin (220, juce::GlyphArrangement::getStringWidthInt (fonts::ui (13.0f, fonts::Weight::semibold), b->getButtonText()) + 58);
                b->setBounds (row.removeFromLeft (w));
                row.removeFromLeft (10);
            }
            column.removeFromTop (46);
        }

        auto searchRow = column.removeFromTop (38);
        librarySearch.setBounds (searchRow.removeFromRight (260));
        column.removeFromTop (12);
        libraryView.setBounds (column.withTrimmedBottom (10));
        library->setSize (libraryView.getWidth() - (libraryView.getVerticalScrollBar().isVisible() ? 8 : 0), library->getHeight());
    }

    if (! ready)
        return;

    // The dock: transport and timeline on top, the singer's settings below.
    auto dock = dockArea().reduced (22, 14);
    auto top = dock.removeFromTop (76);
    playButton.setBounds (top.removeFromLeft (64));
    top.removeFromLeft (8);
    recordButton.setBounds (top.removeFromLeft (76));
    top.removeFromLeft (20);
    exportButton.setBounds (top.removeFromRight (120).withSizeKeepingCentre (120, 42));
    top.removeFromRight (12);
    matchButton.setBounds (top.removeFromRight (220).withSizeKeepingCentre (220, 42));
    top.removeFromRight (20);
    timeLabel.setBounds (top.removeFromLeft (52));
    lengthLabel.setBounds (top.removeFromRight (52));
    position.setBounds (top.reduced (6, 0));

    dock.removeFromTop (10);
    auto bottom = dock.removeFromTop (38);
    inputDevice.setBounds (bottom.removeFromLeft (juce::jmin (230, bottom.getWidth() / 5)));
    bottom.removeFromLeft (8);

    if (micBox.isVisible())
    {
        micBox.setBounds (bottom.removeFromLeft (120));
        bottom.removeFromLeft (4);
    }

    lightArea = bottom.removeFromLeft (24);
    bottom.removeFromLeft (14);
    outputDevice.setBounds (bottom.removeFromLeft (juce::jmin (230, bottom.getWidth() / 4)));
    bottom.removeFromLeft (20);
    musicLabel.setBounds (bottom.removeFromLeft (52));
    music.setBounds (bottom.removeFromLeft (juce::jmin (150, bottom.getWidth() / 2)));
    bottom.removeFromLeft (16);
    guideLabel.setBounds (bottom.removeFromLeft (104));
    guide.setBounds (bottom.removeFromLeft (juce::jmin (150, bottom.getWidth())));

    // Lyric tools, small, at the top right of the lyrics.
    r.removeFromBottom (getHeight() - dockArea().getY());
    auto tools = r.removeFromTop (34).reduced (24, 0);

    for (auto* b : { &pasteLyricsButton, &searchLyricsButton, &laterButton, &earlierButton })
        if (b->isVisible())
        {
            auto w = juce::GlyphArrangement::getStringWidthInt (fonts::ui (12.0f, fonts::Weight::semibold), b->getButtonText()) + 50;
            b->setBounds (tools.removeFromRight (w));
            tools.removeFromRight (8);
        }

    takesPanel.setBounds (r.removeFromRight (juce::jlimit (240, 320, r.getWidth() / 3)).reduced (0, 12).withTrimmedRight (24));
    lyricsView->setBounds (r.reduced (20, 10));

    // The script switch floats on the lyrics, small, in their lower corner.
    auto w = juce::GlyphArrangement::getStringWidthInt (fonts::ui (12.0f, fonts::Weight::semibold), scriptButton.getButtonText()) + 48;
    scriptButton.setBounds (lyricsView->getBounds().removeFromBottom (34).removeFromLeft (w).translated (8, -8));
    scriptButton.toFront (false);
}

//==============================================================================
KaraokeWindow::KaraokeWindow (AppContext& a)
    : juce::DocumentWindow ("Tracksmith Karaoke", colours::base, DocumentWindow::allButtons), app (a)
{
    content = new KaraokeView (app);
    content->setSize (1100, 720);
    content->onSwitchToStudio = [this] { if (onSwitchToStudio) onSwitchToStudio(); };
    setUsingNativeTitleBar (true);
    setContentOwned (content, true);
    setResizable (true, true);
    setResizeLimits (760, 520, 10000, 10000);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);

   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (this);
   #else
    setMenuBar (this);
   #endif
}

KaraokeWindow::~KaraokeWindow()
{
   #if JUCE_MAC
    if (juce::MenuBarModel::getMacMainMenu() == this)
        juce::MenuBarModel::setMacMainMenu (nullptr);
   #else
    setMenuBar (nullptr);
   #endif
}

void KaraokeWindow::closeButtonPressed()
{
    if (onClose) onClose();
    else juce::JUCEApplication::getInstance()->systemRequestedQuit();
}

void KaraokeWindow::activeWindowStatusChanged()
{
    if (! isActiveWindow())
        return;

   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (this);   // the Mac menu bar belongs to the window in front
   #endif

    content->windowActivated();
}

void KaraokeView::windowActivated()
{
    if (session != nullptr)
        app.activeSong.focus (*session);
}

juce::PopupMenu KaraokeWindow::getMenuForIndex (int, const juce::String&)
{
    juce::PopupMenu m;
    m.addItem ("Choose Song...", [this] { content->chooseSong(); });
    m.addItem ("From a Link...", [this] { content->pasteLink(); });
    m.addItem ("Export", [this] { content->exportSong(); });
    m.addItem ("Effects on Your Voice...", [this] { content->openVoiceEffects(); });
    m.addSeparator();
    m.addItem ("Restart Audio", [this] { app.restartAudio(); });
    m.addItem ("Setup...", [this] { if (app.openSetup) app.openSetup(); });
    m.addItem ("Open Studio", [this] { if (onSwitchToStudio) onSwitchToStudio(); });
    m.addItem ("Open Video", app.switchToVideo != nullptr, false, [this] { if (app.switchToVideo) app.switchToVideo(); });
    return m;
}
}
