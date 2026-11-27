#include "PluginPanel.h"

namespace ts
{
namespace
{
    juce::String formatLabel (const juce::String& formatName)
    {
        return formatName.containsIgnoreCase ("AudioUnit") ? "AU" : formatName;
    }
}

//==============================================================================
class PluginScanJob::Job : public juce::ThreadPoolJob
{
public:
    explicit Job (PluginScanJob& o) : juce::ThreadPoolJob ("Plugin scan"), owner (o) {}

    JobStatus runJob() override
    {
        auto result = owner.catalogue.scan (owner.retry, [this] { return shouldExit(); }, [this] (const PluginCatalogue::Progress& p)
        {
            const juce::ScopedLock sl (owner.nameLock);
            owner.name = p.current;
            owner.fraction = p.fraction;
        });

        juce::MessageManager::callAsync ([o = &owner, result, flag = owner.alive]
        {
            if (*flag && o->onFinished)
                o->onFinished (result);
        });

        return jobHasFinished;
    }

private:
    PluginScanJob& owner;
};

PluginScanJob::PluginScanJob (PluginCatalogue& c) : catalogue (c) {}

PluginScanJob::~PluginScanJob()
{
    *alive = false;
    stop (5000);
}

void PluginScanJob::start (bool retrySkipped)
{
    if (isScanning())
        return;

    retry = retrySkipped;
    fraction = 0.0f;
    pool.addJob (new Job (*this), true);
}

void PluginScanJob::stop (int waitMs)
{
    pool.removeAllJobs (true, waitMs);
}

juce::String PluginScanJob::currentName() const
{
    const juce::ScopedLock sl (nameLock);
    return name;
}

//==============================================================================
class PluginBrowser::List : public juce::Component
{
public:
    explicit List (PluginBrowser& o) : owner (o) {}

    void setPlugins (juce::Array<juce::PluginDescription> p)
    {
        // Keep the selected plugin selected (and draggable) while the list grows during a scan.
        auto keep = juce::isPositiveAndBelow (selected, plugins.size()) ? plugins.getReference (selected).createIdentifierString() : juce::String();
        plugins = std::move (p);
        selected = -1;

        for (int i = 0; i < plugins.size(); ++i)
            if (plugins.getReference (i).createIdentifierString() == keep)
                selected = i;

        setSize (getWidth(), juce::jmax (1, plugins.size() * rowHeight + 8));
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < plugins.size(); ++i)
        {
            auto r = juce::Rectangle<int> (0, i * rowHeight, getWidth(), rowHeight);
            auto& d = plugins.getReference (i);

            if (i == selected)
            {
                g.setColour (colours::raised2);
                g.fillRoundedRectangle (r.reduced (6, 2).toFloat(), 6.0f);
            }

            auto text = r.reduced (14, 6);
            g.setColour (colours::text);
            g.setFont (fonts::ui (12.0f, fonts::Weight::medium));
            g.drawText (d.name, text.removeFromTop (text.getHeight() / 2), juce::Justification::centredLeft, true);
            g.setColour (colours::faint);
            g.setFont (fonts::ui (10.5f));
            g.drawText (d.manufacturerName + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + formatLabel (d.pluginFormatName),
                        text, juce::Justification::centredLeft, true);
        }
    }

    int rowAt (int y) const { auto i = y / rowHeight; return juce::isPositiveAndBelow (i, plugins.size()) ? i : -1; }

    void mouseDown (const juce::MouseEvent& e) override { selected = rowAt (e.y); repaint(); }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (auto i = rowAt (e.y); i >= 0 && owner.onAdd)
            owner.onAdd ("plugin:" + plugins.getReference (i).createIdentifierString());
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (selected < 0 || e.getDistanceFromDragStart() < 6)
            return;

        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! container->isDragAndDropActive())
            {
                if (owner.onDragStarted)
                    owner.onDragStarted();

                container->startDragging ("effect:plugin:" + plugins.getReference (selected).createIdentifierString(), this);
            }
    }

    static constexpr int rowHeight = 40;
    PluginBrowser& owner;
    juce::Array<juce::PluginDescription> plugins;
    int selected = -1;
};

