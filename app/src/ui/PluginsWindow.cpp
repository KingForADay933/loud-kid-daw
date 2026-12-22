// LKA Campus: Options > Plug-ins. AGPLv3.
#include "PluginsWindow.h"
#include "PluginHost.h"

namespace campus
{
using plugins::PluginHost;

namespace
{
juce::Font font (float size, bool bold = false) { return lkc::Fonts::body (size, bold); }

class PluginsWindow final : public juce::DocumentWindow
{
public:
    PluginsWindow() : juce::DocumentWindow ("Plug-ins", Pal::surface(), juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new PluginsPanel(), true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        open = this;
    }
    ~PluginsWindow() override { if (open == this) open = nullptr; }
    void closeButtonPressed() override
    {
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PluginsWindow> (this)] { delete sp.getComponent(); });
    }
    static inline PluginsWindow* open = nullptr;
};
} // namespace

void PluginsPanel::show()
{
    if (PluginsWindow::open != nullptr) { PluginsWindow::open->toFront (true); return; }
    new PluginsWindow();
}

PluginsPanel::PluginsPanel()
{
    for (auto* l : { &foldersLabel, &blockedLabel })
    {
        l->setFont (font (13.0f, true));
        l->setColour (juce::Label::textColourId, Pal::muted());
        addAndMakeVisible (*l);
    }
    foldersLabel.setText ("VST3 folders (the standard folder is always scanned)", juce::dontSendNotification);
    blockedLabel.setText ("Blocked plug-ins", juce::dontSendNotification);
    folders.setMultiLine (true);
    folders.setReadOnly (true);
    folders.setFont (font (13.0f));
    addAndMakeVisible (folders);
    status.setFont (font (13.0f));
    addAndMakeVisible (status);
    blocked.setModel (this);
    blocked.setRowHeight (24);
    blocked.setColour (juce::ListBox::backgroundColourId, juce::Colours::black);
    addAndMakeVisible (blocked);
    for (auto* b : { &addFolder, &removeFolder, &rescan, &skip, &tryAgain }) addAndMakeVisible (*b);
    addFolder.setTooltip ("Add another folder of VST3 plug-ins to scan");
    removeFolder.setTooltip ("Stop scanning the last folder in the list");
    rescan.setTooltip ("Look through the folders again for new or updated plug-ins");
    skip.setTooltip ("Skip the plug-in being scanned now (for one that hangs)");
    tryAgain.setTooltip ("Unblock the selected plug-in and scan it again");

    addFolder.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add a VST3 folder");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
        {
            auto* host = PluginHost::instance();
            if (host == nullptr || fc.getResult() == juce::File()) return;
            auto f = host->getCatalog().getExtraFolders();
            f.addIfNotAlreadyThere (fc.getResult().getFullPathName());
            host->getCatalog().setExtraFolders (f);
            host->getCatalog().save();
            host->startScan();
            refresh();
        });
    };
    removeFolder.onClick = [this]
    {
        if (auto* host = PluginHost::instance())
        {
            auto f = host->getCatalog().getExtraFolders();
            if (f.isEmpty()) return;
            f.remove (f.size() - 1);
            host->getCatalog().setExtraFolders (f);
            host->getCatalog().save();
            host->startScan();
            refresh();
        }
    };
    rescan.onClick = [this] { if (auto* h = PluginHost::instance()) h->startScan(); refresh(); };
    skip.onClick = [] { if (auto* h = PluginHost::instance()) h->skipScan(); };
    tryAgain.onClick = [this]
    {
        auto* host = PluginHost::instance();
        const int row = blocked.getSelectedRow();
        if (host == nullptr || ! juce::isPositiveAndBelow (row, (int) host->getCatalog().getBlocked().size())) return;
        const auto b = host->getCatalog().getBlocked()[(size_t) row];
        host->getCatalog().unblock (b.stamp.file, b.classId);
        host->getCatalog().save();
        host->startScan();
        refresh();
    };
    setSize (620, 460);
    refresh();
    startTimerHz (4);
}

PluginsPanel::~PluginsPanel() { stopTimer(); }

void PluginsPanel::timerCallback() { refresh(); }

void PluginsPanel::refresh()
{
    auto* host = PluginHost::instance();
    if (host == nullptr) { status.setText ("Plug-in hosting is off in this window.", juce::dontSendNotification); return; }
    auto& cat = host->getCatalog();
    juce::StringArray lines;
    for (auto& f : plugins::PluginCatalog::standardFolders()) lines.add (f + "  (standard)");
    lines.addArray (cat.getExtraFolders());
    folders.setText (lines.joinIntoString ("\n"), false);

    juce::String text;
    if (host->isScanning())
    {
        const auto p = host->getProgress();
        text << "Scanning " << juce::String (p.done + 1) << " of " << juce::String (p.total) << ": "
             << juce::File (p.file).getFileName() << (p.slow ? "  (a slow one, second try: 5 min limit)" : "  (in CampusScan, 30 s limit per file)");
    }
    else
    {
        text << juce::String ((int) cat.effects().size()) << " VST3 effects and " << juce::String ((int) cat.instruments().size())
             << " instruments found. Installed copies of VStrip, Assembly, Honor Roll and Talent Show are hidden: Campus has them built in.";
    }
    if (text != lastText) { status.setText (text, juce::dontSendNotification); lastText = text; }
    skip.setEnabled (host->isScanning());
    rescan.setEnabled (! host->isScanning());
    tryAgain.setEnabled (! cat.getBlocked().empty());
    blocked.updateContent();
    blocked.repaint();
}

int PluginsPanel::getNumRows()
{
    auto* host = PluginHost::instance();
    return host == nullptr ? 0 : (int) host->getCatalog().getBlocked().size();
}

void PluginsPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    auto* host = PluginHost::instance();
    if (host == nullptr || ! juce::isPositiveAndBelow (row, (int) host->getCatalog().getBlocked().size())) return;
    const auto& b = host->getCatalog().getBlocked()[(size_t) row];
    if (selected) { g.setColour (Pal::raised()); g.fillRect (0, 0, w, h); }
    g.setColour (Pal::text());
    g.setFont (font (13.0f));
    g.drawText (b.name.isNotEmpty() ? b.name : juce::File (b.stamp.file).getFileName(), 8, 0, w / 2, h, juce::Justification::centredLeft, true);
    g.setColour (Pal::tangerine());
    g.drawText (b.reason, w / 2, 0, w / 2 - 8, h, juce::Justification::centredRight, true);
}

void PluginsPanel::paint (juce::Graphics& g) { g.fillAll (Pal::surface()); }

void PluginsPanel::resized()
{
    auto r = getLocalBounds().reduced (16);
    foldersLabel.setBounds (r.removeFromTop (20));
    folders.setBounds (r.removeFromTop (80));
    r.removeFromTop (6);
    auto row = r.removeFromTop (28);
    addFolder.setBounds (row.removeFromLeft (120));
    row.removeFromLeft (6);
    removeFolder.setBounds (row.removeFromLeft (110));
    skip.setBounds (row.removeFromRight (70));
    row.removeFromRight (6);
    rescan.setBounds (row.removeFromRight (90));
    r.removeFromTop (8);
    status.setBounds (r.removeFromTop (40));
    r.removeFromTop (8);
    blockedLabel.setBounds (r.removeFromTop (20));
    auto bottom = r.removeFromBottom (28);
    tryAgain.setBounds (bottom.removeFromRight (110));
    r.removeFromBottom (6);
    blocked.setBounds (r);
}
} // namespace campus
