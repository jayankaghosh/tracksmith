#pragma once

#include "Widgets.h"
#include "plugins/PluginCatalogue.h"

namespace ts
{
/** Runs a plugin scan on a background thread and reports back on the message thread. It runs as a
    thread-pool job because that is how Tracktion's scanner learns it should stop. */
class PluginScanJob
{
public:
    explicit PluginScanJob (PluginCatalogue&);
    ~PluginScanJob();

    void start (bool retrySkipped);
    /** Asks the scan to stop and waits a little; a plugin being scanned is allowed to finish. */
    void stop (int waitMs = 2000);
    bool isScanning() const                 { return pool.getNumJobs() > 0; }
    juce::String currentName() const;
    float progress() const                  { return fraction.load(); }

    /** Called on the message thread when a scan ends. */
    std::function<void (const PluginCatalogue::ScanResult&)> onFinished;

private:
    class Job;
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Plugin scan").withNumberOfThreads (1) };
    PluginCatalogue& catalogue;
    bool retry = false;
    std::atomic<float> fraction { 0.0f };
    juce::String name;
    juce::CriticalSection nameLock;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

/** The Plugins tab: scan, search and the usable effects. Double-click adds one to the selected
    track; drag one onto a track or into the effects rack. */
class PluginBrowser : public juce::Component,
                      private juce::Timer
{
public:
    PluginBrowser (PluginCatalogue&, PluginScanJob&);
    ~PluginBrowser() override;

    /** "plugin:<identifier>" */
    std::function<void (const juce::String&)> onAdd;
    std::function<void()> onDragStarted, onManage;
    /** False while scanning shouldn't start (during a recording). */
    std::function<bool()> canScan;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class List;
    void timerCallback() override;
    void refresh();

    PluginCatalogue& catalogue;
    PluginScanJob& scanner;
    juce::TextButton scanButton, manageButton { "Manage..." };
    juce::TextEditor search;
    std::unique_ptr<List> list;
    juce::Viewport viewport;
    juce::String status;
    juce::Array<juce::PluginDescription> cached;
    int shownCount = -1, shownChangeCount = -1, skippedCount = 0, intelCount = 0;
    bool wasScanning = false;
};

/** Plugin manager: everything found, what was skipped and why, Intel-only plugins, hidden
    plugins, extra folders, and rescanning. */
class PluginManagerPanel : public juce::Component,
                           private juce::TableListBoxModel,
                           private juce::Timer
{
public:
    PluginManagerPanel (PluginCatalogue&, PluginScanJob&);
    ~PluginManagerPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static juce::DialogWindow* show (PluginCatalogue&, PluginScanJob&);

private:
    struct Row { juce::String name, maker, format, status; juce::PluginDescription desc; bool found = false; };

    int getNumRows() override { return (int) rows.size(); }
    void paintRowBackground (juce::Graphics&, int row, int w, int h, bool selected) override;
    void paintCell (juce::Graphics&, int row, int column, int w, int h, bool selected) override;
    void selectedRowsChanged (int) override;
    void timerCallback() override;
    void reload();

    PluginCatalogue& catalogue;
    PluginScanJob& scanner;
    juce::TableListBox table { {}, this };
    juce::TextButton rescanButton { "Rescan" }, retryButton { "Try skipped again" }, hideButton { "Hide" },
                     addFolderButton { "Add folder..." }, foldersButton { "Folders" };
    std::vector<Row> rows;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String status;
    bool wasScanning = false;
};

/** Plugin editor windows, one per plugin, closed when the plugin goes away or the song closes. */
class PluginWindows : private juce::Timer
{
public:
    PluginWindows();
    ~PluginWindows() override;

    /** Opens (or brings forward) the plugin's own window. False if it isn't loaded. */
    bool open (te::Plugin&);
    void closeAll();

private:
    class Window;
    void timerCallback() override;
    std::map<te::EditItemID, std::unique_ptr<Window>> windows;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
}
