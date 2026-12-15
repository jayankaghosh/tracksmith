#pragma once

#include "AppContext.h"
#include "VideoLookPanel.h"
#include "VideoTimeline.h"
#include "Widgets.h"
#include "video/FrameSource.h"
#include "video/VideoExport.h"

namespace ts
{
/** Video mode: a camera video and its song together. The preview shows the picture as export makes it
    (cropped to the format, graded), the timeline lines up, trims and fades, the right panel sets the
    shape, the zoom on the face and the look. */
class VideoView : public juce::Component,
                  public juce::FileDragAndDropTarget,
                  private juce::ChangeListener,
                  private juce::Timer
{
public:
    explicit VideoView (AppContext&, const juce::File& library = videoLibraryDir());
    ~VideoView() override;

    /** A new project for `video`, with `song` (or none: the camera's sound). */
    void importVideo (const juce::File& video, const juce::File& song = {});
    void open (const juce::File& projectFolder);
    /** Back to the empty window (the project stays saved). */
    void newVideo();
    void chooseVideo();
    void chooseSong();
    void useCameraSound();
    void seek (double videoSeconds);

    VideoController& videoController() { return controller; }
    juce::File library() const { return libraryDir; }

    std::function<void()> onSwitchToStudio, onSwitchToKaraoke;
    /** The Export button: renders the song, then ffmpeg makes the MP4 in the background. */
    void startExport();

    /** The window came to the front: the song gets the audio interface; the video tools are looked for again. */
    void windowActivated();
    /** Where the open project is remembered between runs. */
    static constexpr const char* lastProjectKey = "lastVideoProject";

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragging = false; repaint(); }

private:
    class Preview;
    class Segmented;
    class PlayButton;
    class BigButton;
    class Stills;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    /** The second half of startExport, after the window has shown "Preparing the sound...". */
    void renderAndEncode();
    void cancelExport();
    void exportTick();
    void refresh();
    void refreshLook();
    void togglePlay();
    void showFrame (const juce::Image& source, double time);
    void stillsArrived();
    void askThumbnail();
    void render();
    void opened (juce::Result);
    void setPicking (bool);
    void markAt (juce::Point<float> inFrame);
    bool toolsReady() const { return hasTools; }

    AppContext& app;
    juce::File libraryDir;
    VideoController controller;
    std::unique_ptr<FrameSource> frames;   // streams while playing
    std::unique_ptr<Stills> stills;        // pictures while paused, off the message thread
    LookPreview look;
    LookParams shownParams;
    bool lookPending = false;
    double vignetteAt = 0;

    juce::Image source;          // the latest decoded frame (proxy size) and its time
    double sourceTime = -1, stillTime = -1;
    juce::String renderKey;
    bool wasPlaying = false, before = false, picking = false, hasTools = false, dragging = false, thumbWaiting = false;
    int ticks = 0;

    std::unique_ptr<Preview> preview;
    std::unique_ptr<Segmented> modes, shape;
    std::unique_ptr<PlayButton> playButton;
    std::unique_ptr<BigButton> exportButton;
    IconButton toStartButton { "Start", icons::toStart() };
    juce::TextButton beforeButton { "Hold for Before" }, pickButton { "Pick face" },
                     chooseButton { "Choose video" }, installButton { "Install video tools" };
    juce::ComboBox formatBox;
    juce::Slider zoom { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label timeLabel;
    VideoTimeline timeline;
    VideoLookPanel lookPanel;
    std::vector<VideoFormat> shownFormats;
    juce::Rectangle<int> topBar, side, stage, transportBox, faceRow;
    std::unique_ptr<juce::FileChooser> chooser;

    struct ExportJob
    {
        std::thread thread;
        std::atomic<bool> stop { false }, done { false };
        std::atomic<float> progress { 0 };
        ExportPlan plan;
        juce::File work, project;   // project: the folder it was started for
        juce::Result result = juce::Result::ok();
    };

    std::unique_ptr<ExportJob> exporting;
    double exportProgress = 0;
    juce::ProgressBar progressBar { exportProgress };
    juce::TextButton cancelButton { "Cancel" }, showButton {
       #if JUCE_MAC
        "Show in Finder"
       #elif JUCE_WINDOWS
        "Show in Explorer"
       #else
        "Show in Files"
       #endif
    };
    juce::String exportNote;   // what the last export did ("Saved as ..."), shown under the button
    juce::File exported;
};

/** The Video mode window, with its own small menu. */
class VideoWindow : public juce::DocumentWindow,
                    private juce::MenuBarModel
{
public:
    explicit VideoWindow (AppContext&);
    ~VideoWindow() override;

    VideoView& view() { return *content; }
    std::function<void()> onSwitchToStudio, onSwitchToKaraoke;
    /** The close button: Main decides whether that quits or just closes Video. */
    std::function<void()> onClose;

    void closeButtonPressed() override;
    void activeWindowStatusChanged() override;

private:
    juce::StringArray getMenuBarNames() override { return { "Video" }; }
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override;
    void menuItemSelected (int, int) override {}

    AppContext& app;
    VideoView* content;
};
}
