// LKA Campus: Options > Plug-ins (Spec 11): the folders scanned, the scan's progress with Skip,
// Rescan, and the blocked list with the reason and "Try again". AGPLv3.
#pragma once
#include "CampusLook.h"
#include "Tips.h"

namespace campus
{
class PluginsPanel final : public juce::Component, private juce::Timer, private juce::ListBoxModel
{
public:
    PluginsPanel();
    ~PluginsPanel() override;
    /** Opens it in its own window (one at a time). */
    static void show();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void refresh();

    juce::Label foldersLabel, blockedLabel, status;
    juce::TextEditor folders;
    juce::TextButton addFolder { "Add folder..." }, removeFolder { "Remove last" }, rescan { "Rescan" }, skip { "Skip" }, tryAgain { "Try again" };
    juce::ListBox blocked;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String lastText;
    juce::TooltipWindow tipWindow { this, tips::delayMs };   // its own window
};
} // namespace campus
