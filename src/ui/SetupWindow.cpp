#include "SetupWindow.h"
#include "Stage.h"
#include "core/Permissions.h"
#include "karaoke/SongDownload.h"
#include "video/Ffmpeg.h"
#include "video/FaceFinder.h"
#include "karaoke/VocalSeparator.h"
#include "karaoke/Transcriber.h"
#include "core/LinuxAudio.h"

namespace ts
{
namespace
{
    /** Work running in the background for one item, read by the window's timer. */
    struct Progress
    {
        std::atomic<float> fraction { -1.0f };   // -1 = working, no figure
        std::atomic<bool> done { false };
        juce::CriticalSection lock;
        juce::String message, error;

        void say (const juce::String& m)  { const juce::ScopedLock sl (lock); message = m; }
        void fail (const juce::String& e) { const juce::ScopedLock sl (lock); error = e; }
    };

    juce::String sha256Of (const juce::File& f)
    {
        return f.existsAsFile() ? juce::SHA256 (f).toHexString() : juce::String();
    }

    /** Downloads `url` to `target`, reporting progress; false (with the reason) if it fails. */
    bool download (const juce::String& url, const juce::File& target, Progress& p)
    {
        struct Listener : juce::URL::DownloadTaskListener
        {
            explicit Listener (Progress& pr) : shown (pr) {}
            void finished (juce::URL::DownloadTask*, bool ok) override { success = ok; finishedFlag = true; }
            void progress (juce::URL::DownloadTask*, juce::int64 got, juce::int64 total) override
            {
                if (total > 0) shown.fraction = (float) got / (float) total;
            }
            Progress& shown;
            std::atomic<bool> finishedFlag { false }, success { false };
        } listener (p);

        target.getParentDirectory().createDirectory();
        auto partial = target.getSiblingFile (target.getFileName() + ".part");
        partial.deleteFile();
        auto task = juce::URL (url).downloadToFile (partial, juce::URL::DownloadTaskOptions().withListener (&listener));

        if (task == nullptr)
        {
            p.fail ("Couldn't reach " + juce::URL (url).getDomain() + ". Check the internet connection.");
            return false;
        }

        while (! listener.finishedFlag)
            juce::Thread::sleep (100);

        if (! listener.success || task->hadError())
        {
            partial.deleteFile();
            p.fail ("The download from " + juce::URL (url).getDomain() + " didn't finish.");
            return false;
        }

        return partial.moveFileTo (target);
    }

    void runInBackground (std::shared_ptr<Progress> p, std::function<void (Progress&)> work)
    {
        std::thread ([p, work = std::move (work)]
        {
            try { work (*p); }
            catch (...) { p->fail ("Something went wrong."); }
            p->done = true;
        }).detach();
    }

    juce::File installedModel()
    {
        return toolsDir().getSiblingFile ("Models").getChildFile ("htdemucs_ft_vocals_fp16weights.onnx");
    }

   #if JUCE_MAC
    const juce::String thisComputer ("this Mac");
   #else
    const juce::String thisComputer ("this computer");
   #endif
}

//==============================================================================
struct SetupPanel::Item : juce::Component
{
    juce::String title, why, actionName, iconName;
    std::function<bool()> ready;
    std::function<juce::String()> blocked;          // why it can't be installed here (empty if it can)
    std::function<void (std::shared_ptr<Progress>)> install;
    std::shared_ptr<Progress> running;
    juce::TextButton button;
    juce::String note;

    Item (juce::String t, juce::String w, juce::String action, juce::String icon) : title (t), why (w), actionName (action), iconName (icon)
    {
        button.setButtonText (action);
        stage::style (button, "primary", "download");
        button.onClick = [this]
        {
            if (running != nullptr || install == nullptr) return;
            running = std::make_shared<Progress>();
            install (running);
        };
        addAndMakeVisible (button);
    }

