// LKA Campus: VStrip, Assembly and Honor Roll as engine inserts (Spec 10, "Compiling the LKA
// processors in"). AGPLv3.
//
// PluginInsert wraps the product's own juce::AudioProcessor (its processing code, built from the
// pinned loud-kid-audio source) and gives the engine the Processor interface. Parameters are
// saved in the insert's `params` map (Spec 2) by their LoudKidCore ids, as real values (dB, ms),
// not 0-1. When the user moves a control in the product's editor, onUserChange reports it so
// the mixer can write it to the song as an undoable command.
#pragma once
#include "Processor.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace campus
{
class PluginInsert final : public engine::Processor,
                           private juce::AudioProcessorParameter::Listener
{
public:
    PluginInsert (std::unique_ptr<juce::AudioProcessor>, juce::AudioProcessorValueTreeState&,
                  const engine::InsertInfo&, std::function<void (bool)> setLive = {});
    ~PluginInsert() override;

    void prepare (double sampleRate, int maxBlock) override;
    void process (float* const* channels, int numChannels, int numSamples, const engine::ProcessContext&) noexcept override;
    int latencySamples() const noexcept override { return processor->getLatencySamples(); }
    void setParameter (const juce::String& paramId, double value) override;
    void setLiveMonitoring (bool live) override { if (setLive) setLive (live); }

    juce::AudioProcessor& getAudioProcessor() noexcept { return *processor; }
    /** Every parameter that differs from its default, as real values (what the song saves). */
    juce::var getChangedParams() const;

    /** Message thread: the user moved a parameter in the editor (paramId, real value). */
    std::function<void (const juce::String&, double)> onUserChange;
    /** Message thread: a drag started (true) or ended (false), for one undo step per drag. */
    std::function<void (bool)> onUserGesture;

private:
    void parameterValueChanged (int index, float newValue) override;
    void parameterGestureChanged (int index, bool starting) override;

    std::unique_ptr<juce::AudioProcessor> processor;
    juce::AudioProcessorValueTreeState& state;
    std::function<void (bool)> setLive;
    juce::MidiBuffer midi;
    int preparedBlock = 0;
    bool applying = false;   // a change from the song, not the user
};

/** VStrip, Assembly, Honor Roll or Duck for this insert, or nullptr for another type. */
std::shared_ptr<engine::Processor> makeBuiltinInsert (const engine::InsertInfo&);

/** "VStrip", "Assembly", "Honor Roll", "Talent Show", "Duck", or the type itself. */
juce::String builtinName (const juce::String& type);
/** The insert types the empty-slot menu offers, in order (VST3 joins with Spec 11). */
juce::StringArray builtinInsertTypes();
} // namespace campus
