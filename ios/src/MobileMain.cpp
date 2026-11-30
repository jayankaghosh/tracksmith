#include <JuceHeader.h>
#include "KaraokeScreen.h"
#include "RecordScreen.h"
#include "core/Permissions.h"

namespace ts::ios
{
/** The whole app: Karaoke and Record as two tabs at the bottom, sheets over them, and a toast for news. */
class Root : public juce::Component,
             private juce::Timer
{
public:
    explicit Root (MobileContext& c) : context (c), karaoke (c), record (c)
    {
        context.toast = [this] (const juce::String& s) { showToast (s); };
        context.showSheet = [this] (std::unique_ptr<juce::Component> s) { setSheet (std::move (s)); };

        addAndMakeVisible (karaoke);
        addChildComponent (record);

        for (auto* b : { &karaokeTab, &recordTab })
        {
            addAndMakeVisible (b);
            MobileLook::setKind (*b, "ghost");
            b->setRadioGroupId (1);
            b->setClickingTogglesState (true);
        }

        karaokeTab.setToggleState (true, juce::dontSendNotification);

        // iOS reports the safe area (notch, Dynamic Island) once the window is on screen.
        juce::Timer::callAfterDelay (300, [safe = juce::Component::SafePointer<Root> (this)] { if (safe != nullptr) safe->resized(); });
        karaokeTab.onClick = [this] { showTab (true); };
        recordTab.onClick = [this] { showTab (false); };
    }

    void keepEverythingSafe (bool stopRecording)
    {
        karaoke.keepEverythingSafe (stopRecording);
        record.keepEverythingSafe (stopRecording);
    }

    bool isRecording() const
    {
        return (karaoke.song() != nullptr && karaoke.song()->isRecording()) || (record.song() != nullptr && record.song()->isRecording());
    }

    void routeChanged (const Route& r)
    {
        if (karaoke.isVisible()) karaoke.routeChanged (r);
        else                     record.routeChanged (r);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::base);
        g.setColour (colours::line);
        g.fillRect (tabBar.withHeight (1));
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (toast.isEmpty())
            return;

        auto area = getLocalBounds().reduced (touch::gutter).withTrimmedBottom (tabBar.getHeight() + 8);
        auto font = type::ui (15.0f, type::Weight::medium);
        juce::AttributedString text;
        text.append (toast, font, colours::text);
        text.setJustification (juce::Justification::centred);
        juce::TextLayout layout;
        layout.createLayout (text, (float) area.getWidth() - 32.0f);
        auto box = area.removeFromBottom ((int) layout.getHeight() + 24);
        g.setColour (colours::raised2.withAlpha (0.97f));
        g.fillRoundedRectangle (box.toFloat(), 14.0f);
        g.setColour (colours::line2);
        g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 14.0f, 1.0f);
        layout.draw (g, box.reduced (16, 12).toFloat());
    }

    void resized() override
    {
        auto insets = safeArea();
        auto r = getLocalBounds();
        tabBar = r.removeFromBottom (58 + insets.getBottom());
        auto tabs = tabBar.withTrimmedBottom (insets.getBottom()).reduced (touch::gutter, 7);
        karaokeTab.setBounds (tabs.removeFromLeft (tabs.getWidth() / 2).reduced (4, 0));
        recordTab.setBounds (tabs.reduced (4, 0));

        for (auto* screen : { static_cast<juce::Component*> (&karaoke), static_cast<juce::Component*> (&record) })
        {
            screen->getProperties().set ("safeTop", insets.getTop());
            screen->setBounds (r);
            screen->resized();   // the insets may change while the size doesn't
            screen->repaint();
        }

        if (sheet != nullptr)
        {
            sheet->getProperties().set ("safeTop", insets.getTop());
            sheet->getProperties().set ("safeBottom", insets.getBottom());
            sheet->setBounds (getLocalBounds());
        }
    }