PluginBrowser::PluginBrowser (PluginCatalogue& c, PluginScanJob& s) : catalogue (c), scanner (s)
{
    list = std::make_unique<List> (*this);
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (list.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);

    addAndMakeVisible (scanButton);
    scanButton.setWantsKeyboardFocus (false);
    scanButton.onClick = [this]
    {
        if (scanner.isScanning())             scanner.stop (500);
        else if (! canScan || canScan())      scanner.start (false);
        timerCallback();
    };

    addAndMakeVisible (manageButton);
    manageButton.setWantsKeyboardFocus (false);
    manageButton.onClick = [this] { if (onManage) onManage(); };

    addAndMakeVisible (search);
    search.setTextToShowWhenEmpty ("Search plugins", colours::faint);
    search.setFont (fonts::ui (12.0f));
    search.onTextChange = [this] { refresh(); };

    startTimerHz (4);
    refresh();
    timerCallback();
}

PluginBrowser::~PluginBrowser()
{
    viewport.setViewedComponent (nullptr, false);
}

void PluginBrowser::refresh()
{
    cached = catalogue.usableEffects();
    shownChangeCount = catalogue.changeCount();
    juce::Array<juce::PluginDescription> shown;
    auto filter = search.getText().trim();

    for (auto& d : cached)
        if (filter.isEmpty() || d.name.containsIgnoreCase (filter) || d.manufacturerName.containsIgnoreCase (filter))
            shown.add (d);

    list->setPlugins (shown);
    shownCount = cached.size();
    skippedCount = catalogue.skippedFiles().size();
    intelCount = catalogue.intelOnlyFiles().size();
    repaint();
}

void PluginBrowser::timerCallback()
{
    if (! isShowing())
        return;

    auto scanning = scanner.isScanning();
    scanButton.setEnabled (scanning || ! (canScan && ! canScan()));
    scanButton.setButtonText (scanning ? "Stop scanning" : shownCount > 0 ? "Scan again" : "Scan for plugins");
    scanButton.setColour (juce::TextButton::buttonColourId, scanning || shownCount > 0 ? colours::raised : colours::accent);

    auto newStatus = scanning ? "Checking " + scanner.currentName() + "  " + juce::String (juce::roundToInt (scanner.progress() * 100.0f)) + "%"
                              : juce::String();

    if (newStatus != status)
    {
        status = newStatus;
        repaint();
    }

    // Plugins appear as they are found, and once more when the scan ends.
    if (wasScanning != scanning || catalogue.changeCount() != shownChangeCount)
        refresh();

    wasScanning = scanning;
}

void PluginBrowser::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto top = r.removeFromTop (30);
    manageButton.setBounds (top.removeFromRight (80));
    top.removeFromRight (6);
    scanButton.setBounds (top);
    r.removeFromTop (26);
    search.setBounds (r.removeFromTop (28));
    r.removeFromTop (6);
    viewport.setBounds (r.withTrimmedLeft (-10).withTrimmedRight (-10));
    list->setSize (viewport.getWidth() - 8, list->getHeight());
}

void PluginBrowser::paint (juce::Graphics& g)
{
    auto line = getLocalBounds().reduced (12, 8).withTrimmedTop (34).withHeight (20);
    g.setFont (fonts::ui (11.0f));
    g.setColour (status.isNotEmpty() ? colours::accent.brighter (0.3f) : colours::faint);

    auto skipped = skippedCount, intel = intelCount;
    auto summary = status.isNotEmpty() ? status
                 : shownCount <= 0 ? juce::String ("Your VST3 and Audio Unit effects appear here once scanned.")
                 : juce::String (shownCount) + (shownCount == 1 ? " effect" : " effects")
                     + (skipped > 0 ? ", " + juce::String (skipped) + " skipped" : juce::String())
                     + (intel > 0 ? ", " + juce::String (intel) + " Intel-only" : juce::String());
    g.drawText (summary, line, juce::Justification::centredLeft, true);

    if (shownCount <= 0 && status.isEmpty())
    {
        g.setColour (colours::faint);
        g.drawFittedText ("Scanning opens each plugin in a separate helper, so one that crashes can't take Tracksmith down; "
                          "it is skipped instead. Double-click a plugin to add it, or drag it onto a track or the effects rack.",
                          viewport.getBounds().reduced (12, 10).withHeight (90), juce::Justification::topLeft, 6, 1.0f);
    }
}

