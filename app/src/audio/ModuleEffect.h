// LKA Campus: Reverb, Delay and the single-module effects after them (Spec 25). AGPLv3.
//
// One LoudKidCore module (ReverbModule, DelayModule) with its own parameters, so PluginInsert can
// run it like VStrip: saved as a readable map (Spec 2), automatable by name (Spec 18), 0 samples
// of latency. It also holds what Spec 25's shared window needs: presets, A/B and Compare.
//
// The modules pass the voice through and add the effect on top. On an FX bus that would double
// the voice, so each effect has "Wet only": the voice is taken out and the send sets the level.
#pragma once
#include <LoudKidCore/chain/Module.h>
#include <LoudKidCore/presets/PresetManager.h>
#include <map>
#include <optional>

namespace campus
{
/** What a built-in effect is: its type, module, presets, and which controls Simple shows. */
struct EffectDef
{
    const char* type;                    // InsertType, "lka.reverb"
    lkc::ModuleInfo info;                // kind, parameter prefix ("verb"), name
    std::vector<const char*> simple;     // parameter names after the prefix, in order
    std::vector<const char*> advanced;   // every control, in order
    const std::vector<lkc::FactoryPreset>& (*presets)();
    void (*addParameters) (juce::AudioProcessorValueTreeState::ParameterLayout&, const lkc::ModuleInfo&);
    std::unique_ptr<lkc::Module> (*make) (const lkc::ModuleInfo&, juce::AudioProcessorValueTreeState&);

    juce::String id (const char* name) const { return lkc::Module::paramId (info, name); }
};
/** The effect with this insert type, or nullptr. */
const EffectDef* findEffect (const juce::String& type);

class ModuleEffect final : public juce::AudioProcessor
{
public:
    explicit ModuleEffect (const EffectDef&);

    const EffectDef& getDef() const noexcept { return def; }
    lkc::Module& getModule() noexcept { return *module; }
    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts; }
    juce::String id (const char* name) const { return def.id (name); }

    // ---- presets, A/B, Compare (message thread) -------------------------------------------
    /** The sound: every parameter by name (after the prefix) but Wet only, which belongs to where
        the effect sits, not to its sound. */
    using Values = std::map<juce::String, float>;
    Values getValues() const;
    /** Sets every value (missing ones go to their defaults) as one gesture: one undo step. */
    void apply (const Values&);

    struct Preset { juce::String name, mode, description; Values values; juce::File file; };
    /** Factory presets, then the user's own. */
    const std::vector<Preset>& getPresets() const { return presets; }
    void refreshPresets();
    void loadPreset (const Preset&);
    /** Saves the current sound as a readable .lkapreset file. The name becomes the file's name. */
    juce::Result savePreset (const juce::String& name);
    juce::File presetFile (const juce::String& name) const;
    static std::optional<Preset> readPreset (const juce::File&, const EffectDef&);
    /** Documents/Loud Kid Audio/Campus/Presets/<Effect>. */
    static juce::File standardPresetFolder (const EffectDef&);
    void setPresetFolder (const juce::File& f) { folder = f; refreshPresets(); }
    const juce::File& getPresetFolder() const { return folder; }

    /** "Vocal Plate", "Vocal Plate (edited)", or "Custom". */
    juce::String getPresetTitle() const;
    /** Looks at the current values again (call it regularly while a window is open). */
    void updatePresetTitle();
    bool isEdited() const { return edited; }

    /** A/B: two sounds to flip between. The other slot starts as a copy of this one. */
    int getSlot() const noexcept { return slot; }
    void setSlot (int);
    /** Compare: on = the preset as it was loaded, off = back to your edits. */
    bool isComparing() const noexcept { return comparing; }
    void setComparing (bool);

    // ---- window state kept while the song is open -------------------------------------------
    bool advancedView = false;           // Spec 25, question 81: opens in Simple

    /** Output peak since the last call, linear. */
    float takePeak (int channel) noexcept { return peaks[(size_t) channel].exchange (0.0f); }

    // ---- juce::AudioProcessor -----------------------------------------------------------------
    const juce::String getName() const override { return def.info.displayName; }
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    double getTailLengthSeconds() const override { return 15.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override;   // app/src/ui/EffectEditor.cpp
    bool hasEditor() const override { return true; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}        // the song saves the params map
    void setStateInformation (const void*, int) override {}

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout (const EffectDef&);
    bool same (const Values&, const Values&) const;
    Values withDefaults (const Values&) const;

    const EffectDef& def;
    juce::AudioProcessorValueTreeState apvts;
    std::unique_ptr<lkc::Module> module;
    std::atomic<float>* wetOnly = nullptr;
    juce::SmoothedValue<float> dryOut;   // 0 = the voice passes, 1 = taken out
    juce::AudioBuffer<float> dry;
    bool primed = false;
    std::array<std::atomic<float>, 2> peaks {};

    juce::File folder;
    std::vector<Preset> presets;
    juce::String presetName;             // the last preset loaded or matched
    Values reference, lastSeen;
    bool edited = false, comparing = false;
    Values beforeCompare;
    int slot = 0;
    std::array<std::optional<Values>, 2> slots;
};
} // namespace campus