    void update()
    {
        if (running != nullptr && running->done)
        {
            const juce::ScopedLock sl (running->lock);
            note = running->error;
            running = nullptr;
        }

        auto isReady = ready();
        auto why = blocked ? blocked() : juce::String();
        button.setVisible (! isReady && why.isEmpty());
        button.setEnabled (running == nullptr);
        button.setButtonText (running != nullptr ? "Installing..." : actionName);

        if (running != nullptr)
        {
            const juce::ScopedLock sl (running->lock);
            auto f = running->fraction.load();
            note = running->message + (f >= 0.0f ? "  " + juce::String (juce::roundToInt (f * 100.0f)) + "%" : juce::String());
        }
        else if (isReady)
        {
            note = {};
        }
        else if (why.isNotEmpty())
        {
            note = why;
        }

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto card = getLocalBounds().reduced (0, 6).toFloat();
        stage::paintGlass (g, card, 16.0f);
        auto r = card.reduced (18.0f, 14.0f).toNearestInt();
        auto isReady = ready();

        // A gradient badge with the item's icon.
        auto badge = r.removeFromLeft (52).withSizeKeepingCentre (52, 52).toFloat();
        if (isReady) g.setGradientFill (stage::brandGradient (badge));
        else         g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.fillRoundedRectangle (badge, 14.0f);
        stage::drawIcon (g, iconName, badge.reduced (15.0f), juce::Colours::white);
        r.removeFromLeft (16);
        r.removeFromRight (button.isVisible() ? 150 : 110);

        g.setColour (colours::text);
        g.setFont (fonts::ui (16.0f, fonts::Weight::semibold));
        g.drawText (title, r.removeFromTop (24), juce::Justification::centredLeft, true);
        g.setColour (colours::dim);
        g.setFont (fonts::ui (13.0f));
        g.drawFittedText (why, r.removeFromTop (36), juce::Justification::topLeft, 2);

        // Installing: a thin bar and what's happening. Otherwise any note (why it can't, what went wrong).
        if (running != nullptr)
        {
            auto f = running->fraction.load();
            auto bar = r.removeFromTop (6).toFloat();
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.fillRoundedRectangle (bar, 3.0f);
            g.setGradientFill (stage::brandGradient (bar));
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.04f, 1.0f, f < 0.0f ? 0.3f : f)), 3.0f);
            r.removeFromTop (4);
        }

        if (! isReady && note.isNotEmpty())
        {
            g.setColour (running != nullptr ? colours::text : colours::amber);
            g.setFont (fonts::ui (12.5f));
            g.drawText (note, r, juce::Justification::topLeft, true);
        }

        // The state, on the right.
        auto pill = card.reduced (18.0f, 0.0f).removeFromRight (96.0f).withSizeKeepingCentre (96.0f, 28.0f);

        if (isReady)
        {
            g.setColour (colours::ok.withAlpha (0.16f));
            g.fillRoundedRectangle (pill, 14.0f);
            stage::drawIcon (g, "check", pill.removeFromLeft (34.0f).reduced (9.0f, 7.0f), colours::ok);
            g.setColour (colours::ok);
            g.setFont (fonts::ui (13.0f, fonts::Weight::semibold));
            g.drawText ("Ready", pill.withTrimmedRight (12.0f), juce::Justification::centredLeft);
        }
    }

    void resized() override
    {
        button.setBounds (getLocalBounds().reduced (18, 0).removeFromRight (130).withSizeKeepingCentre (130, 40));
    }
};

