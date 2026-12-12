// LKA Campus: the one list for an empty insert slot or an instrument slot (Spec 11, "Choosing a
// plug-in"): built-ins first, then VST3s grouped by vendor, a search box and a Recent group of the
// last 10 used. The full browser with tags is Phase 2. AGPLv3.
#pragma once
#include "CampusLook.h"
#include "Editor.h"

namespace campus
{
struct PluginChoice
{
    juce::String builtinType;   // "lka.vstrip" ... (empty for a VST3)
    PluginRef vst3;             // classId empty for a built-in
};

namespace pluginmenu
{
/** Adds the VST3 part of a slot menu: Recent, then a submenu per vendor, then "Search...".
    Item ids start at firstId; returns the choices in id order (index = id - firstId).
    searchId is the id of the "Search plug-ins..." item. */
std::vector<PluginRef> addVst3Items (juce::PopupMenu&, bool instruments, int firstId, int searchId);
/** Remembers a choice for the Recent group. */
void noteUsed (const PluginRef&);
} // namespace pluginmenu

/** The searchable list, shown in a call-out next to the slot. */
class PluginPicker final : public juce::Component, private juce::ListBoxModel, private juce::TextEditor::Listener
{
public:
    /** builtins: (type, label) shown first. */
    PluginPicker (std::vector<std::pair<juce::String, juce::String>> builtins, bool instruments,
                  std::function<void (const PluginChoice&)> onChosen);

    static void show (juce::Component& anchor, juce::Rectangle<int> area,
                      std::vector<std::pair<juce::String, juce::String>> builtins, bool instruments,
                      std::function<void (const PluginChoice&)> onChosen);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Row { juce::String label, detail; PluginChoice choice; bool header = false; };
    void rebuild();
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { choose (row); }
    void listBoxItemClicked (int row, const juce::MouseEvent&) override { choose (row); }
    void returnKeyPressed (int row) override { choose (row); }
    void textEditorTextChanged (juce::TextEditor&) override { rebuild(); }
    void textEditorReturnKeyPressed (juce::TextEditor&) override;
    void choose (int row);

    std::vector<std::pair<juce::String, juce::String>> builtins;
    bool instruments;
    std::function<void (const PluginChoice&)> onChosen;
    juce::TextEditor search;
    juce::ListBox list;
    std::vector<Row> rows;
};
} // namespace campus
