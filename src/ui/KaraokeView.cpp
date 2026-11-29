#include "KaraokeView.h"
#include "Theme.h"
#include "core/Exporter.h"
#include "core/InputPeaks.h"
#include "karaoke/VocalMatch.h"
#include "karaoke/VocalSeparator.h"
#include "karaoke/SongDownload.h"
#include "karaoke/Transcriber.h"

#if JUCE_MAC
 #include <pthread/qos.h>
#endif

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
       #if JUCE_MAC
        pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);   // below the audio engine, always
       #endif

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
        auto r = getLocalBounds().reduced (24, 0);

        if (lines == nullptr || lines->empty())
        {
            g.setColour (colours::dim);
            g.setFont (fonts::ui (18.0f));
            g.drawFittedText (emptyText, r, juce::Justification::centred, 3);
            return;
        }

        auto& l = *lines;
        auto current = lineAt (l, seconds);
        auto lineHeight = juce::jmax (40, getHeight() / 6);
        auto centre = r.withSizeKeepingCentre (r.getWidth(), lineHeight);

        // Before the singing starts: a countdown in the last seconds.
        if (current < 0)
        {
            auto wait = l.front().time - seconds;
            g.setColour (colours::dim);
            g.setFont (fonts::ui (20.0f, fonts::Weight::semibold));
            g.drawText (wait < 4.0 ? juce::String (juce::jmax (1, (int) std::ceil (wait))) + "..." : juce::String ("Get ready"),
                        centre.translated (0, -lineHeight), juce::Justification::centred);
        }

        for (int offset = -1; offset <= 2; ++offset)
        {
            auto index = current + offset;

            if (! juce::isPositiveAndBelow (index, (int) l.size()))
                continue;

            auto area = centre.translated (0, offset * lineHeight);
            auto& text = l[(size_t) index].text;

            if (offset == 0)
            {
                // The sung part in pink, the rest white, swept left to right through the line.
                auto font = fonts::ui (juce::jmin (44.0f, lineHeight * 0.62f), fonts::Weight::bold);
                juce::GlyphArrangement glyphs;
                glyphs.addFittedText (font, text.isEmpty() ? juce::String ("~") : text, (float) area.getX(), (float) area.getY(),
                                      (float) area.getWidth(), (float) area.getHeight(), juce::Justification::centred, 1);
                auto bounds = glyphs.getBoundingBox (0, -1, true);
                auto split = bounds.getX() + bounds.getWidth() * progressThrough (l, index, seconds);

                {
                    juce::Graphics::ScopedSaveState save (g);
                    g.reduceClipRegion (juce::Rectangle<float> (0.0f, 0.0f, split, (float) getHeight()).toNearestInt());
                    g.setColour (colours::pink);
                    glyphs.draw (g);
                }
                {
                    juce::Graphics::ScopedSaveState save (g);
                    g.reduceClipRegion (juce::Rectangle<float> (split, 0.0f, (float) getWidth() - split, (float) getHeight()).toNearestInt());
                    g.setColour (colours::text);
                    glyphs.draw (g);
                }
            }
            else
            {
                g.setColour (offset < 0 ? colours::faint : colours::dim.withAlpha (offset == 1 ? 1.0f : 0.6f));
                g.setFont (fonts::ui (juce::jmin (26.0f, lineHeight * 0.42f), fonts::Weight::semibold));
                g.drawFittedText (text, area, juce::Justification::centred, 1);
            }
        }
    }

private:
    const std::vector<LyricLine>* lines = nullptr;
    double seconds = 0.0;
};

