// LKA Campus: VST3 plug-ins in the engine. AGPLv3.
#include "Vst3Insert.h"
#include "CrashMarker.h"
#include "PluginCatalog.h"
#include "Model.h"

namespace campus::plugins
{
namespace
{
/** A hosted parameter's id as saved in a lane: the plug-in's own parameter id. */
juce::String automationIdOf (juce::AudioProcessorParameter* p)
{
    if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (p)) return h->getParameterID();
    return juce::String (p->getParameterIndex());
}
} // namespace

namespace
{
juce::CriticalSection& registryLock() { static juce::CriticalSection l; return l; }
std::vector<std::weak_ptr<Vst3Insert>>& registry() { static std::vector<std::weak_ptr<Vst3Insert>> r; return r; }
} // namespace

Vst3Insert::Vst3Insert (std::unique_ptr<juce::AudioPluginInstance> p, bool isInstrument)
    : instance (std::move (p)), instrument (isInstrument)
{
    layoutOk = chooseLayout();
    instance->setPlayHead (this);
    instance->addListener (this);
    markerNumber = CrashMarker::get().registerName (instance->getName());
    for (auto* param : instance->getParameters())
        if (param->isAutomatable())
            automatable.push_back (param);
}

std::vector<engine::Processor::AutoParam> Vst3Insert::automatableParameters() const
{
    std::vector<AutoParam> out;
    for (int i = 0; i < (int) automatable.size(); ++i)
        out.push_back ({ automationIdOf (automatable[(size_t) i]), automatable[(size_t) i]->getName (64), automationRange (i) });
    return out;
}

int Vst3Insert::automationIndex (const juce::String& id) const
{
    for (int i = 0; i < (int) automatable.size(); ++i)
        if (automationIdOf (automatable[(size_t) i]) == id) return i;
    return -1;
}

autom::Range Vst3Insert::automationRange (int i) const
{
    autom::Range r;   // 0..1, as VST3 hosts see every parameter
    if (! juce::isPositiveAndBelow (i, (int) automatable.size())) return r;
    auto* p = automatable[(size_t) i];
    r.def = p->getDefaultValue();
    r.unit = p->getLabel();
    if (p->isBoolean()) r.scale = autom::Range::Scale::toggle;
    else if (const int steps = p->getNumSteps(); steps > 1 && steps <= 128 && p->isDiscrete())
        r.interval = 1.0 / (steps - 1);
    return r;
}

void Vst3Insert::setAutomatedValue (int i, double v) noexcept
{
    if (juce::isPositiveAndBelow (i, (int) automatable.size()))
        automatable[(size_t) i]->setValue ((float) juce::jlimit (0.0, 1.0, v));
}

juce::String Vst3Insert::automationText (int i, double v) const
{
    if (! juce::isPositiveAndBelow (i, (int) automatable.size())) return {};
    auto* p = automatable[(size_t) i];
    auto t = p->getText ((float) v, 32);
    if (p->getLabel().isNotEmpty() && ! t.endsWith (p->getLabel())) t << " " << p->getLabel();
    return t;
}

Vst3Insert::~Vst3Insert()
{
    alive->store (false);
    instance->removeListener (this);
    instance->setPlayHead (nullptr);
    instance->releaseResources();
}

std::shared_ptr<Vst3Insert> Vst3Insert::create (juce::AudioPluginFormat& format, const juce::PluginDescription& desc,
                                                const engine::InsertInfo& info, bool isInstrument, juce::String& error)
{
    const CrashMarker::Loading marker (desc.name);
    auto inst = format.createInstanceFromDescription (desc, 48000.0, 512, error);
    if (inst == nullptr)
    {
        if (error.isEmpty()) error = "could not load " + desc.name;
        return nullptr;
    }
    if (info.state != nullptr && info.state->getSize() > 0)
        inst->setStateInformation (info.state->getData(), (int) info.state->getSize());
    auto p = std::make_shared<Vst3Insert> (std::move (inst), isInstrument);
    const juce::ScopedLock sl (registryLock());
    std::erase_if (registry(), [] (auto& w) { return w.expired(); });
    registry().push_back (p);
    return p;
}

std::vector<std::shared_ptr<Vst3Insert>> Vst3Insert::live()
{
    const juce::ScopedLock sl (registryLock());
    std::vector<std::shared_ptr<Vst3Insert>> out;
    for (auto& w : registry())
        if (auto p = w.lock()) out.push_back (p);
    return out;
}