//==============================================================================
PluginManagerPanel::PluginManagerPanel (PluginCatalogue& c, PluginScanJob& s) : catalogue (c), scanner (s)
{
    addAndMakeVisible (table);
    table.setColour (juce::ListBox::backgroundColourId, colours::well);
    table.setRowHeight (26);
    auto& header = table.getHeader();
    header.addColumn ("Name", 1, 260);
    header.addColumn ("Maker", 2, 160);
    header.addColumn ("Format", 3, 70);
    header.addColumn ("Status", 4, 240);

    for (auto* b : { &rescanButton, &retryButton, &hideButton, &addFolderButton, &foldersButton })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }

    rescanButton.onClick = [this] { scanner.start (false); };
    retryButton.onClick = [this] { scanner.start (true); };
    hideButton.setEnabled (false);
    hideButton.onClick = [this]
    {
        auto row = table.getSelectedRow();

        if (juce::isPositiveAndBelow (row, (int) rows.size()) && rows[(size_t) row].found)
        {
            auto& d = rows[(size_t) row].desc;
            catalogue.setHidden (d, ! catalogue.isHidden (d));
            reload();
            table.selectRow (row);
        }
    };

    addFolderButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add a folder to search for plugins", juce::File::getSpecialLocation (juce::File::userHomeDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
        {
            if (auto dir = fc.getResult(); dir.isDirectory())
            {
                catalogue.addFolder (dir);
                scanner.start (false);
            }
        });
    };

    foldersButton.onClick = [this]
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Extra folders (click to remove)");
        auto folders = catalogue.extraFolders();

        if (folders.isEmpty())
            m.addItem ("None yet: the standard plugin folders are always searched", false, false, [] {});

        for (auto& f : folders)
            m.addItem (f.getFullPathName(), [this, f] { catalogue.removeFolder (f); reload(); });

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (foldersButton));
    };

    setSize (820, 520);
    reload();
    startTimerHz (4);
}

PluginManagerPanel::~PluginManagerPanel() = default;

juce::DialogWindow* PluginManagerPanel::show (PluginCatalogue& c, PluginScanJob& s)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new PluginManagerPanel (c, s));
    o.dialogTitle = "Plugins";
    o.dialogBackgroundColour = colours::panel;
    o.useNativeTitleBar = true;
    o.resizable = true;
    return o.launchAsync();
}

void PluginManagerPanel::reload()
{
    rows.clear();

    for (auto& d : catalogue.allFound())
    {
        auto st = d.isInstrument ? juce::String ("Instrument (not used yet)")
                : catalogue.isHidden (d) ? juce::String ("Hidden from the Plugins tab") : juce::String ("Ready");
        rows.push_back ({ d.name, d.manufacturerName, formatLabel (d.pluginFormatName), st, d, true });
    }

    for (auto& f : catalogue.skippedFiles())
        rows.push_back ({ juce::File::isAbsolutePath (f) ? juce::File (f).getFileNameWithoutExtension() : f, {}, {},
                          "Failed or crashed while scanning: skipped", {}, false });

    for (auto& f : catalogue.intelOnlyFiles())
        rows.push_back ({ juce::File (f).getFileNameWithoutExtension(), {}, juce::File (f).getFileExtension().trimCharactersAtStart ("."),
                          "Intel-only, not supported", {}, false });

    table.updateContent();
    table.repaint();
}

void PluginManagerPanel::timerCallback()
{
    auto scanning = scanner.isScanning();
    rescanButton.setEnabled (! scanning);
    retryButton.setEnabled (! scanning && ! catalogue.skippedFiles().isEmpty());
    auto newStatus = scanning ? "Checking " + scanner.currentName() + "  " + juce::String (juce::roundToInt (scanner.progress() * 100.0f)) + "%"
                              : juce::String (catalogue.allFound().size()) + " plugins found";

    if (newStatus != status)
    {
        status = newStatus;
        repaint();
    }

    if (wasScanning && ! scanning)
        reload();

    wasScanning = scanning;
}

void PluginManagerPanel::selectedRowsChanged (int row)
{
    auto ok = juce::isPositiveAndBelow (row, (int) rows.size()) && rows[(size_t) row].found;
    hideButton.setEnabled (ok);
    hideButton.setButtonText (ok && catalogue.isHidden (rows[(size_t) row].desc) ? "Show" : "Hide");
}