//==============================================================================
KaraokeView::KaraokeView (AppContext& a) : app (a)
{
    setWantsKeyboardFocus (true);
    lyricsView = std::make_unique<LyricsView>();
    addChildComponent (*lyricsView);

    for (auto* b : { &chooseButton, &linkButton, &studioButton })
        addAndMakeVisible (b);

    linkButton.onClick = [this] { pasteLink(); };

    for (auto* c : std::initializer_list<juce::Component*> { &cancelButton, &bar, &playButton, &recordButton, &exportButton, &position,
                                                             &timeLabel, &micBox, &hearYourself, &guide, &guideLabel, &searchLyricsButton,
                                                             &pasteLyricsButton, &earlierButton, &laterButton, &matchButton })
        addChildComponent (c);

    chooseButton.onClick = [this] { chooseSong(); };
    studioButton.onClick = [this] { if (onSwitchToStudio) onSwitchToStudio(); };
    cancelButton.onClick = [this] { if (preparing != nullptr) preparing->cancelled = true; };
    playButton.onClick = [this] { togglePlay(); };
    recordButton.onClick = [this] { record(); };
    exportButton.onClick = [this] { exportSong(); };
    searchLyricsButton.onClick = [this] { searchLyricsDialog(); };
    pasteLyricsButton.onClick = [this] { pasteLyrics(); };
    matchButton.onClick = [this] { matchToRecord(); };
    matchButton.setTooltip ("Sets your voice's level, EQ, compression, reverb and echo to match the original singer");

    auto nudge = [this] (double by)
    {
        for (auto& l : lyrics) l.time += by;
        folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (lyrics));
        setStatus (by < 0 ? "Lyrics moved earlier." : "Lyrics moved later.");
    };
    earlierButton.onClick = [nudge] { nudge (-0.25); };
    laterButton.onClick = [nudge] { nudge (0.25); };

    recordButton.setColour (juce::TextButton::buttonColourId, colours::record.withAlpha (0.85f));
    playButton.setColour (juce::TextButton::buttonColourId, colours::raised2);

    position.setRange (0.0, 1.0);
    position.onDragEnd = [this] { setPosition (position.getValue()); };
    timeLabel.setFont (fonts::mono (13.0f));
    timeLabel.setColour (juce::Label::textColourId, colours::dim);

    guide.setRange (0.0, 100.0, 1.0);
    guide.setValue (0.0, juce::dontSendNotification);
    guide.onValueChange = [this] { setGuideLevel (guide.getValue()); };
    guide.setTooltip ("Hear the original singer quietly, to sing along with");
    guideLabel.setText ("Original voice", juce::dontSendNotification);
    guideLabel.setColour (juce::Label::textColourId, colours::dim);

    micBox.setTextWhenNothingSelected ("Choose your microphone");
    micBox.onChange = [this]
    {
        if (session != nullptr && vocalTrack >= 0 && ! session->isRecording())
        {
            session->setTrackInput (vocalTrack, micBox.getText());
            session->setArmed (vocalTrack, true);
        }
    };

    hearYourself.setTooltip ("Hear your voice through the effects while you sing. Use headphones, or the speakers will howl.");
    hearYourself.onClick = [this]
    {
        if (session == nullptr) return;
        auto on = hearYourself.getToggleState();

        if (on && session->outputIsBuiltInSpeaker())
            setStatus ("You're on the Mac's speakers: plug in headphones first, or your voice will feed back.");

        session->setLiveMonitoring (on);
        app.properties.getUserSettings()->setValue ("hearYourself", on);
    };

    app.notify = [this] (const juce::String& message) { setStatus (message); };
    showRecent();
    startTimerHz (30);
}

KaraokeView::~KaraokeView()
{
    for (auto& j : jobs)
        j->cancelled = true;

    app.notify = nullptr;
    closeSong();
}

juce::File KaraokeView::karaokeDir()
{
    return ProjectFolder::defaultSongsDir().getChildFile ("Karaoke");
}

