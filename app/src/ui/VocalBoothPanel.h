// LKA Campus: the "Add vocal booth" panel (Spec 8). AGPLv3.
//
// One small card over the timeline. Create makes the vocal track, VStrip on the chosen preset,
// the input, arm and monitoring in one undo step (SongEditor::addVocalBooth). Buffer size here is
// the audio device's setting for the whole app (owner, 11 Dec 2026).
#pragma once
#include "CampusLook.h"
#include "TimelineState.h"

namespace campus
{
class VocalBoothPanel final : public juce::Component, private juce::Timer
{
public:
    explicit VocalBoothPanel (TimelineState&);
    ~VocalBoothPanel() override;

    /** Fills the fields from the song and the device; call before showing. */
    void prepare();
    /** Gives the track-name box the keys with the suggested name selected, so typing renames it. */
    void focusName();
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    /** Create or Cancel: the window hides the panel. The id is the new track (empty on Cancel). */
    std::function<void (const juce::String& trackId)> onClose;

    static constexpr int panelWidth = 460, panelHeight = 472;

private:
    void timerCallback() override;
    void create();
    void updateLatency();
    void reuseBoothChanged();

    TimelineState& state;
    juce::Label title, nameLabel, inputLabel, phonesLabel, phonesNote, presetLabel, bufferLabel, latency, monitorNote, boothNote;
    juce::TextEditor name;
    juce::ComboBox input, phones, preset, buffer;
    juce::ToggleButton directMonitor { "My interface's direct monitor is on" }, armNow { "Arm now" },
                       reuseBooth { "Add another vocal track on this booth" },
                       vpitchBox { "VPitch: live tuning while you record" };
    ChipButton createButton { "Create", Pal::pink() }, cancelButton { "Cancel" };
    juce::StringArray inputIds;
    juce::Array<int> bufferSizes;
    juce::String existingBoothId;
    bool hasCuePair = false;
};

/** VStrip's factory presets for the preset menu, in menu order: name, category, values as a
    params map (LoudKidCore ids, real values). */
struct VStripPresetInfo { juce::String name, category; juce::var params; };
const std::vector<VStripPresetInfo>& vstripPresets();
} // namespace campus
