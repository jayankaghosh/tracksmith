#include "App.h"
#include "MainComponent.h"

namespace ts::mobile
{
using namespace colours;
using fonts::Weight;

/** The progress ring over the screen while a job runs. */
class MainComponent::Working : public juce::Component, private juce::Timer
{
public:
    Working (const juce::String& t, Job::Work work, std::function<void (const juce::String&)> d) : title (t)
    {
        addAndMakeVisible (ring);
        cancel.onClick = [this] { if (job != nullptr) job->cancel(); cancel.setEnabled (false); };
        addAndMakeVisible (cancel);
        job = std::make_unique<Job> (t, std::move (work), std::move (d));
        startTimerHz (10);
        juce::Desktop::getInstance().setScreenSaverEnabled (false);   // keep the screen on: Android pauses apps when it goes off
    }

    ~Working() override
    {
        juce::Desktop::getInstance().setScreenSaverEnabled (true);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (base.withAlpha (0.96f));
        auto r = getLocalBounds().toFloat();
        juce::ColourGradient glow (indigo.withAlpha (0.5f), r.getCentreX(), r.getCentreY() - 60.0f, base.withAlpha (0.0f), r.getCentreX(), r.getBottom(), true);
        g.setGradientFill (glow);
        g.fillRect (r);

        g.setColour (text);
        g.setFont (fonts::ui (22.0f, Weight::bold));
        g.drawText (title, ring.getBounds().translated (0, -70).withHeight (40), juce::Justification::centred);
        g.setColour (dim);
        g.setFont (fonts::ui (16.0f));
        g.drawFittedText (status, ring.getBounds().translated (0, ring.getHeight() + 6).withHeight (60).reduced (10, 0), juce::Justification::centredTop, 3);
    }

    void resized() override
    {
        auto size = juce::jmin (getWidth() - 100, 240);
        ring.setBounds (juce::Rectangle<int> (size, size).withCentre (getLocalBounds().getCentre().translated (0, -40)));
        cancel.setBounds (juce::Rectangle<int> (160, 50).withCentre ({ getWidth() / 2, ring.getBottom() + 110 }));
    }

    std::unique_ptr<Job> job;

private:
    void timerCallback() override
    {
        if (job == nullptr)
            return;

        ring.setProgress (job->progress());

        if (auto s = job->status(); s != status)
        {
            status = s;
            repaint();
        }
    }

    juce::String title, status;
    ProgressRing ring;
    PillButton cancel { "Cancel" };
};

//==============================================================================
MainComponent::MainComponent()
{
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    setOpaque (true);
    addChildComponent (toaster);
    showHome();
}

MainComponent::~MainComponent()
{
    finishTake();
    working = nullptr;
    sheet = nullptr;
    screen = nullptr;
    engine_.close();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (base);
}

void MainComponent::resized()
{
    for (auto* c : std::initializer_list<juce::Component*> { screen.get(), sheet.get(), working.get() })
        if (c != nullptr)
            c->setBounds (getLocalBounds());

    auto safe = safeInsets().subtractedFrom (getLocalBounds());
    toaster.setBounds (safe.removeFromBottom (230).removeFromTop (70).reduced (24, 0));
}

void MainComponent::setScreen (std::unique_ptr<juce::Component> c)
{
    closeSheet();
    screen = std::move (c);
    addAndMakeVisible (*screen);
    screen->toBack();
    resized();
}

//==============================================================================
Song& MainComponent::song()
{
    jassert (current.has_value());
    return *current;
}

void MainComponent::songChanged (bool reload)
{
    if (! current)
        return;

    current->save();

    if (reload)
    {
        auto pos = engine_.position();
        engine_.load (*current);
        engine_.seek (pos);
    }
}

juce::String MainComponent::finishTake()
{
    auto r = engine_.stopRecording();

    if (! r || ! current)
        return {};

    Track t;
    t.file = r->file.getFileName();
    t.name = (current->isKaraoke() ? "Take " : "Track ") + juce::String ((int) current->tracks.size() + 1);
    t.start = r->start;
    t.volumeDb = current->voiceDb;
    t.chain = current->voiceChain;
    current->tracks.push_back (t);
    songChanged (true);
    engine_.seek (juce::jmax (0.0, r->start));
    return t.name + " saved (" + formatTime (r->seconds) + "). Mix has its level and effects.";
}

void MainComponent::showHome()
{
    finishTake();
    engine_.pause();
    engine_.unload();
    current.reset();
    setScreen (makeHomeScreen (*this));
}

void MainComponent::openSong (const juce::File& folder)
{
    auto s = Song::load (folder);

    if (! s)
    {
        toaster.show ("That song couldn't be opened.");
        return;
    }

    current = std::move (s);
    engine_.load (*current);
    setScreen (makeSongScreen (*this));
}

void MainComponent::newKaraoke()
{
    withMic ([this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Pick a song", juce::File(), "*.mp3;*.m4a;*.aac;*.wav;*.flac;*.ogg;*.opus");
        juce::Component::SafePointer<MainComponent> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            auto url = fc.getURLResult();

            if (safe == nullptr || url.isEmpty())
                return;

            auto displayName = displayNameOf (url);
            auto song = std::make_shared<Song>();
            song->name = juce::File::createFileWithoutCheckingPath (displayName).getFileNameWithoutExtension();
            song->folder = newSongFolder (song->name);
            song->kind = Song::Kind::karaoke;
            song->sampleRate = safe->engine_.sampleRate();
            song->voiceChain = makeChain ("Vocal");   // Studio's vocal chain

            auto picked = song->folder.getChildFile ("picked");

            if (auto error = copyFromUrl (url, picked); error.isNotEmpty())
            {
                song->folder.deleteRecursively();
                safe->toaster.show (error);
                return;
            }

            safe->runJob ("Getting it ready", [song, picked, displayName] (Job& job) { return prepareKaraoke (job, *song, picked, displayName); },
                          [safe, song] (const juce::String& error)
                          {
                              if (error.isNotEmpty())
                              {
                                  song->folder.deleteRecursively();

                                  if (safe != nullptr && error != "Stopped.")
                                      safe->toaster.show (error);

                                  return;
                              }

                              if (safe != nullptr)
                              {
                                  safe->openSong (song->folder);
                                  safe->toaster.show (song->lyrics.empty() ? "Ready. No synced lyrics found: tap Find lyrics to search."
                                                                         : "Ready, with lyrics. Put headphones on and press record.");
                              }
                          });
        });
    });
}

