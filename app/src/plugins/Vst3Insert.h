// LKA Campus: a VST3 effect or instrument inside the engine (Spec 11, "Running a plug-in"). AGPLv3.
//
// Wraps a juce::AudioPluginInstance in the engine's Processor interface. Created, prepared and
// freed on the message thread (the engine does this through the ProcessorFactory); processed on
// the audio thread with buffers allocated in prepare().
//
//   - Bus layout: stereo first, then mono (fed the sum of left and right, copied back to both).
//     A plug-in that takes neither passes audio through and says why (getProblem()).
//   - Extra outputs are on but not heard: some plug-ins write to every output, on or off.
//   - A side-chain input bus, when the plug-in has one, is fed the strip's sidechain (Spec 10).
//   - Tempo, metre, play state and position reach the plug-in through its AudioPlayHead.
//   - NaN or infinite output: that block is silenced and the plug-in is bypassed until the user
//     turns it back on (hasBadOutput(), turnBackOn()).
//   - State: the plug-in's own bytes, untouched (getState(); Spec 2 writes them to Plugins/).
#pragma once
#include "Processor.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace campus::plugins
{
class Vst3Insert final : public engine::Processor,
                         private juce::AudioPlayHead,
                         private juce::AudioProcessorListener
{
public:
    Vst3Insert (std::unique_ptr<juce::AudioPluginInstance>, bool isInstrument);
    ~Vst3Insert() override;

    /** Loads the plug-in for an insert and restores its saved state. Message thread. Returns
        nullptr (and says why) when it cannot be loaded. */
    static std::shared_ptr<Vst3Insert> create (juce::AudioPluginFormat&, const juce::PluginDescription&,
                                               const engine::InsertInfo&, bool isInstrument, juce::String& error);

    void prepare (double sampleRate, int maxBlock) override;
    void process (float* const* channels, int numChannels, int numSamples, const engine::ProcessContext&) noexcept override;
    int latencySamples() const noexcept override { return layoutOk ? instance->getLatencySamples() : 0; }
    void allNotesOff() noexcept override { notesOff.store (true); }
    bool hasSidechainInput() const noexcept override { return sidechainChannels > 0; }
    void setNonRealtime (bool offline) override { instance->setNonRealtime (offline); }

    // Automation (Spec 18): the plug-in's automatable parameters as 0..1, one value per block
    // (JUCE hands it to the plug-in with the next process call).
    std::vector<AutoParam> automatableParameters() const override;
    int automationIndex (const juce::String& id) const override;
    autom::Range automationRange (int index) const override;
    void setAutomatedValue (int index, double value) noexcept override;
    juce::String automationText (int index, double value) const override;

    juce::AudioPluginInstance& getInstance() noexcept { return *instance; }
    juce::String getName() const { return instance->getName(); }

    /** The plug-in's own state bytes. Message thread. */
    juce::MemoryBlock getState() const;
    /** "Bypassed: bad output" (Spec 11). */
    bool hasBadOutput() const noexcept { return badOutput.load(); }
    void turnBackOn() noexcept { badOutput.store (false); }
    /** Why it passes audio through instead of processing (empty when it is fine). */
    juce::String getProblem() const { return problem; }
    /** How long its last block took, in milliseconds (the CPU hint names the slowest). */
    double getLastBlockMs() const noexcept { return lastBlockMs.load(); }
    /** Its slowest block since the last call, in milliseconds, and starts over (the slow plug-in
        hint, Spec 11). Message thread. */
    double takePeakBlockMs() noexcept { return peakBlockMs.exchange (0.0); }

    /** Message thread: the user finished a change in the plug-in's window, so its state should
        be written to the song. */
    std::function<void()> onEdited;
    /** Message thread: the user grabbed (0), moved (1) or let go of (2) a parameter in the
        plug-in's own window, for writing automation (Spec 18). */
    std::function<void (const juce::String& paramId, double value, int phase)> onParamTouched;

    /** Every live VST3, for the slow-plug-in hint. Message thread. */
    static std::vector<std::shared_ptr<Vst3Insert>> live();

private:
    juce::Optional<PositionInfo> getPosition() const override;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override;
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override;
    void touched (int parameterIndex, double value, int phase);
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override;
    bool chooseLayout();

    std::unique_ptr<juce::AudioPluginInstance> instance;
    const bool instrument;
    bool layoutOk = false, monoIn = false, monoOut = false;
    int mainIn = 0, mainOut = 2, sidechainChannels = 0, totalChannels = 2;
    juce::String problem;
    juce::AudioBuffer<float> scratch;
    juce::MidiBuffer midi;
    int preparedBlock = 0;
    int markerNumber = 0;
    std::atomic<bool> badOutput { false }, notesOff { false };
    std::atomic<double> lastBlockMs { 0.0 }, peakBlockMs { 0.0 };
    engine::ProcessContext current;   // audio thread: the block being processed (for the play head)
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::vector<juce::AudioProcessorParameter*> automatable;
};

/** The engine's factory: Campus's built-ins, plus VST3s found through the catalog. A VST3 the
    catalog does not know (not installed on this PC) gets no processor: its slot passes audio
    through and keeps its state (Spec 2). Message thread. */
class PluginCatalog;
engine::ProcessorFactory withVst3 (engine::ProcessorFactory builtins, PluginCatalog&, juce::AudioPluginFormat&);
} // namespace campus::plugins