private:
    static juce::BorderSize<int> safeArea()
    {
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            return d->safeAreaInsets;
        return {};
    }

    void showTab (bool showKaraoke)
    {
        if (karaoke.isVisible() == showKaraoke)
            return;

        // One song uses the audio at a time: the screen in front.
        handOver (showKaraoke ? record.song() : karaoke.song(), showKaraoke ? karaoke.song() : record.song());
        karaoke.setVisible (showKaraoke);
        record.setVisible (! showKaraoke);
        routeChanged (context.audio.currentRoute());   // the mic may have changed while the other screen was in front
        setSheet (nullptr);
    }

    void setSheet (std::unique_ptr<juce::Component> s)
    {
        // Closing a sheet can come from inside it: let its click finish first.
        if (sheet != nullptr)
            juce::MessageManager::callAsync ([old = std::shared_ptr<juce::Component> (std::move (sheet))] {});

        sheet = std::move (s);

        if (sheet != nullptr)
        {
            addAndMakeVisible (*sheet);
            resized();
        }
    }

    void showToast (const juce::String& s)
    {
        toast = s;
        toastAt = juce::Time::getMillisecondCounterHiRes();
        startTimer (250);
        repaint();
    }

    void timerCallback() override
    {
        if (juce::Time::getMillisecondCounterHiRes() - toastAt > 4500.0)
        {
            toast = {};
            stopTimer();
            repaint();
        }
    }

    MobileContext& context;
    KaraokeScreen karaoke;
    RecordScreen record;
    juce::TextButton karaokeTab { "Karaoke" }, recordTab { "Record" };
    juce::Rectangle<int> tabBar;
    std::unique_ptr<juce::Component> sheet;
    juce::String toast;
    double toastAt = 0.0;
};

//==============================================================================
class MobileApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Tracksmith"; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }

    void initialise (const juce::String&) override
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "Tracksmith";
        options.filenameSuffix = "settings";
        options.folderName = "Tracksmith";
        options.osxLibrarySubFolder = "Application Support";   // without it JUCE stops on an assertion at launch
        properties.setStorageParameters (options);
        juce::LookAndFeel::setDefaultLookAndFeel (&look);

        // Ask for the microphone first, so the audio opens with it (iOS shows its own question once).
        requestMicrophonePermission ([this] (bool granted)
        {
            start();

            if (! granted)
                context->toast (microphoneAccessAdvice());
        });
    }

    void shutdown() override
    {
        if (root != nullptr)
            root->keepEverythingSafe (true);

        window = nullptr;
        root = nullptr;
        context = nullptr;
        engine = nullptr;
        properties.closeFiles();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    /** Going to the background: everything is saved. A take keeps recording (background audio), and is
        kept safe if iOS ends the app. */
    void suspended() override
    {
        if (root != nullptr)
            root->keepEverythingSafe (false);

        properties.saveIfNeeded();
    }

    void resumed() override
    {
        if (context != nullptr)
            audio.applyRecordingSettings();
    }

    void systemRequestedQuit() override { quit(); }

private:
    void start()
    {
        engine = createEngine ("Tracksmith");
        useShortBuffer();
        audio.applyRecordingSettings();

        context = std::make_unique<MobileContext> (MobileContext { *engine, audio, properties, {}, {} });
        root = std::make_unique<Root> (*context);

        // A call, Siri or an alarm takes the audio: stop and keep the take, save everything.
        audio.onInterruption = [this] (bool began) { if (began && root != nullptr) root->keepEverythingSafe (true); };
        audio.onRouteChanged = [this] (const Route& r) { if (root != nullptr) root->routeChanged (r); };
        audio.isRecording = [this] { return root != nullptr && root->isRecording(); };
        audio.onMediaServicesReset = [this]
        {
            if (root != nullptr) root->keepEverythingSafe (true);
            engine->getDeviceManager().deviceManager.restartLastAudioDevice();
            audio.applyRecordingSettings();
        };

        window = std::make_unique<juce::DocumentWindow> ("Tracksmith", colours::base, 0);
        window->setUsingNativeTitleBar (true);
        window->setContentNonOwned (root.get(), false);
        window->setFullScreen (true);
        window->setVisible (true);
    }

    /** 128 samples (2.7 ms at 48 kHz): iOS may round it to what the phone and headphones allow. */
    void useShortBuffer()
    {
        auto& dm = engine->getDeviceManager().deviceManager;
        auto setup = dm.getAudioDeviceSetup();

        if (auto* device = dm.getCurrentAudioDevice(); device != nullptr && setup.bufferSize != 128)
        {
            auto sizes = device->getAvailableBufferSizes();
            setup.bufferSize = sizes.contains (128) ? 128 : device->getDefaultBufferSize();
            dm.setAudioDeviceSetup (setup, true);
        }
    }

    juce::ApplicationProperties properties;
    MobileLook look;
    AudioSession audio;
    std::unique_ptr<te::Engine> engine;
    std::unique_ptr<MobileContext> context;
    std::unique_ptr<Root> root;
    std::unique_ptr<juce::DocumentWindow> window;
};
}

START_JUCE_APPLICATION (ts::ios::MobileApp)