//==============================================================================
SetupPanel::SetupPanel()
{
   #if JUCE_LINUX
    // 1. Linux has no microphone prompt; what matters is that the audio thread may run in real time.
    auto* realtime = items.add (new Item ("Real-time audio", "Lets recording run at the lowest latency without crackles.", "Check", "mic"));
    realtime->ready = [] { return realtimeAudioProblem().isEmpty(); };
    realtime->blocked = [] { return realtimeAudioProblem(); };
   #else
    // 1. The microphone: macOS asks once; after a "no" it can only be changed in System Settings.
    //    Windows never asks: its privacy settings either allow it or not.
    auto* mic = items.add (new Item ("Microphone access", "So Tracksmith can hear your microphone or audio interface.", "Allow", "mic"));
    mic->ready = [] { return hasMicrophonePermission(); };
    mic->install = [] (std::shared_ptr<Progress> p)
    {
        requestMicrophonePermission ([p] (bool granted)
        {
            if (! granted)
            {
                openMicrophoneSettings();
                p->fail (microphoneAccessAdvice());
            }
            p->done = true;
        });
    };
   #endif

    // 2. The vocal remover for karaoke (inside the app; fetched only if this copy lacks it).
    auto* model = items.add (new Item ("Vocal remover (for karaoke)", "Takes the singing out of a song, on " + thisComputer + ". About 170 MB.", "Install", "wave"));
    model->ready = [] { return VocalSeparator::isAvailable(); };
    model->blocked = [] { return TS_HAVE_ONNXRUNTIME ? juce::String() : juce::String ("This build doesn't include the vocal remover."); };
    model->install = [] (std::shared_ptr<Progress> p)
    {
        runInBackground (p, [] (Progress& pr)
        {
            pr.say ("Downloading the vocal model from Hugging Face...");
            auto target = installedModel();
            auto temp = target.getSiblingFile ("download.onnx");

            if (! download ("https://huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx/resolve/main/htdemucs_ft_vocals_fp16weights.onnx", temp, pr))
                return;

            pr.say ("Checking it...");

            if (sha256Of (temp) != "0cbe651f535415c9d26a7bb614f7d322dd5a080fa0298f2e50f478030a994dce")
            {
                temp.deleteFile();
                pr.fail ("The download didn't match the published file, so it was thrown away. Try again.");
                return;
            }

            temp.moveFileTo (target);
        });
    };

    // 3. yt-dlp, for YouTube links: through Homebrew when it's there (Mac), else yt-dlp's own build.
    auto* ytdlp = items.add (new Item ("YouTube links (yt-dlp)", "Lets you sing songs from a link (YouTube) in Karaoke mode. For personal use only.", "Install", "link"));
   #if JUCE_LINUX
    ytdlp->ready = [] { return findDownloader().has_value() && findFfmpeg().has_value(); };
    ytdlp->blocked = [] { return findFfmpeg() ? juce::String() : juce::String ("Needs ffmpeg first. Run: sudo apt install ffmpeg"); };
   #else
    ytdlp->ready = [] { return findDownloader().has_value(); };
   #endif
    ytdlp->install = [] (std::shared_ptr<Progress> p)
    {
        runInBackground (p, [] (Progress& pr)
        {
           #if JUCE_MAC
            for (auto brew : { "/opt/homebrew/bin/brew", "/usr/local/bin/brew" })
                if (juce::File (brew).existsAsFile())
                {
                    pr.say ("Installing with Homebrew (this can take a minute)...");
                    juce::ChildProcess process;

                    if (process.start (juce::StringArray { brew, "install", "yt-dlp" }, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
                    {
                        auto output = process.readAllProcessOutput();

                        if (findDownloader())
                            return;

                        pr.fail ("Homebrew couldn't install it: " + juce::StringArray::fromLines (output.trim()).joinIntoString (" ").getLastCharacters (160));
                        return;
                    }
                }
           #endif

            // yt-dlp's own build for this OS, checked against the checksums it publishes.
           #if JUCE_WINDOWS
            const juce::String asset ("yt-dlp.exe");
           #elif JUCE_MAC
            const juce::String asset ("yt-dlp_macos");
           #else
            const juce::String asset ("yt-dlp_linux");
           #endif
            pr.say ("Downloading yt-dlp from GitHub...");
            auto base = juce::String ("https://github.com/yt-dlp/yt-dlp/releases/latest/download/");
            auto target = installedDownloader();
            auto sums = toolsDir().getChildFile ("SHA2-256SUMS");

            if (! download (base + "SHA2-256SUMS", sums, pr) || ! download (base + asset, target, pr))
                return;

            juce::String expected;
            for (auto line : juce::StringArray::fromLines (sums.loadFileAsString()))
                if (line.trim().endsWith (" " + asset))
                    expected = line.upToFirstOccurrenceOf (" ", false, false).trim().toLowerCase();

            sums.deleteFile();

            if (expected.isEmpty() || sha256Of (target) != expected)
            {
                target.deleteFile();
                pr.fail ("The download didn't match yt-dlp's published checksum, so it was thrown away.");
                return;
            }

            target.setExecutePermission (true);
        });
    };

    // 4. Video tools: ffmpeg and ffprobe, through Homebrew on the Mac; Linux and Windows have their own one-line installs.
    auto* ffmpegItem = items.add (new Item ("Video tools (ffmpeg)", "Lets Video mode read, cut and export your videos.", "Install", "download"));
   #if JUCE_MAC
    ffmpegItem->ready = [] { return findFfmpeg().has_value() && findFfprobe().has_value(); };
   #else
    // Windows and Linux also need the face finder's model for Vertical's face follow (the Mac uses Vision).
    ffmpegItem->ready = [] { return findFfmpeg().has_value() && findFfprobe().has_value() && (FaceFinder::available() || ! TS_HAVE_ONNXRUNTIME); };
    ffmpegItem->blocked = [] () -> juce::String
    {
        if (findFfmpeg() && findFfprobe())
            return {};

       #if JUCE_LINUX
        return "Run: sudo apt install ffmpeg";
       #else
        return "Run: winget install Gyan.FFmpeg";
       #endif
    };
   #endif
    ffmpegItem->install = [] (std::shared_ptr<Progress> p)
    {
        runInBackground (p, [] (Progress& pr)
        {
           #if JUCE_MAC
            for (auto brew : { "/opt/homebrew/bin/brew", "/usr/local/bin/brew" })
                if (juce::File (brew).existsAsFile())
                {
                    pr.say ("Installing with Homebrew (this can take a few minutes)...");
                    juce::ChildProcess process;

                    if (process.start (juce::StringArray { brew, "install", "ffmpeg" }, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
                    {
                        auto output = process.readAllProcessOutput();

                        if (findFfmpeg() && findFfprobe())
                            return;

                        pr.fail ("Homebrew couldn't install it: " + juce::StringArray::fromLines (output.trim()).joinIntoString (" ").getLastCharacters (160));
                        return;
                    }
                }

            pr.fail ("Installing needs Homebrew (brew.sh). Install Homebrew, then press Install again.");
           #else
            // ffmpeg itself is installed with the line shown until it's there; this fetches the face model.
            pr.say ("Downloading the face finder from OpenCV...");
            auto target = installedFaceModel();
            auto temp = target.getSiblingFile ("download-faces.onnx");

            if (! download (faceModelUrl, temp, pr))
                return;

            if (sha256Of (temp) != faceModelSha256)
            {
                temp.deleteFile();
                pr.fail ("The download didn't match the published file, so it was thrown away. Try again.");
                return;
            }

            if (! temp.moveFileTo (target))
            {
                temp.deleteFile();
                pr.fail ("Tracksmith couldn't save the face finder. Try again.");
            }
           #endif
        });
    };

    // 5. Lyrics by listening: Whisper's multilingual model, for songs whose lyrics aren't online.
    auto* whisper = items.add (new Item ("Lyrics by listening (Whisper)",
                                         "Writes down the words for songs whose lyrics aren't online, such as Bengali songs. About 1.6 GB.", "Install", "lyrics"));
    whisper->ready = [] { return Transcriber::installedModel().existsAsFile(); };
    whisper->blocked = [] { return Transcriber::isBuiltIn() ? juce::String() : juce::String ("This build doesn't include lyrics by listening."); };
    whisper->install = [] (std::shared_ptr<Progress> p)
    {
        runInBackground (p, [] (Progress& pr)
        {
            pr.say ("Downloading Whisper's model from Hugging Face...");
            auto target = Transcriber::installedModel();
            auto temp = target.getSiblingFile ("download.bin");

            if (! download ("https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-large-v3-turbo.bin", temp, pr))
                return;

            pr.say ("Checking it...");

            // The file whose SHA-1 whisper.cpp publishes (4af2b29d7ec73d781377bfd1758ca957a807e941).
            if (sha256Of (temp) != "1fc70f774d38eb169993ac391eea357ef47c88757ef72ee5943879b7e8e2bc69")
            {
                temp.deleteFile();
                pr.fail ("The download didn't match the published file, so it was thrown away. Try again.");
                return;
            }

            temp.moveFileTo (target);
        });
    };

    for (auto* i : items)
        addAndMakeVisible (i);

    setLookAndFeel (&look);
    stage::style (doneButton, "primary", "check");
    addAndMakeVisible (doneButton);
    doneButton.onClick = [this] { if (onDone) onDone(); };
    setSize (680, 236 + items.size() * 104);
    refresh();
    startTimerHz (5);
}

SetupPanel::~SetupPanel() { setLookAndFeel (nullptr); }

bool SetupPanel::everythingReady()
{
   #if JUCE_LINUX
    return realtimeAudioProblem().isEmpty() && (VocalSeparator::isAvailable() || ! TS_HAVE_ONNXRUNTIME)
             && findDownloader().has_value() && findFfmpeg().has_value();
   #else
    return hasMicrophonePermission() && VocalSeparator::isAvailable() && findDownloader().has_value();
   #endif
}

void SetupPanel::timerCallback() { refresh(); }

void SetupPanel::refresh()
{
    for (auto* i : items)
        i->update();
}

void SetupPanel::paint (juce::Graphics& g)
{
    stage::paintBackdrop (g, getLocalBounds());
    auto r = getLocalBounds().reduced (32, 26);
    auto top = r.removeFromTop (96);

    auto logo = top.removeFromLeft (52).withSizeKeepingCentre (52, 52).toFloat();
    juce::DropShadow (colours::accent.withAlpha (0.6f), 20, {}).drawForRectangle (g, logo.toNearestInt());
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (logo, 13.0f);
        g.reduceClipRegion (clip);
        g.drawImage (logoImage(), logo, juce::RectanglePlacement::fillDestination);
    }
    top.removeFromLeft (18);

    int ready = 0;
    for (auto* i : items) ready += i->ready() ? 1 : 0;

    g.setColour (colours::text);
    g.setFont (fonts::ui (24.0f, fonts::Weight::bold));
    g.drawText (ready == items.size() ? "Tracksmith is ready" : "Get Tracksmith ready", top.removeFromTop (34), juce::Justification::bottomLeft);
    g.setColour (colours::dim);
    g.setFont (fonts::ui (13.5f));
    g.drawText (juce::String (ready) + " of " + juce::String (items.size()) + " ready on " + thisComputer + ". Install what's missing; it's all in the menu later.",
                top.removeFromTop (24), juce::Justification::centredLeft, true);

    auto bar = top.removeFromTop (16).withTrimmedTop (8).toFloat().withWidth (juce::jmin (360.0f, (float) top.getWidth()));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRoundedRectangle (bar, 4.0f);
    g.setGradientFill (stage::brandGradient (bar));
    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) ready / (float) juce::jmax (1, items.size())), 4.0f);
}

void SetupPanel::resized()
{
    auto r = getLocalBounds().reduced (32, 26);
    r.removeFromTop (110);
    doneButton.setBounds (r.removeFromBottom (44).removeFromRight (130));
    r.removeFromBottom (12);

    for (auto* i : items)
        i->setBounds (r.removeFromTop (104));
}

//==============================================================================
SetupWindow::SetupWindow() : juce::DocumentWindow ("Tracksmith Setup", colours::base, DocumentWindow::closeButton)
{
    auto* panel = new SetupPanel();
    panel->onDone = [this] { closeButtonPressed(); };
    setUsingNativeTitleBar (true);
    setContentOwned (panel, true);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
    toFront (true);
}

void SetupWindow::closeButtonPressed()
{
    if (onClosed)
        juce::MessageManager::callAsync ([cb = onClosed] { cb(); });
}
}
