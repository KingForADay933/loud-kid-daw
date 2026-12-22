// LKA Campus: a juce::AudioProcessor as an engine insert (used by every built-in one). AGPLv3.
#include "BuiltinInserts.h"

namespace campus
{
ApvtsAutomation::ApvtsAutomation (juce::AudioProcessor& p)
{
    for (auto* param : p.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (rp->isAutomatable())
                list.push_back (rp);
}

std::vector<engine::Processor::AutoParam> ApvtsAutomation::params() const
{
    std::vector<engine::Processor::AutoParam> out;
    for (int i = 0; i < (int) list.size(); ++i)
        out.push_back ({ list[(size_t) i]->getParameterID(), list[(size_t) i]->getName (64), range (i) });
    return out;
}

int ApvtsAutomation::index (const juce::String& id) const
{
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i]->getParameterID() == id) return i;
    return -1;
}

autom::Range ApvtsAutomation::range (int i) const
{
    autom::Range r;
    if (! juce::isPositiveAndBelow (i, (int) list.size())) return r;
    auto* p = list[(size_t) i];
    const auto& nr = p->getNormalisableRange();
    r.min = nr.start;
    r.max = nr.end;
    r.interval = nr.interval;
    r.def = nr.convertFrom0to1 (p->getDefaultValue());
    r.unit = p->getLabel();
    if (p->isBoolean()) r.scale = autom::Range::Scale::toggle;
    else if (std::abs (nr.skew - 1.0f) > 1.0e-4f && ! nr.symmetricSkew) { r.scale = autom::Range::Scale::skewed; r.skew = nr.skew; }
    return r;
}

void ApvtsAutomation::set (int i, double v) noexcept
{
    if (! juce::isPositiveAndBelow (i, (int) list.size())) return;
    auto* p = list[(size_t) i];
    // setValue (not ...NotifyingHost): no listeners run here, and nothing is written to the song.
    const float norm = p->convertTo0to1 ((float) v);
    if (std::abs (p->getValue() - norm) > 1.0e-7f) p->setValue (norm);
}

juce::String ApvtsAutomation::text (int i, double v) const
{
    if (! juce::isPositiveAndBelow (i, (int) list.size())) return {};
    auto* p = list[(size_t) i];
    auto t = p->getText (p->convertTo0to1 ((float) v), 32);
    if (p->getLabel().isNotEmpty() && ! t.endsWith (p->getLabel())) t << " " << p->getLabel();
    return t;
}

double ApvtsAutomation::defaultValue (const juce::String& id) const
{
    const int i = index (id);
    return i >= 0 ? range (i).def : 0.0;
}

PluginInsert::PluginInsert (std::unique_ptr<juce::AudioProcessor> p, juce::AudioProcessorValueTreeState& s,
                            const engine::InsertInfo& info, std::function<void (bool)> live)
    : processor (std::move (p)), state (s), setLive (std::move (live))
{
    // Stereo in, stereo out: the engine's strips are stereo (Spec 3).
    processor->setPlayConfigDetails (2, 2, 48000.0, 512);
    if (auto* obj = info.params.getDynamicObject())
        for (auto& prop : obj->getProperties())
            setParameter (prop.name.toString(), (double) prop.value);
    for (auto* param : processor->getParameters())
        param->addListener (this);
    processor->setPlayHead (this);
}

PluginInsert::~PluginInsert()
{
    processor->setPlayHead (nullptr);
    for (auto* param : processor->getParameters())
        param->removeListener (this);
}

void PluginInsert::prepare (double sampleRate, int maxBlock)
{
    processor->setPlayConfigDetails (2, 2, sampleRate, maxBlock);
    processor->setRateAndBufferSizeDetails (sampleRate, maxBlock);
    processor->prepareToPlay (sampleRate, maxBlock);
    midi.ensureSize (256);
    preparedBlock = maxBlock;
}

void PluginInsert::process (float* const* channels, int numChannels, int n, const engine::ProcessContext& ctx) noexcept
{
    if (n <= 0 || n > preparedBlock || numChannels < 2) return;
    juce::ScopedNoDenormals noDenormals;
    // Refers to the engine's buffers: no copy, no allocation (up to 32 channels are inline).
    juce::AudioBuffer<float> buffer (channels, 2, n);
    midi.clear();
    current = ctx;
    processor->processBlock (buffer, midi);
}

juce::Optional<juce::AudioPlayHead::PositionInfo> PluginInsert::getPosition() const
{
    PositionInfo info;
    const double rate = current.sampleRate > 0 ? current.sampleRate : 48000.0;
    const double bpm = current.bpm > 0 ? current.bpm : 120.0;
    const double seconds = (double) current.position / rate;
    info.setTimeInSamples ((int64_t) current.position);
    info.setTimeInSeconds (seconds);
    info.setBpm (bpm);
    info.setTimeSignature (juce::AudioPlayHead::TimeSignature { juce::jmax (1, current.beatsPerBar), 4 });
    info.setPpqPosition (seconds * bpm / 60.0);
    info.setIsPlaying (current.playing);
    return info;
}

void PluginInsert::setParameter (const juce::String& paramId, double value)
{
    if (auto* param = state.getParameter (paramId))
    {
        const float norm = param->convertTo0to1 ((float) value);
        if (std::abs (param->getValue() - norm) < 1.0e-6f) return;
        const juce::ScopedValueSetter<bool> svs (applying, true);
        param->setValueNotifyingHost (norm);
    }
}

juce::var PluginInsert::getChangedParams() const
{
    auto* obj = new juce::DynamicObject();
    for (auto* p : processor->getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (std::abs (rp->getValue() - rp->getDefaultValue()) > 1.0e-6f)
                obj->setProperty (rp->getParameterID(), (double) rp->convertFrom0to1 (rp->getValue()));
    return juce::var (obj);
}

void PluginInsert::parameterValueChanged (int index, float newValue)
{
    // Only the user's own moves, on the message thread. A plug-in that moves a parameter from
    // its audio thread is not writing to the song.
    if (applying || onUserChange == nullptr || ! juce::MessageManager::existsAndIsCurrentThread()) return;
    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (processor->getParameters()[index]))
        onUserChange (rp->getParameterID(), (double) rp->convertFrom0to1 (newValue));
}

void PluginInsert::parameterGestureChanged (int, bool starting)
{
    if (onUserGesture != nullptr && juce::MessageManager::existsAndIsCurrentThread())
        onUserGesture (starting);
}
} // namespace campus
