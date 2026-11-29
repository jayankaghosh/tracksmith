#include "App.h"
#include "karaoke/Transliterate.h"

namespace ts::mobile
{
using namespace colours;
using fonts::Weight;

namespace
{
    /** Big lyrics: the line being sung, filled in as it's sung, with the next lines below. */
    class LyricsView : public juce::Component
    {
    public:
        explicit LyricsView (Host& h) : host (h)
        {
            search.onClick = [this] { askForSearch(); };
            letters.onClick = [this]
            {
                host.song().englishLetters = ! host.song().englishLetters;
                host.songChanged (false);
                update();
            };
            addChildComponent (search);
            addChildComponent (letters);
        }

        void update()
        {
            auto& s = host.song();
            auto hasLyrics = ! s.lyrics.empty();
            search.setVisible (true);
            search.setButtonText (hasLyrics ? "Other lyrics" : "Find lyrics");

            auto indic = std::any_of (s.lyrics.begin(), s.lyrics.end(), [] (const LyricLine& l) { return hasIndicLetters (l.text); });
            letters.setVisible (indic);
            letters.setButtonText (s.englishLetters ? "Original letters" : "English letters");
            resized();
            repaint();
        }

        void tick (double seconds)
        {
            auto& lines = host.song().lyrics;
            auto line = lineAt (lines, seconds);
            auto p = progressThrough (lines, line, seconds);

            if (line != current || std::abs (p - progress) > 0.01f)
            {
                current = line;
                progress = p;
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            auto& s = host.song();
            auto r = getLocalBounds().toFloat().reduced (20.0f, 0.0f).withTrimmedBottom (56.0f);

            if (s.lyrics.empty())
            {
                g.setColour (dim);
                g.setFont (fonts::ui (17.0f));
                g.drawFittedText ("No synced lyrics for this song yet.\nThe music is ready to sing over.", r.toNearestInt(), juce::Justification::centred, 3);
                return;
            }

            auto shown = [&] (int i) -> juce::String
            {
                if (! juce::isPositiveAndBelow (i, (int) s.lyrics.size()))
                    return {};

                auto t = s.lyrics[(size_t) i].text;
                return s.englishLetters && hasIndicLetters (t) ? inEnglishLetters (t) : t;
            };

            auto big = juce::jlimit (26.0f, 36.0f, r.getWidth() / 11.0f);
            auto centre = r.getCentreY() - big;

            // The line before, faded.
            g.setColour (faint);
            g.setFont (fonts::ui (18.0f, Weight::medium));
            g.drawFittedText (shown (current - 1), juce::Rectangle<float> (r.getX(), centre - 110.0f, r.getWidth(), 60.0f).toNearestInt(),
                              juce::Justification::centredBottom, 2);

            // The line being sung: white, with the sung part filled in violet-to-pink.
            auto now = shown (current >= 0 ? current : 0);
            auto box = juce::Rectangle<float> (r.getX(), centre - 40.0f, r.getWidth(), big * 3.2f);
            juce::GlyphArrangement glyphs;
            glyphs.addFittedText (fonts::ui (big, Weight::bold), now, box.getX(), box.getY(), box.getWidth(), box.getHeight(),
                                  juce::Justification::centred, 3, 0.9f);

            g.setColour (current >= 0 ? text : dim);
            glyphs.draw (g);

            if (current >= 0 && progress > 0.0f)
            {
                auto sung = juce::roundToInt (progress * (float) glyphs.getNumGlyphs());
                juce::Path path;

                for (int i = 0; i < juce::jmin (sung, glyphs.getNumGlyphs()); ++i)
                    glyphs.getGlyph (i).createPath (path);

                auto bounds = path.getBounds();
                juce::ColourGradient grad (accent.brighter (0.4f), bounds.getX(), 0, pink, bounds.getRight() + 1.0f, 0, false);
                g.setGradientFill (grad);
                g.fillPath (path);
            }

            // The next two lines.
            g.setFont (fonts::ui (20.0f, Weight::semibold));
            g.setColour (dim);
            g.drawFittedText (shown (current + 1), juce::Rectangle<float> (r.getX(), box.getBottom() + 4.0f, r.getWidth(), 60.0f).toNearestInt(),
                              juce::Justification::centredTop, 2);
            g.setColour (faint);
            g.setFont (fonts::ui (18.0f, Weight::medium));
            g.drawFittedText (shown (current + 2), juce::Rectangle<float> (r.getX(), box.getBottom() + 64.0f, r.getWidth(), 56.0f).toNearestInt(),
                              juce::Justification::centredTop, 2);
        }

        void resized() override
        {
            auto bottom = getLocalBounds().removeFromBottom (48).reduced (16, 4);
            if (letters.isVisible())
                letters.setBounds (bottom.removeFromLeft (bottom.getWidth() / 2).withTrimmedRight (6));
            search.setBounds (letters.isVisible() ? bottom.withTrimmedLeft (6) : bottom.withSizeKeepingCentre (180, bottom.getHeight()));
        }

    private:
        void askForSearch()
        {
            auto* w = new juce::AlertWindow ("Find lyrics", "Type the song's name and singer.", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("q", host.song().lyricsTitle.isNotEmpty() ? host.song().lyricsTitle + " " + host.song().lyricsArtist
                                                                         : host.song().name);
            w->addButton ("Search", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<LyricsView> safe (this);

            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
            {
                auto query = w->getTextEditorContents ("q").trim();

                if (result != 1 || query.isEmpty() || safe == nullptr)
                    return;

                auto& host = safe->host;
                auto copy = std::make_shared<Song> (host.song());
                host.runJob ("Lyrics", [copy, query] (Job& job) { return findLyrics (job, *copy, query); },
                             [safe, copy] (const juce::String& error)
                             {
                                 if (safe == nullptr)
                                     return;

                                 if (error.isNotEmpty())
                                     safe->host.toast (error);
                                 else
                                 {
                                     safe->host.song().lyrics = copy->lyrics;
                                     safe->host.song().lyricsTitle = copy->lyricsTitle;
                                     safe->host.song().lyricsArtist = copy->lyricsArtist;
                                     safe->host.songChanged (false);
                                     safe->host.toast ("Lyrics: " + copy->lyricsTitle + " - " + copy->lyricsArtist);
                                 }

                                 safe->update();
                             });
            }), true);
        }

        Host& host;
        int current = -1;
        float progress = 0.0f;
        PillButton search { "Find lyrics" }, letters { "English letters" };
    };