bool Vst3Insert::chooseLayout()
{
    // Spec 11: stereo first, then mono. A side-chain input (the second input bus) is turned on in
    // the main bus's width when the plug-in allows it. The track hears only the main output, but
    // the extra outputs are on too: a plug-in is told an output that is off has no memory (null
    // channels), and Omnisphere writes to all 9 of its outputs regardless, which crashed Campus.
    // They stay off only when the plug-in refuses them.
    const int inBuses = instance->getBusCount (true), outBuses = instance->getBusCount (false);
    if (outBuses < 1) { problem = "has no audio output"; return false; }

    auto tryLayout = [&] (const juce::AudioChannelSet& main, bool withSidechain, bool withExtraOuts) -> bool
    {
        juce::AudioProcessor::BusesLayout l;
        for (int b = 0; b < inBuses; ++b)
        {
            if (b == 0 && ! instrument) l.inputBuses.add (main);
            else if (b == 1 && withSidechain) l.inputBuses.add (main);
            else l.inputBuses.add (juce::AudioChannelSet::disabled());
        }
        for (int b = 0; b < outBuses; ++b)
            l.outputBuses.add (b == 0 ? main : withExtraOuts ? instance->getBus (false, b)->getLastEnabledLayout()
                                                             : juce::AudioChannelSet::disabled());
        return instance->setBusesLayout (l);
    };

    for (auto set : { juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono() })
    {
        const bool canSidechain = ! instrument && inBuses > 1;
        const auto trySidechain = [&] (bool extraOuts) { return (canSidechain && tryLayout (set, true, extraOuts)) || tryLayout (set, false, extraOuts); };
        if ((outBuses > 1 && trySidechain (true)) || trySidechain (false))
        {
            const int width = set.size();
            mainIn = instrument || inBuses == 0 ? 0 : width;
            mainOut = width;
            monoIn = mainIn == 1;
            monoOut = mainOut == 1;
            sidechainChannels = canSidechain && instance->getBus (true, 1) != nullptr && instance->getBus (true, 1)->isEnabled()
                                    ? instance->getBus (true, 1)->getNumberOfChannels() : 0;
            totalChannels = juce::jmax (instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels(), 2);
            return true;
        }
    }
    problem = "takes neither mono nor stereo, so it cannot go on this track";
    return false;
}

void Vst3Insert::prepare (double sampleRate, int maxBlock)
{
    instance->setRateAndBufferSizeDetails (sampleRate, maxBlock);
    instance->prepareToPlay (sampleRate, maxBlock);
    scratch.setSize (totalChannels, maxBlock, false, true, false);
    midi.ensureSize (8192);
    preparedBlock = maxBlock;
}

void Vst3Insert::process (float* const* channels, int numChannels, int n, const engine::ProcessContext& ctx) noexcept
{
    if (! layoutOk || n <= 0 || n > preparedBlock || numChannels < 2 || badOutput.load (std::memory_order_relaxed))
        return;   // passes audio through, as a missing plug-in does
    juce::ScopedNoDenormals noDenormals;
    const auto started = juce::Time::getHighResolutionTicks();
    current = ctx;

    // The buffer the plug-in gets, at this block's length. Never allocates: prepare() made room for
    // the longest block. (A second AudioBuffer pointing at it would, from 32 channels up.)
    scratch.setSize (totalChannels, n, false, false, true);

    // Main input, then the sidechain right after it (JUCE orders channels bus by bus).
    float* const* s = scratch.getArrayOfWritePointers();
    for (int c = 0; c < totalChannels; ++c)
        juce::FloatVectorOperations::clear (s[c], n);
    if (monoIn)
    {
        juce::FloatVectorOperations::copyWithMultiply (s[0], channels[0], 0.5f, n);
        juce::FloatVectorOperations::addWithMultiply (s[0], channels[1], 0.5f, n);
    }
    else
    {
        for (int c = 0; c < mainIn; ++c)
            juce::FloatVectorOperations::copy (s[c], channels[c], n);
    }
    if (sidechainChannels > 0 && ctx.sidechain != nullptr)
    {
        if (sidechainChannels == 1)
        {
            juce::FloatVectorOperations::copyWithMultiply (s[mainIn], ctx.sidechain[0], 0.5f, n);
            juce::FloatVectorOperations::addWithMultiply (s[mainIn], ctx.sidechain[1], 0.5f, n);
        }
        else
        {
            for (int c = 0; c < juce::jmin (2, sidechainChannels); ++c)
                juce::FloatVectorOperations::copy (s[mainIn + c], ctx.sidechain[c], n);
        }
    }

    midi.clear();
    if (notesOff.exchange (false))
        for (int ch = 1; ch <= 16; ++ch)
            midi.addEvent (juce::MidiMessage::allNotesOff (ch), 0);
    if (ctx.midi != nullptr)
        midi.addEvents (*ctx.midi, 0, n, 0);

    CrashMarker::get().enter (markerNumber);
    instance->processBlock (scratch, midi);
    CrashMarker::get().leave();

    // Spec 11: NaN or infinite output silences the block and bypasses the plug-in.
    bool finite = true;
    for (int c = 0; c < mainOut && finite; ++c)
        for (int i = 0; i < n; ++i)
            if (! std::isfinite (s[c][i])) { finite = false; break; }
    if (! finite)
    {
        badOutput.store (true);
        juce::FloatVectorOperations::clear (channels[0], n);
        juce::FloatVectorOperations::clear (channels[1], n);
    }
    else if (monoOut)
    {
        juce::FloatVectorOperations::copy (channels[0], s[0], n);
        juce::FloatVectorOperations::copy (channels[1], s[0], n);
    }
    else
    {
        juce::FloatVectorOperations::copy (channels[0], s[0], n);
        juce::FloatVectorOperations::copy (channels[1], s[1], n);
    }
    const double took = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - started) * 1000.0;
    lastBlockMs.store (took, std::memory_order_relaxed);
    for (double peak = peakBlockMs.load (std::memory_order_relaxed);
         took > peak && ! peakBlockMs.compare_exchange_weak (peak, took, std::memory_order_relaxed);) {}
}