void KaraokeView::showRecent()
{
    recentButtons.clear();
    auto songs = karaokeDir().findChildFiles (juce::File::findDirectories, false, juce::String ("*") + ProjectFolder::folderExtension);
    std::sort (songs.begin(), songs.end(), [] (auto& x, auto& y) { return x.getLastModificationTime() > y.getLastModificationTime(); });

    for (int i = 0; i < juce::jmin (6, songs.size()); ++i)
    {
        auto* b = recentButtons.add (new juce::TextButton (songs[i].getFileNameWithoutExtension()));
        b->onClick = [this, f = songs[i]] { openSong (f); };
        addAndMakeVisible (b);
    }

    // Songs downloaded lately that haven't been sung yet: one click each.
    newButtons.clear();
    auto downloads = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads");

    for (auto& f : recentSongs (downloads, juce::Time::getCurrentTime(), juce::RelativeTime::days (3)))
    {
        auto title = ProjectFolder::sanitiseName (searchTextFor (f.getFileNameWithoutExtension()));

        if (newButtons.size() >= 3 || karaokeDir().getChildFile (title + ProjectFolder::folderExtension).isDirectory())
            continue;

        auto* b = newButtons.add (new juce::TextButton ("Sing " + title));
        b->setColour (juce::TextButton::buttonColourId, colours::pink.withAlpha (0.25f));
        b->setTooltip (f.getFullPathName());
        b->onClick = [this, f] { openSong (f); };
        addAndMakeVisible (b);
    }

    resized();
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
        openSong (made);   // already prepared once
        return;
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
                    showRecent();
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

    // The three karaoke tracks, by name.
    for (int i = 0; i < session->numTracks(); ++i)
    {
        auto name = session->track (i)->getName();
        if (name == "Your vocal")                vocalTrack = i;
        else if (name.startsWith ("Original vocal")) guideTrack = i;
    }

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
    session->onRecordingStopped = [this] { if (session != nullptr) { session->save(); matchToRecord(); } };
    session->onTakeClipped = [this] (const juce::String& advice) { setStatus (advice); };
    session->onRecordingInterrupted = [this] (const juce::String& reason) { setStatus (reason); };

    guide.setValue (guideTrack >= 0 && ! session->track (guideTrack)->isMuted (false) ? 30.0 : 0.0, juce::dontSendNotification);
    position.setRange (0.0, juce::jmax (1.0, session->edit().getLength().inSeconds()));
    refreshInputs();
    stage = Stage::ready;
    status = {};

    // Lyrics: saved with the song once found.
    if (auto saved = folder.root.getChildFile ("Lyrics.lrc"); saved.existsAsFile())
        setLyrics (parseLrc (saved.loadFileAsString()), {});
    else
        findLyrics (searchQuery);

    for (auto* b : recentButtons) b->setVisible (false);
    for (auto* b : newButtons) b->setVisible (false);
    resized();
    grabKeyboardFocus();
}

void KaraokeView::closeSong()
{
    if (session != nullptr)
    {
        session->stop();
        session->save();
        app.activeSong.forget (*session);
    }

    session = nullptr;
    vocalTrack = guideTrack = -1;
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
    lyricsView->emptyText = lyrics.empty() ? (note.isNotEmpty() ? note + "\nFind them by another name, or paste them." : "No lyrics yet.") : juce::String();

    if (note.isNotEmpty())
        setStatus (note);

    resized();
}

void KaraokeView::searchLyricsDialog()
{
    auto* w = new juce::AlertWindow ("Find lyrics", "Song name and singer:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("q", searchQuery);
    w->addButton ("Search", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<KaraokeView> (this), w] (int r)
    {
        if (safe != nullptr && r == 1 && safe->session != nullptr)
            safe->findLyrics (w->getTextEditorContents ("q").trim());
    }), true);
}

void KaraokeView::pasteLyrics()
{
    auto* w = new juce::AlertWindow ("Paste lyrics", "Paste the words, one line per sung line. Tracksmith times them to the singing.",
                                     juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("t", juce::SystemClipboard::getTextFromClipboard());
    if (auto* editor = w->getTextEditor ("t")) { editor->setMultiLine (true, true); editor->setReturnKeyStartsNewLine (true); editor->setSize (460, 260); }
    w->addButton ("Use these", 1);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<KaraokeView> (this), w] (int r)
    {
        if (safe == nullptr || r != 1 || safe->session == nullptr)
            return;

        auto texts = juce::StringArray::fromLines (w->getTextEditorContents ("t"));
        texts.trim();
        texts.removeEmptyStrings();
        auto lines = timeToPhrases (texts, readMono (safe->vocalsFile), analysisRate);
        safe->folder.root.getChildFile ("Lyrics.lrc").replaceWithText (toLrc (lines));
        safe->setLyrics (lines, "Lyrics pasted and timed to the singing. Nudge them with Earlier and Later if they're off.");
    }), true);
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

    // One take at a time: the last one makes way (Undo brings it back).
    juce::Array<te::Clip*> old;
    for (auto* c : session->track (vocalTrack)->getClips()) old.add (c);
    for (auto* c : old) session->deleteClip (c);

    session->setArmed (vocalTrack, true);
    session->toggleRecord();
    setStatus (session->isRecording() ? "Recording. Press Record (or R) again to stop." : session->recordProblem());
}

