// LKA Campus: the plug-in list for slots. AGPLv3.
#include "PluginPicker.h"
#include "PluginHost.h"

namespace campus
{
using plugins::PluginHost;

namespace
{
juce::Font font (float size, bool bold = false) { return lkc::Fonts::body (size, bold); }

std::vector<juce::PluginDescription> listFor (bool instruments)
{
    auto* host = PluginHost::instance();
    if (host == nullptr) return {};
    return instruments ? host->getCatalog().instruments() : host->getCatalog().effects();
}
} // namespace

namespace pluginmenu
{
std::vector<PluginRef> addVst3Items (juce::PopupMenu& m, bool instruments, int firstId, int searchId)
{
    std::vector<PluginRef> refs;
    auto* host = PluginHost::instance();
    const auto all = listFor (instruments);
    const juce::String kind = instruments ? "instruments" : "effects";
    if (host == nullptr)
    {
        m.addItem (-1, "VST3 " + kind + " (plug-in hosting is off in this window)", false);
        return refs;
    }
    if (all.empty())
    {
        m.addItem (-1, host->isScanning() ? "Scanning for VST3 plug-ins..." : "No VST3 " + kind + " found (Options > Plug-ins)", false);
        return refs;
    }
    auto add = [&] (juce::PopupMenu& menu, const juce::PluginDescription& d, bool withVendor)
    {
        refs.push_back (plugins::refOf (d));
        menu.addItem (firstId + (int) refs.size() - 1, withVendor ? d.name + "  (" + d.manufacturerName + ")" : d.name);
    };

    // Recent: the last 10 used that this PC still has.
    juce::PopupMenu recent;
    for (auto& id : host->getCatalog().getRecent())
        for (auto& d : all)
            if (plugins::classIdOf (d) == id) { add (recent, d, true); break; }
    if (recent.getNumItems() > 0) m.addSubMenu ("Recent", recent);

    juce::String vendor;
    juce::PopupMenu sub;
    auto flush = [&]
    {
        if (sub.getNumItems() > 0) m.addSubMenu (vendor.isEmpty() ? juce::String ("(no vendor)") : vendor, sub);
        sub = {};
    };
    for (auto& d : all)
    {
        if (d.manufacturerName != vendor) { flush(); vendor = d.manufacturerName; }
        add (sub, d, false);
    }
    flush();
    m.addItem (searchId, "Search plug-ins...");
    return refs;
}

void noteUsed (const PluginRef& ref)
{
    if (auto* host = PluginHost::instance(); host != nullptr && ref.classId.isNotEmpty())
    {
        host->getCatalog().noteUsed (ref.classId);
        host->getCatalog().save();
    }
}
} // namespace pluginmenu

PluginPicker::PluginPicker (std::vector<std::pair<juce::String, juce::String>> b, bool inst,
                            std::function<void (const PluginChoice&)> chosen)
    : builtins (std::move (b)), instruments (inst), onChosen (std::move (chosen))
{
    search.setTextToShowWhenEmpty ("Search plug-ins", Pal::muted());
    search.addListener (this);
    search.setFont (font (14.0f));
    addAndMakeVisible (search);
    list.setModel (this);
    list.setRowHeight (24);
    list.setColour (juce::ListBox::backgroundColourId, Pal::surface());
    addAndMakeVisible (list);
    rebuild();
    setSize (360, 420);
}

void PluginPicker::show (juce::Component& anchor, juce::Rectangle<int> area,
                         std::vector<std::pair<juce::String, juce::String>> builtins, bool instruments,
                         std::function<void (const PluginChoice&)> onChosen)
{
    auto picker = std::make_unique<PluginPicker> (std::move (builtins), instruments, std::move (onChosen));
    auto* raw = picker.get();
    juce::CallOutBox::launchAsynchronously (std::move (picker), anchor.localAreaToGlobal (area), nullptr);
    raw->search.grabKeyboardFocus();
}

void PluginPicker::rebuild()
{
    rows.clear();
    const auto q = search.getText().trim();
    auto matches = [&] (const juce::String& a, const juce::String& b) { return q.isEmpty() || a.containsIgnoreCase (q) || b.containsIgnoreCase (q); };

    bool header = false;
    for (auto& [type, label] : builtins)
        if (matches (label, "Loud Kid Audio"))
        {
            if (! header) { rows.push_back ({ "Built-in", {}, {}, true }); header = true; }
            rows.push_back ({ label, "Loud Kid Audio", { type, {} } });
        }

    auto* host = PluginHost::instance();
    const auto all = listFor (instruments);
    if (host != nullptr && q.isEmpty())
    {
        header = false;
        for (auto& id : host->getCatalog().getRecent())
            for (auto& d : all)
                if (plugins::classIdOf (d) == id)
                {
                    if (! header) { rows.push_back ({ "Recent", {}, {}, true }); header = true; }
                    rows.push_back ({ d.name, d.manufacturerName, { {}, plugins::refOf (d) } });
                }
    }
    juce::String vendor = "\x01";
    for (auto& d : all)
    {
        if (! matches (d.name, d.manufacturerName)) continue;
        if (d.manufacturerName != vendor)
        {
            vendor = d.manufacturerName;
            rows.push_back ({ vendor.isEmpty() ? juce::String ("(no vendor)") : vendor, {}, {}, true });
        }
        rows.push_back ({ d.name, d.version.isNotEmpty() ? "v" + d.version : juce::String(), { {}, plugins::refOf (d) } });
    }
    if (host == nullptr)
        rows.push_back ({ "VST3 hosting is off in this window", {}, {}, true });
    else if (all.empty())
        rows.push_back ({ host->isScanning() ? "Scanning for VST3 plug-ins..." : "No VST3 plug-ins found yet", {}, {}, true });
    list.updateContent();
    list.repaint();
}

void PluginPicker::resized()
{
    auto r = getLocalBounds().reduced (8);
    search.setBounds (r.removeFromTop (28));
    r.removeFromTop (6);
    list.setBounds (r);
}

void PluginPicker::paint (juce::Graphics& g) { g.fillAll (Pal::surface()); }

void PluginPicker::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto& r = rows[(size_t) row];
    if (r.header)
    {
        g.setColour (Pal::muted());
        g.setFont (font (11.0f, true));
        g.drawText (r.label.toUpperCase(), 6, 0, w - 12, h, juce::Justification::bottomLeft);
        return;
    }
    if (selected)
    {
        g.setColour (Pal::raised());
        g.fillRoundedRectangle (2.0f, 1.0f, (float) w - 4.0f, (float) h - 2.0f, 4.0f);
    }
    g.setColour (Pal::text());
    g.setFont (font (14.0f));
    g.drawText (r.label, 14, 0, w - 120, h, juce::Justification::centredLeft, true);
    g.setColour (Pal::muted());
    g.setFont (font (11.0f));
    g.drawText (r.detail, w - 110, 0, 104, h, juce::Justification::centredRight, true);
}

void PluginPicker::textEditorReturnKeyPressed (juce::TextEditor&)
{
    for (int i = 0; i < (int) rows.size(); ++i)
        if (! rows[(size_t) i].header) { choose (i); return; }
}

void PluginPicker::choose (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size()) || rows[(size_t) row].header) return;
    const auto choice = rows[(size_t) row].choice;
    pluginmenu::noteUsed (choice.vst3);
    auto cb = onChosen;
    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();
    if (cb) cb (choice);
}
} // namespace campus