    /** Studio: the music and each take as a lane with its waveform and the playhead. */
    class TracksView : public juce::Component, private juce::ChangeListener
    {
    public:
        explicit TracksView (Host& h) : host (h) { formats.registerBasicFormats(); }
        ~TracksView() override { for (auto& t : thumbs) t->removeChangeListener (this); }

        void update()
        {
            for (auto& t : thumbs)
                t->removeChangeListener (this);

            thumbs.clear();
            auto& s = host.song();
            auto rate = s.sampleRate;
            auto add = [&] (const juce::File& f)
            {
                auto t = std::make_unique<juce::AudioThumbnail> (512, formats, cache);
                t->setSource (new juce::FileInputSource (f));
                t->addChangeListener (this);
                thumbs.push_back (std::move (t));
            };

            if (s.hasBacking())
                add (s.backingFile());

            for (auto& tr : s.tracks)
                add (s.fileOf (tr));

            juce::ignoreUnused (rate);
            repaint();
        }

        void tick (double seconds)
        {
            if (std::abs (seconds - shown) > 0.03)
            {
                shown = seconds;
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            auto& s = host.song();
            auto total = juce::jmax (10.0, s.duration(), shown + 2.0);
            auto r = getLocalBounds().reduced (12, 8);
            auto laneHeight = juce::jlimit (54, 90, thumbs.empty() ? 90 : r.getHeight() / juce::jmax (1, (int) thumbs.size()));
            size_t index = 0;

            auto lane = [&] (const juce::String& name, juce::Colour colour, double start, bool on)
            {
                auto area = r.removeFromTop (laneHeight).reduced (0, 3);
                g.setColour (raised);
                g.fillRoundedRectangle (area.toFloat(), 10.0f);

                if (index < thumbs.size())
                {
                    auto x0 = area.getX() + (int) (area.getWidth() * start / total);
                    auto len = thumbs[index]->getTotalLength();
                    auto w = (int) (area.getWidth() * len / total);
                    g.setColour (colour.withAlpha (on ? 0.85f : 0.25f));
                    thumbs[index]->drawChannel (g, { x0, area.getY() + 18, w, area.getHeight() - 20 }, 0.0, len, 0, 1.0f);
                }

                g.setColour (on ? text : faint);
                g.setFont (fonts::ui (13.0f, Weight::semibold));
                g.drawText (name, area.reduced (10, 2).removeFromTop (16), juce::Justification::centredLeft, true);
                ++index;
            };

            if (s.hasBacking())
                lane ("Music", teal, 0.0, true);

            for (size_t i = 0; i < s.tracks.size(); ++i)
                lane (s.tracks[i].name, trackColour ((int) i), s.tracks[i].start, s.tracks[i].on);

            if (index == 0)
            {
                g.setColour (dim);
                g.setFont (fonts::ui (16.0f));
                g.drawFittedText ("Press record to make your first take.\nAdd music or turn on the click in Mix.",
                                  getLocalBounds().reduced (24), juce::Justification::centred, 3);
            }

            auto x = 12.0f + (float) (getWidth() - 24) * (float) (shown / total);
            g.setColour (pink);
            g.fillRect (x - 1.0f, 4.0f, 2.0f, (float) getHeight() - 8.0f);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.getDistanceFromDragStart() < 10 && ! host.engine().isRecording())
            {
                auto total = juce::jmax (10.0, host.song().duration());
                host.engine().seek (total * (e.x - 12) / juce::jmax (1, getWidth() - 24));
            }
        }

    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }

        Host& host;
        juce::AudioFormatManager formats;
        juce::AudioThumbnailCache cache { 16 };
        std::vector<std::unique_ptr<juce::AudioThumbnail>> thumbs;
        double shown = 0.0;
    };

    /** The scrub bar: drag to move through the song. */
    class Scrubber : public juce::Component
    {
    public:
        explicit Scrubber (Host& h) : host (h) {}

        void set (double pos, double len) { position = pos; length = len; repaint(); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            auto bar = r.withHeight (6.0f).withCentre ({ r.getCentreX(), r.getY() + 12.0f }).reduced (6.0f, 0.0f);
            g.setColour (well);
            g.fillRoundedRectangle (bar, 3.0f);
            auto x = bar.getX() + bar.getWidth() * (float) (length > 0 ? juce::jlimit (0.0, 1.0, position / length) : 0.0);
            juce::ColourGradient grad (accent, bar.getX(), 0, pink, x + 1.0f, 0, false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (bar.withRight (x), 3.0f);
            g.setColour (text);
            g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ x, bar.getCentreY() }));

            g.setColour (dim);
            g.setFont (fonts::mono (13.0f));
            g.drawText (formatTime (position), r.withTrimmedTop (22.0f).reduced (6.0f, 0.0f), juce::Justification::topLeft);
            g.drawText (length > 0 ? formatTime (length) : juce::String(), r.withTrimmedTop (22.0f).reduced (6.0f, 0.0f), juce::Justification::topRight);
        }

        void mouseDown (const juce::MouseEvent& e) override { scrub (e); }
        void mouseDrag (const juce::MouseEvent& e) override { scrub (e); }

    private:
        void scrub (const juce::MouseEvent& e)
        {
            if (length <= 0.0 || host.engine().isRecording())
                return;

            host.engine().seek (length * juce::jlimit (0.0, 1.0, (e.x - 6.0) / juce::jmax (1.0, getWidth() - 12.0)));
        }