void KaraokeView::matchToRecord()
{
    if (session == nullptr || vocalTrack < 0)
        return;

    // Your take, placed where it sits in the song, at the stems' rate.
    auto* clip = dynamic_cast<te::WaveAudioClip*> (session->track (vocalTrack)->getClips().getFirst());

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
            [this] (Job& job)
            {
                matchButton.setEnabled (true);

                if (session == nullptr || session->isRecording())
                    return;

                if (job.match && session->applyVocalSettings (vocalTrack, *job.match))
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

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Songs from YouTube",
        "Tracksmith can download a song's audio from a YouTube link so you can sing along to it.\n\n"
        "By clicking I agree you confirm that:\n"
        "- you'll use downloaded songs for your own personal practice only;\n"
        "- you won't publish, share, sell or monetize them, or anything you make with them;\n"
        "- you're responsible for following YouTube's terms and the songs' copyright.",
        "I agree", "Cancel", this,
        juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<KaraokeView> (this)] (int result)
        {
            if (safe == nullptr || result != 1)
                return;

            safe->app.properties.getUserSettings()->setValue ("youtubeAgreed", true);
            safe->app.properties.saveIfNeeded();
            safe->askForLink();
        }));
}

void KaraokeView::askForLink()
{
    if (! findDownloader())
    {
        setStatus ("YouTube links need yt-dlp. Install it in Setup, then paste the link again.");
        if (app.openSetup) app.openSetup();
        return;
    }

    auto clipboard = juce::SystemClipboard::getTextFromClipboard().trim();
    auto* w = new juce::AlertWindow ("YouTube link", "Paste the link to the song:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("link", isVideoLink (clipboard) ? clipboard : juce::String());
    w->addButton ("Get song", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<KaraokeView> (this), w] (int r)
    {
        if (safe == nullptr || r != 1)
            return;

        auto link = w->getTextEditorContents ("link").trim();

        if (isVideoLink (link))
            safe->startDownload (link);
        else
            safe->setStatus ("That isn't a YouTube link.");
    }), true);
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
                    showRecent();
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

    micBox.setText (session->trackInput (vocalTrack), juce::dontSendNotification);
}

void KaraokeView::setStatus (const juce::String& s)
{
    status = s;
    repaint();
}

//==============================================================================
void KaraokeView::timerCallback()
{
    // Finished background work comes back here, on the message thread.
    for (auto it = jobs.begin(); it != jobs.end();)
    {
        if ((*it)->done)
        {
            auto job = *it;
            it = jobs.erase (it);
            if (job->onDone) job->onDone (*job);
        }
        else
        {
            ++it;
        }
    }

    if (preparing != nullptr)
    {
        prepareProgress = preparing->progress.load();
        return;
    }

    // While waiting for a song, notice new downloads (every few seconds).
    if (stage == Stage::empty && ++framesSinceDownloadsCheck > 150)
    {
        framesSinceDownloadsCheck = 0;
        showRecent();
        repaint();
    }

    if (session == nullptr || stage != Stage::ready)
        return;

    auto now = session->position().inSeconds();

    if (lyricsJob != nullptr && lyrics.empty() && lyricsJob->progress > 0.0f)
        lyricsView->emptyText = "Listening for the lyrics... " + juce::String (juce::roundToInt (lyricsJob->progress * 100.0f)) + "%";

    lyricsView->set (&lyrics, now);

    if (! position.isMouseButtonDown())
        position.setValue (now, juce::dontSendNotification);

    timeLabel.setText (clock (now) + " / " + clock (position.getMaximum()), juce::dontSendNotification);
    playButton.setButtonText (session->isPlaying() && ! session->isRecording() ? "Pause" : "Play");
    recordButton.setButtonText (session->isRecording() ? "Stop" : "Record");

    if (session->isRecording() != wasRecording)
    {
        wasRecording = session->isRecording();
        micBox.setEnabled (! wasRecording);
        hearYourself.setEnabled (! wasRecording);
        exportButton.setEnabled (! wasRecording);
    }

    // The input light, as on the track headers: green, amber when loud, red (held) when clipping.
    inputPeak = session->takeInputPeak (vocalTrack);
    if (inputLightFor (inputPeak) == InputLight::clipping)
        clipUntil = juce::Time::getMillisecondCounterHiRes() + 3000.0;
    repaint (lightArea);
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

void KaraokeView::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("mp3;m4a;aac;wav;aif;aiff;flac;caf;ogg"))
        {
            openSong (juce::File (f));
            return;
        }
}