juce::Optional<juce::AudioPlayHead::PositionInfo> Vst3Insert::getPosition() const
{
    PositionInfo info;
    const double rate = current.sampleRate > 0 ? current.sampleRate : 48000.0;
    const double bpm = current.bpm > 0 ? current.bpm : 120.0;
    const int beats = juce::jmax (1, current.beatsPerBar);
    const double seconds = (double) current.position / rate;
    const double ppq = seconds * bpm / 60.0;
    info.setTimeInSamples ((int64_t) current.position);
    info.setTimeInSeconds (seconds);
    info.setBpm (bpm);
    info.setTimeSignature (juce::AudioPlayHead::TimeSignature { beats, 4 });
    info.setPpqPosition (ppq);
    info.setPpqPositionOfLastBarStart (std::floor (ppq / beats) * beats);
    info.setBarCount ((int64_t) std::floor (ppq / beats));
    info.setIsPlaying (current.playing);
    return info;
}

juce::MemoryBlock Vst3Insert::getState() const
{
    juce::MemoryBlock mb;
    instance->getStateInformation (mb);
    return mb;
}

void Vst3Insert::touched (int parameterIndex, double value, int phase)
{
    // Only the user's own moves (the message thread); the engine's automation sets values on the
    // audio thread without notifying listeners.
    if (onParamTouched == nullptr || ! juce::MessageManager::existsAndIsCurrentThread()) return;
    const auto& params = instance->getParameters();
    if (! juce::isPositiveAndBelow (parameterIndex, params.size())) return;
    auto* p = params[parameterIndex];
    if (! p->isAutomatable()) return;
    onParamTouched (automationIdOf (p), value < 0 ? (double) p->getValue() : value, phase);
}

void Vst3Insert::audioProcessorParameterChanged (juce::AudioProcessor*, int index, float value) { touched (index, value, 1); }
void Vst3Insert::audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index) { touched (index, -1.0, 0); }

void Vst3Insert::audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int index)
{
    touched (index, -1.0, 2);
    juce::MessageManager::callAsync ([a = alive, this] { if (a->load() && onEdited) onEdited(); });
}

engine::ProcessorFactory withVst3 (engine::ProcessorFactory builtins, PluginCatalog& catalog, juce::AudioPluginFormat& format)
{
    return [builtins, &catalog, &format] (const engine::InsertInfo& info) -> std::shared_ptr<engine::Processor>
    {
        if (info.type != InsertType::vst3)
            return builtins ? builtins (info) : nullptr;
        const auto desc = catalog.find (info.classId);
        if (! desc.has_value())
            return nullptr;   // missing on this PC: the slot passes audio through and keeps its state
        juce::String error;
        auto p = Vst3Insert::create (format, *desc, info, desc->isInstrument, error);
        if (p == nullptr)
            DBG ("VST3 " << desc->name << ": " << error);
        return p;
    };
}
} // namespace campus::plugins
