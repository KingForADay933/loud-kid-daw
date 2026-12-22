// LKA Campus engine: inserts and instruments as the engine sees them (Spec 3, Spec 10). AGPLv3.
#pragma once
#include "Snapshot.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <optional>

namespace campus::engine
{
/** What a processor gets on each block besides its audio. */
struct ProcessContext
{
    juce::MidiBuffer* midi = nullptr;          // instruments: notes for this block (sample offsets)
    const float* const* sidechain = nullptr;   // stereo sidechain input (Spec 10), or nullptr
    bool playing = false;
    juce::int64 position = 0;                  // timeline sample of the block's first frame
    // The song's tempo and metre, for plug-ins that sync to it (Spec 11, "Tempo and transport").
    double bpm = 120.0, sampleRate = 48000.0;
    int beatsPerBar = 4;
};

/** An insert or instrument. It lives outside any one playback graph and is shared by the old and
    new graph across a swap, so its delay lines, envelopes and tails carry on (Spec 3, "No clicks
    on swap"). The engine creates it on the message thread through the ProcessorFactory, calls
    prepare() before it joins a graph, and frees it on the message thread.

    Built-ins (VStrip, Assembly, Honor Roll, Talent Show) and VST3 hosting (Spec 11) implement
    this in later pieces; the engine itself needs nothing from them but this interface. */
class Processor
{
public:
    virtual ~Processor() = default;

    /** Message thread, never while a graph that uses it is playing. */
    virtual void prepare (double sampleRate, int maxBlock) = 0;
    /** Audio thread. Stereo, in place. Must follow Spec 3's audio-thread rules. */
    virtual void process (float* const* channels, int numChannels, int numSamples, const ProcessContext&) noexcept = 0;
    /** Samples of delay this processor adds. The engine compensates every other path for it and
        rebuilds the graph when it changes (Spec 3). */
    virtual int latencySamples() const noexcept { return 0; }
    /** Message thread: a built-in parameter moved (Spec 1 params map), no rebuild. */
    virtual void setParameter (const juce::String& /*paramId*/, double /*value*/) {}
    /** Message thread: a parameter's default, for when undo takes it out of the saved map. */
    virtual std::optional<double> defaultValue (const juce::String& paramId) const
    {
        const int i = automationIndex (paramId);
        return i >= 0 ? std::optional<double> (automationRange (i).def) : std::nullopt;
    }
    /** Audio thread, on stop and locate: silence held notes and reset what must not carry over. */
    virtual void allNotesOff() noexcept {}
    /** Message thread: the insert's track is armed with an input, so a singer may hear it live
        (Spec 10, "VStrip while monitoring"). VStrip answers by skipping its limiter's lookahead
        and reporting 0 samples; the engine notices the latency change and rebuilds. */
    virtual void setLiveMonitoring (bool /*live*/) {}
    /** True when the processor reads ProcessContext::sidechain (Spec 10 sidechain picker). */
    virtual bool hasSidechainInput() const noexcept { return false; }
    // ---- Automation (Spec 18) ---------------------------------------------------------------
    /** A parameter a lane can drive: its id (as saved), name and value range. */
    struct AutoParam
    {
        juce::String id, name;
        autom::Range range;
    };
    /** Message thread: what the lane picker lists. Built-ins give real values (dB, ms) as their
        `params` map saves them; VST3 plug-ins give each automatable parameter as 0..1. */
    virtual std::vector<AutoParam> automatableParameters() const { return {}; }
    /** Message thread: the index setAutomatedValue takes for a parameter id, or -1. */
    virtual int automationIndex (const juce::String& /*paramId*/) const { return -1; }
    /** Message thread: one parameter's range, by index. */
    virtual autom::Range automationRange (int /*index*/) const { return {}; }
    /** Audio thread: a lane moved a parameter (same units as automatableParameters). Must not
        allocate or lock, and must not write to the song. */
    virtual void setAutomatedValue (int /*index*/, double /*value*/) noexcept {}
    /** True when the engine should call process() in 32-sample pieces while a parameter is
        automated (built-ins: Spec 18, "updated every 32 samples"). VST3 plug-ins get one value per
        block instead. */
    virtual bool automatesInSubBlocks() const noexcept { return false; }
    /** Message thread: a value as the plug-in shows it ("-6.0 dB"), or empty to use the range. */
    virtual juce::String automationText (int /*index*/, double /*value*/) const { return {}; }

    /** Message thread, before prepare(): export renders offline, faster than real time, so
        plug-ins that offer a better offline mode can use it (Spec 11, Spec 12). */
    virtual void setNonRealtime (bool /*offline*/) {}
};

/** Makes the processor for an insert or instrument, or nullptr when it cannot (an unknown type, a
    missing VST3). A missing processor passes audio through and adds no latency. Message thread. */
using ProcessorFactory = std::function<std::shared_ptr<Processor> (const InsertInfo&)>;
} // namespace campus::engine