//==============================================================================
void KaraokeView::paint (juce::Graphics& g)
{
    g.fillAll (colours::base);
    auto r = getLocalBounds();
    auto header = r.removeFromTop (64);

    g.setColour (colours::panel);
    g.fillRect (header);
    auto logo = header.reduced (16, 14).removeFromLeft (36);
    g.drawImage (logoImage(), logo.toFloat(), juce::RectanglePlacement::centred);
    g.setColour (colours::text);
    g.setFont (fonts::ui (17.0f, fonts::Weight::bold));
    g.drawText (stage == Stage::empty ? juce::String ("Karaoke") : songName, header.withTrimmedLeft (64).withTrimmedRight (260),
                juce::Justification::centredLeft, true);

    if (stage == Stage::empty)
    {
        auto drop = r.reduced (60, 50).withTrimmedBottom (recentButtons.isEmpty() ? 0 : 120);
        g.setColour (draggingOver ? colours::pink : colours::line);
        g.drawRoundedRectangle (drop.toFloat(), 16.0f, 2.0f);
        g.setColour (colours::text);
        g.setFont (fonts::ui (24.0f, fonts::Weight::semibold));
        g.drawText ("Drop a song here", drop.withTrimmedBottom (drop.getHeight() / 2 - 10), juce::Justification::centredBottom);
        g.setColour (colours::dim);
        g.setFont (fonts::ui (15.0f));
        g.drawText ("or click Choose song. The vocals are taken out on your Mac, and the lyrics are found for you.",
                    drop.withTrimmedTop (drop.getHeight() / 2 + 10).withHeight (24), juce::Justification::centredTop);

        if (! newButtons.isEmpty())
        {
            g.setColour (colours::pink);
            g.setFont (fonts::caps());
            g.drawText ("NEW IN DOWNLOADS", drop.withTrimmedTop (drop.getHeight() / 2 + 40).withHeight (16), juce::Justification::centredTop);
        }

        if (! recentButtons.isEmpty())
        {
            g.setColour (colours::faint);
            g.setFont (fonts::caps());
            g.drawText ("SING AGAIN", getLocalBounds().withTrimmedTop (getHeight() - 150).reduced (60, 0).removeFromTop (20),
                        juce::Justification::centredLeft);
        }
    }
    else if (stage == Stage::preparing)
    {
        g.setColour (colours::text);
        g.setFont (fonts::ui (18.0f, fonts::Weight::semibold));
        g.drawText (prepareText, r.withSizeKeepingCentre (r.getWidth(), 40).translated (0, -50), juce::Justification::centred);
    }
    else
    {
        // The mic's input light, next to its menu.
        auto peak = inputLightFor (inputPeak);
        if (juce::Time::getMillisecondCounterHiRes() < clipUntil) peak = InputLight::clipping;
        auto dot = lightArea.toFloat().withSizeKeepingCentre (10.0f, 10.0f);
        g.setColour (peak == InputLight::clipping ? colours::record : peak == InputLight::hot ? colours::amber
                     : peak == InputLight::good ? colours::ok : colours::line);
        g.fillEllipse (dot);
    }

    if (status.isNotEmpty())
    {
        g.setColour (colours::dim);
        g.setFont (fonts::ui (13.5f));
        auto line = stage == Stage::ready ? getLocalBounds().withTrimmedBottom (112).removeFromBottom (26) : getLocalBounds().removeFromBottom (40);
        g.drawFittedText (status, line.reduced (24, 0), juce::Justification::centred, 2);
    }
}