void PluginManagerPanel::paintRowBackground (juce::Graphics& g, int row, int, int, bool selected)
{
    g.fillAll (selected ? colours::raised2 : row % 2 == 0 ? colours::well : colours::panel);
}

void PluginManagerPanel::paintCell (juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()))
        return;

    auto& r = rows[(size_t) row];
    auto text = column == 1 ? r.name : column == 2 ? r.maker : column == 3 ? r.format : r.status;
    auto problem = column == 4 && ! r.found;
    g.setColour (problem ? colours::meterHi : column == 1 ? colours::text : colours::dim);
    g.setFont (fonts::ui (12.0f, column == 1 ? fonts::Weight::medium : fonts::Weight::regular));
    g.drawText (text, 8, 0, w - 12, h, juce::Justification::centredLeft, true);
}

void PluginManagerPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto bottom = r.removeFromBottom (30);
    rescanButton.setBounds (bottom.removeFromLeft (90));
    bottom.removeFromLeft (6);
    retryButton.setBounds (bottom.removeFromLeft (140));
    bottom.removeFromLeft (6);
    hideButton.setBounds (bottom.removeFromLeft (70));
    foldersButton.setBounds (bottom.removeFromRight (80));
    bottom.removeFromRight (6);
    addFolderButton.setBounds (bottom.removeFromRight (110));
    r.removeFromBottom (10);
    r.removeFromTop (24);
    table.setBounds (r);
}

void PluginManagerPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (scanner.isScanning() ? colours::accent.brighter (0.3f) : colours::dim);
    g.setFont (fonts::ui (12.0f));
    g.drawText (status + ".  Plugins that fail or crash are skipped; Intel-only plugins can't run on this Mac.",
                getLocalBounds().reduced (12).removeFromTop (20), juce::Justification::centredLeft, true);
}

//==============================================================================
class PluginWindows::Window : public juce::DocumentWindow
{
public:
    Window (te::Plugin& p, std::function<void()> onClose)
        : juce::DocumentWindow (p.getName(), colours::panel, juce::DocumentWindow::closeButton), plugin (&p), closed (std::move (onClose))
    {
        auto* instance = dynamic_cast<te::ExternalPlugin&> (p).getAudioPluginInstance();
        juce::AudioProcessorEditor* editor = instance->createEditorIfNeeded();

        if (editor == nullptr)
            editor = new juce::GenericAudioProcessorEditor (*instance);

        setUsingNativeTitleBar (true);
        setContentOwned (editor, true);
        setResizable (editor->isResizable(), false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    ~Window() override
    {
        // The editor goes before the plugin can.
        clearContentComponent();
    }

    void closeButtonPressed() override
    {
        if (closed)
            juce::MessageManager::callAsync (closed);
    }

    void setOnClose (std::function<void()> f) { closed = std::move (f); }

    te::Plugin::Ptr plugin;

private:
    std::function<void()> closed;
};

PluginWindows::PluginWindows() = default;

PluginWindows::~PluginWindows()
{
    *alive = false;
    closeAll();
}

bool PluginWindows::open (te::Plugin& p)
{
    auto* ext = dynamic_cast<te::ExternalPlugin*> (&p);

    if (ext == nullptr || ext->getAudioPluginInstance() == nullptr)
        return false;

    auto id = p.itemID;

    if (auto it = windows.find (id); it != windows.end())
    {
        it->second->toFront (true);
        return true;
    }

    auto* created = new Window (p, {});
    windows[id].reset (created);
    created->setOnClose ([this, id, created, flag = alive]
    {
        // Only this window: after a song switch the same id can belong to another plugin.
        if (*flag)
            if (auto it = windows.find (id); it != windows.end() && it->second.get() == created)
                windows.erase (it);
    });
    startTimerHz (2);
    return true;
}

void PluginWindows::closeAll()
{
    windows.clear();
    stopTimer();
}

void PluginWindows::timerCallback()
{
    // A plugin that was removed (or undone away) takes its window with it.
    for (auto it = windows.begin(); it != windows.end();)
    {
        if (it->second->plugin->getOwnerList() == nullptr)
            it = windows.erase (it);
        else
            ++it;
    }

    if (windows.empty())
        stopTimer();
}
}