        Host& host;
        double position = 0.0, length = 0.0;
    };

    class SongScreen : public juce::Component, private juce::Timer
    {
    public:
        explicit SongScreen (Host& h) : host (h), lyrics (h), tracks (h), scrubber (h)
        {
            back.onClick = [this] { host.finishTake(); host.engine().pause(); host.showHome(); };
            share.onClick = [this] { exportSong(); };
            play.onClick = [this] { togglePlay(); };
            record.onClick = [this] { toggleRecord(); };
            mix.onClick = [this] { host.showSheet ("Mix and voices", makeVoicesPanel (host)); };
            hear.setClickingTogglesState (true);
            hear.setToggleState (host.engine().isMonitoring(), juce::dontSendNotification);
            hear.onClick = [this]
            {
                host.engine().setMonitoring (hear.getToggleState());
                hear.setColours (hear.getToggleState() ? accent : raised2, text);
                host.toast (hear.getToggleState() ? "You'll hear yourself (use headphones)" : "Your voice is only recorded, not played back");
            };
            hear.setColours (hear.getToggleState() ? accent : raised2, text);

            for (auto* c : std::initializer_list<juce::Component*> { &back, &share, &play, &record, &mix, &hear, &scrubber, &meter })
                addAndMakeVisible (c);

            addChildComponent (lyrics);
            addChildComponent (tracks);

            host.engine().onStoppedByItself = [this] (const juce::String& reason)
            {
                finishTake();
                host.toast (reason);
            };

            update();
            startTimerHz (30);
        }

        ~SongScreen() override
        {
            host.engine().onStoppedByItself = nullptr;
        }

        void update()
        {
            auto karaoke = host.song().isKaraoke();
            lyrics.setVisible (karaoke);
            tracks.setVisible (! karaoke);
            lyrics.update();
            tracks.update();
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (base);
            auto& s = host.song();

            auto glow = getLocalBounds().toFloat();
            juce::ColourGradient grad (indigo.withAlpha (0.35f), glow.getCentreX(), glow.getCentreY() * 0.7f,
                                       base.withAlpha (0.0f), glow.getCentreX(), glow.getBottom(), true);
            g.setGradientFill (grad);
            g.fillRect (glow);

            auto t = titleArea.toFloat();
            g.setColour (text);
            g.setFont (fonts::ui (18.0f, Weight::bold));
            auto heading = s.lyricsTitle.isNotEmpty() ? s.lyricsTitle : s.name;
            g.drawText (heading, t.removeFromTop (t.getHeight() * 0.55f), juce::Justification::bottomLeft, true);
            g.setColour (dim);
            g.setFont (fonts::ui (13.0f));
            g.drawText (s.lyricsArtist.isNotEmpty() ? s.lyricsArtist : (s.isKaraoke() ? "Karaoke" : "Recording"), t, juce::Justification::topLeft, true);

            if (host.engine().isRecording())
            {
                g.setColour (record_);
                g.setFont (fonts::caps (13.0f));
                g.drawText ("RECORDING  " + formatTime (host.engine().position()), recordLabel, juce::Justification::centred);
            }
        }

        void resized() override
        {
            auto r = safeInsets().subtractedFrom (getLocalBounds()).reduced (10, 6);
            auto top = r.removeFromTop (56);
            back.setBounds (top.removeFromLeft (48).reduced (2));
            share.setBounds (top.removeFromRight (48).reduced (2));
            titleArea = top.reduced (8, 2);

            auto bottom = r.removeFromBottom (190);
            meter.setBounds (bottom.removeFromTop (8).reduced (40, 0));
            bottom.removeFromTop (6);
            recordLabel = bottom.removeFromTop (20);
            scrubber.setBounds (bottom.removeFromTop (46).reduced (8, 0));
            bottom.removeFromTop (6);

            auto row = bottom.removeFromTop (96);
            auto w = row.getWidth() / 5;
            mix.setBounds (row.removeFromLeft (w).withSizeKeepingCentre (54, 54));
            hear.setBounds (row.removeFromRight (w).withSizeKeepingCentre (54, 54));
            play.setBounds (row.removeFromLeft (w + w / 2).withSizeKeepingCentre (68, 68));
            record.setBounds (row.withSizeKeepingCentre (86, 86));

            lyrics.setBounds (r);
            tracks.setBounds (r);
        }

    private:
        void timerCallback() override
        {
            auto& e = host.engine();
            auto pos = e.position();
            lyrics.tick (pos);
            tracks.tick (pos);
            scrubber.set (pos, juce::jmax (e.length(), host.song().isKaraoke() ? 0.0 : host.song().duration()));
            meter.push (e.takeInputPeak());

            play.setIcon (e.isPlaying() ? IconButton::Icon::pause : IconButton::Icon::play);
            record.setIcon (e.isRecording() ? IconButton::Icon::stop : IconButton::Icon::record);
            record.setColours (e.isRecording() ? record_ : record_.withAlpha (0.9f), text);

            if (e.isRecording() || wasRecording)
                repaint (recordLabel);

            wasRecording = e.isRecording();
        }

        void togglePlay()
        {
            auto& e = host.engine();

            if (e.isRecording())
            {
                finishTake();
                return;
            }

            if (e.isPlaying())
                e.pause();
            else
                host.withMic ([this] { host.engine().play(); });
        }

        void toggleRecord()
        {
            if (host.engine().isRecording())
            {
                finishTake();
                return;
            }

            host.withMic ([this]
            {
                auto& s = host.song();
                juce::String error;
                auto file = s.takesFolder().getChildFile (s.newTakeFileName());

                if (! host.engine().startRecording (file, error))
                    host.toast (error);
                else if (! tippedHeadphones)
                {
                    tippedHeadphones = true;
                    host.toast ("Recording. Headphones keep the music out of your take.");
                }
            });
        }

        void finishTake()
        {
            auto message = host.finishTake();

            if (message.isNotEmpty())
            {
                tracks.update();
                host.toast (message);
            }
        }

        void exportSong()
        {
            finishTake();
            host.engine().pause();
            auto& s = host.song();
            auto out = exportsFolder().getChildFile (juce::File::createLegalFileName (s.lyricsTitle.isNotEmpty() ? s.lyricsTitle : s.name) + ".mp3");
            auto copy = std::make_shared<Song> (s);
            juce::Component::SafePointer<SongScreen> safe (this);

            host.runJob ("Export", [copy, out] (Job& job) { return exportMp3 (job, *copy, out); },
                         [safe, out] (const juce::String& error)
                         {
                             if (safe == nullptr)
                                 return;

                             if (error.isNotEmpty())
                                 safe->host.toast (error);
                             else
                                 safe->offerShare (out);
                         });
        }

        void offerShare (const juce::File& mp3)
        {
            struct Done : Column
            {
                PillButton shareButton { "Share", true }, saveButton { "Save to phone" };
            };

            auto panel = std::make_unique<Done>();
            auto* p = panel.get();
            p->addHeading (mp3.getFileName() + "  ·  " + juce::File::descriptionOfSizeInBytes (mp3.getSize()));
            p->add (p->shareButton, 54);
            p->add (p->saveButton, 54);
            juce::Component::SafePointer<SongScreen> safe (this);

            p->shareButton.onClick = [safe, mp3]
            {
                if (safe != nullptr)
                    safe->sharer = juce::ContentSharer::shareFilesScoped ({ juce::URL (mp3) }, [safe] (bool ok, const juce::String& error)
                    {
                        if (! ok && error.isNotEmpty() && safe != nullptr)
                            safe->host.toast (error);
                    }, safe.getComponent());
            };

            p->saveButton.onClick = [safe, mp3]
            {
                if (safe == nullptr)
                    return;

                safe->chooser = std::make_unique<juce::FileChooser> ("Save the MP3", juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (mp3.getFileName()), "*.mp3");
                safe->chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                            [safe, mp3] (const juce::FileChooser& fc)
                {
                    auto url = fc.getURLResult();

                    if (safe == nullptr || url.isEmpty())
                        return;

                    auto doc = juce::AndroidDocument::fromDocument (url);
                    auto out = url.isLocalFile() ? url.getLocalFile().createOutputStream() : doc.createOutputStream();
                    juce::FileInputStream in (mp3);
                    auto ok = out != nullptr && in.openedOk() && out->writeFromInputStream (in, -1) == mp3.getSize();
                    safe->host.toast (ok ? "Saved." : "It couldn't be saved there.");
                });
            };

            host.showSheet ("Your song is ready", std::move (panel), 0.36f);
        }

        Host& host;
        LyricsView lyrics;
        TracksView tracks;
        Scrubber scrubber;
        LevelMeter meter;
        IconButton back { IconButton::Icon::back, juce::Colours::transparentBlack },
                   share { IconButton::Icon::share, raised2 },
                   play { IconButton::Icon::play, raised2 },
                   record { IconButton::Icon::record, colours::record },
                   mix { IconButton::Icon::sliders, raised2 },
                   hear { IconButton::Icon::mic, accent };
        juce::Rectangle<int> titleArea, recordLabel;
        bool wasRecording = false, tippedHeadphones = false;
        juce::ScopedMessageBox sharer;
        std::unique_ptr<juce::FileChooser> chooser;
        const juce::Colour record_ = colours::record;
    };
}

std::unique_ptr<juce::Component> makeSongScreen (Host& host)
{
    return std::make_unique<SongScreen> (host);
}
}