void MainComponent::newStudio()
{
    withMic ([this]
    {
        Song s;
        s.name = "Recording " + juce::Time::getCurrentTime().formatted ("%d %b %H.%M");
        s.folder = newSongFolder (s.name);
        s.kind = Song::Kind::studio;
        s.sampleRate = engine_.sampleRate();
        s.voiceChain = makeChain ("Vocal");
        s.click = true;

        if (! s.save())
        {
            toaster.show ("The phone's storage is full.");
            return;
        }

        openSong (s.folder);
        toaster.show ("Press record for your first track. Mix adds music, the click and effects.");
    });
}

//==============================================================================
void MainComponent::runJob (const juce::String& title, Job::Work work, std::function<void (const juce::String&)> done)
{
    juce::Component::SafePointer<MainComponent> safe (this);

    working = std::make_unique<Working> (title, std::move (work), [safe, done] (const juce::String& error)
    {
        if (safe != nullptr)
        {
            // The job is finished; it's let go after this callback returns.
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->working = nullptr; });

            if (safe->working != nullptr)
                safe->working->setVisible (false);
        }

        if (done)
            done (error);
    });

    addAndMakeVisible (*working);
    resized();
}

void MainComponent::showSheet (const juce::String& title, std::unique_ptr<juce::Component> content, float share)
{
    sheet = std::make_unique<Sheet> (title, std::move (content));
    sheet->share = share;
    juce::Component::SafePointer<MainComponent> safe (this);
    sheet->onClose = [safe] { if (safe != nullptr) safe->closeSheet(); };
    addAndMakeVisible (*sheet);
    toaster.toFront (false);
    resized();
}

void MainComponent::closeSheet()
{
    if (sheet == nullptr)
        return;

    // Closed from one of its own buttons: let it go once that click has finished.
    auto* old = sheet.release();
    old->setVisible (false);
    juce::MessageManager::callAsync ([old] { delete old; });
}

void MainComponent::withMic (std::function<void()> then)
{
    juce::Component::SafePointer<MainComponent> safe (this);

    juce::RuntimePermissions::request (juce::RuntimePermissions::recordAudio, [safe, then] (bool granted)
    {
        if (safe == nullptr)
            return;

        if (! granted)
        {
            safe->toaster.show ("Tracksmith needs the microphone to record you. Allow it in the phone's Settings > Apps > Tracksmith.");
            return;
        }

        auto wasOpen = safe->engine_.isOpen();

        if (auto error = safe->engine_.open(); error.isNotEmpty())
        {
            safe->toaster.show ("The audio couldn't start: " + error);
            return;
        }

        // The device's rate is known now: songs opened before it read their audio again.
        if (! wasOpen && safe->current)
            safe->engine_.load (*safe->current);

        if (then)
            then();
    });
}

bool MainComponent::back()
{
    if (working != nullptr)
        return true;   // a job is running: Cancel is the way out

    if (sheet != nullptr)
    {
        closeSheet();
        return true;
    }

    if (current)
    {
        showHome();
        return true;
    }

    return false;
}

void MainComponent::suspend()
{
    // Android may close the app at any time once it's in the background: the take is finished and saved now.
    auto message = finishTake();
    engine_.pause();
    engine_.close();

    if (message.isNotEmpty())
        toaster.show (message);
}

void MainComponent::resume()
{
    if (current && juce::RuntimePermissions::isGranted (juce::RuntimePermissions::recordAudio))
        withMic ({});
}
}