void KaraokeView::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (64).reduced (16, 14);
    studioButton.setBounds (header.removeFromRight (90));
    header.removeFromRight (10);
    linkButton.setBounds (header.removeFromRight (140));
    header.removeFromRight (10);
    chooseButton.setBounds (header.removeFromRight (140));

    auto ready = stage == Stage::ready, preparingNow = stage == Stage::preparing;

    for (auto* c : std::initializer_list<juce::Component*> { &playButton, &recordButton, &exportButton, &position, &timeLabel, &micBox,
                                                             &hearYourself, &guide, &guideLabel, &matchButton, lyricsView.get() })
        c->setVisible (ready);

    for (auto* c : { &searchLyricsButton, &pasteLyricsButton })
        c->setVisible (ready);

    earlierButton.setVisible (ready && ! lyrics.empty());
    laterButton.setVisible (ready && ! lyrics.empty());
    cancelButton.setVisible (preparingNow);
    bar.setVisible (preparingNow);
    chooseButton.setEnabled (! preparingNow);
    linkButton.setEnabled (! preparingNow);

    if (preparingNow)
    {
        auto centre = r.withSizeKeepingCentre (juce::jmin (480, r.getWidth() - 80), 24);
        bar.setBounds (centre);
        cancelButton.setBounds (centre.translated (0, 48).withSizeKeepingCentre (100, 30));
    }

    if (stage == Stage::empty && ! newButtons.isEmpty())
    {
        auto drop = getLocalBounds().withTrimmedTop (64).reduced (60, 50).withTrimmedBottom (recentButtons.isEmpty() ? 0 : 120);
        auto row = drop.withTrimmedTop (drop.getHeight() / 2 + 60).removeFromTop (36).reduced (40, 0);
        auto w = juce::jmin (260, (row.getWidth() - 10 * (newButtons.size() - 1)) / newButtons.size());
        row = row.withSizeKeepingCentre (w * newButtons.size() + 10 * (newButtons.size() - 1), row.getHeight());

        for (auto* b : newButtons)
        {
            b->setBounds (row.removeFromLeft (w));
            row.removeFromLeft (10);
        }
    }

    if (stage == Stage::empty && ! recentButtons.isEmpty())
    {
        auto row = getLocalBounds().withTrimmedTop (getHeight() - 120).reduced (60, 0).removeFromTop (40);
        auto w = juce::jmin (220, (row.getWidth() - 10 * (recentButtons.size() - 1)) / recentButtons.size());

        for (auto* b : recentButtons)
        {
            b->setBounds (row.removeFromLeft (w));
            row.removeFromLeft (10);
        }
    }

    if (! ready)
        return;

    // Bottom: the controls, in two rows.
    auto controls = r.removeFromBottom (112).reduced (20, 12);
    auto top = controls.removeFromTop (40);
    playButton.setBounds (top.removeFromLeft (90));
    top.removeFromLeft (10);
    recordButton.setBounds (top.removeFromLeft (110));
    top.removeFromLeft (16);
    exportButton.setBounds (top.removeFromRight (100));
    top.removeFromRight (16);
    timeLabel.setBounds (top.removeFromRight (110));
    position.setBounds (top);

    controls.removeFromTop (10);
    auto bottom = controls.removeFromTop (34);
    micBox.setBounds (bottom.removeFromLeft (200));
    lightArea = bottom.removeFromLeft (26);
    bottom.removeFromLeft (10);
    hearYourself.setBounds (bottom.removeFromLeft (130));
    bottom.removeFromLeft (10);
    guideLabel.setBounds (bottom.removeFromLeft (100));
    guide.setBounds (bottom.removeFromLeft (160));
    matchButton.setBounds (bottom.removeFromRight (180));

    // Above the status line: lyrics tools, small, on the right.
    r.removeFromBottom (30);
    auto tools = r.removeFromBottom (30).reduced (20, 0);

    for (auto* b : { &pasteLyricsButton, &searchLyricsButton, &laterButton, &earlierButton })
        if (b->isVisible())
        {
            b->setBounds (tools.removeFromRight (120));
            tools.removeFromRight (8);
        }

    lyricsView->setBounds (r.reduced (20, 10));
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
   #endif
}

KaraokeWindow::~KaraokeWindow()
{
   #if JUCE_MAC
    if (juce::MenuBarModel::getMacMainMenu() == this)
        juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
}

void KaraokeWindow::closeButtonPressed()
{
    juce::JUCEApplication::getInstance()->systemRequestedQuit();
}

juce::PopupMenu KaraokeWindow::getMenuForIndex (int, const juce::String&)
{
    juce::PopupMenu m;
    m.addItem ("Choose Song...", [this] { content->chooseSong(); });
    m.addItem ("YouTube Link...", [this] { content->pasteLink(); });
    m.addItem ("Export", [this] { content->exportSong(); });
    m.addSeparator();
    m.addItem ("Restart Audio", [this] { app.restartAudio(); });
    m.addItem ("Setup...", [this] { if (app.openSetup) app.openSetup(); });
    m.addItem ("Switch to Studio", [this] { if (onSwitchToStudio) onSwitchToStudio(); });
    return m;
}
}
