// LKA Campus: Reverb and Delay as built-in effects (Spec 25). AGPLv3.
#include "ModuleEffect.h"
#include "Model.h"
#include <LoudKidCore/modules/DelayModule.h>
#include <LoudKidCore/modules/ReverbModule.h>
#include <LoudKidCore/presets/EffectPresets.h>

namespace campus
{
namespace
{
constexpr const char* wetOnlyName = "wet_only";

const std::vector<EffectDef>& effects()
{
    // Parameter prefixes match VStrip's Reverb and Delay. They are saved in songs: never change one.
    static const std::vector<EffectDef> list {
        { InsertType::reverb, { "Reverb", "verb", "Reverb", false, 20.0f },
          { "decay", "size", "predelay", "duck", "mix" },
          { "decay", "size", "predelay", "lowcut", "highcut", "duck", "width", "mix" },
          &lkc::reverbPresets,
          [] (juce::AudioProcessorValueTreeState::ParameterLayout& l, const lkc::ModuleInfo& i) { lkc::ReverbModule::addParameters (l, i, 1, {}, true); },
          [] (const lkc::ModuleInfo& i, juce::AudioProcessorValueTreeState& s) -> std::unique_ptr<lkc::Module> { return std::make_unique<lkc::ReverbModule> (i, s); } },
        { InsertType::delay, { "Delay", "dly", "Delay", false, 25.0f },
          { "sync", "time", "feedback", "throw", "mix" },
          { "sync", "time", "feedback", "throw", "mix", "lowcut", "highcut", "drive", "duck", "width" },
          &lkc::delayPresets,
          [] (juce::AudioProcessorValueTreeState::ParameterLayout& l, const lkc::ModuleInfo& i) { lkc::DelayModule::addParameters (l, i, 1, {}, true); },
          [] (const lkc::ModuleInfo& i, juce::AudioProcessorValueTreeState& s) -> std::unique_ptr<lkc::Module> { return std::make_unique<lkc::DelayModule> (i, s); } },
    };
    return list;
}
} // namespace

const EffectDef* findEffect (const juce::String& type)
{
    for (auto& e : effects())
        if (type == e.type) return &e;
    return nullptr;
}

juce::AudioProcessorValueTreeState::ParameterLayout ModuleEffect::layout (const EffectDef& d)
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    // The module needs its own bypass, but the insert slot has one already (with its own lane),
    // so this one is never shown, automated or saved.
    l.add (std::make_unique<AudioParameterBool> (ParameterID { d.id ("bypass"), 1 }, String (d.info.displayName) + " Bypass", false,
                                                 AudioParameterBoolAttributes().withAutomatable (false)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { d.id ("mix"), 1 }, String (d.info.displayName) + " Mix",
                                                  NormalisableRange<float> (0.0f, 100.0f, 0.1f), d.info.defaultMix,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    d.addParameters (l, d.info);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { d.id (wetOnlyName), 1 }, String (d.info.displayName) + " Wet Only", false));
    return l;
}

ModuleEffect::ModuleEffect (const EffectDef& d)
    : juce::AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo())),
      def (d), apvts (*this, nullptr, "CampusEffect", layout (d)), module (d.make (def.info, apvts)),
      wetOnly (apvts.getRawParameterValue (d.id (wetOnlyName))), folder (standardPresetFolder (d))
{
    refreshPresets();
}

// ---- Audio ------------------------------------------------------------------------------------

void ModuleEffect::prepareToPlay (double rate, int maxBlock)
{
    dry.setSize (2, maxBlock);
    module->setFullWet (wetOnly->load() >= 0.5f);
    module->prepare ({ rate, (juce::uint32) maxBlock, 2 });
    module->reset();
    dryOut.reset (rate, 0.03);
    dryOut.setCurrentAndTargetValue (wetOnly->load() >= 0.5f ? 1.0f : 0.0f);
}

void ModuleEffect::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const int n = buffer.getNumSamples();
    if (n <= 0 || n > dry.getNumSamples() || buffer.getNumChannels() < 2) return;

    if (auto* delay = dynamic_cast<lkc::DelayModule*> (module.get()))
    {
        double bpm = 120.0;
        juce::int64 position = 0;
        bool playing = false;
        if (auto* host = getPlayHead())
            if (const auto pos = host->getPosition())
            {
                bpm = pos->getBpm().orFallback (120.0);
                position = pos->getTimeInSamples().orFallback (0);
                playing = pos->getIsPlaying();
            }
        delay->setTempo (bpm);
        delay->setSongPosition (position, playing);
    }

    const bool wet = wetOnly->load() >= 0.5f;
    module->setFullWet (wet);
    dryOut.setTargetValue (wet ? 1.0f : 0.0f);
    for (int c = 0; c < 2; ++c) dry.copyFrom (c, 0, buffer, c, 0, n);
    juce::dsp::AudioBlock<float> block (buffer);
    module->process (block.getSubsetChannelBlock (0, 2));

    // The module adds the effect to the untouched voice (no latency), so taking the voice back
    // out leaves exactly the effect.
    if (dryOut.isSmoothing() || dryOut.getCurrentValue() > 0.0f)
        for (int i = 0; i < n; ++i)
        {
            const float g = dryOut.getNextValue();
            for (int c = 0; c < 2; ++c)
                buffer.getWritePointer (c)[i] -= g * dry.getReadPointer (c)[i];
        }

    for (int c = 0; c < 2; ++c)
    {
        const float p = buffer.getMagnitude (c, 0, n);
        if (p > peaks[(size_t) c].load (std::memory_order_relaxed)) peaks[(size_t) c].store (p, std::memory_order_relaxed);
    }
}

// ---- Values -------------------------------------------------------------------------------------

ModuleEffect::Values ModuleEffect::getValues() const
{
    Values v;
    const auto prefix = juce::String (def.info.prefix) + "_";
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto name = r->getParameterID().fromFirstOccurrenceOf (prefix, false, false);
            if (name != "bypass" && name != wetOnlyName) v[name] = r->convertFrom0to1 (r->getValue());
        }
    return v;
}

ModuleEffect::Values ModuleEffect::withDefaults (const Values& in) const
{
    Values out;
    for (auto& [name, now] : getValues())
    {
        auto* p = apvts.getParameter (def.id (name.toRawUTF8()));
        auto it = in.find (name);
        // Through the range, so a preset's value compares equal to what the parameter holds.
        out[name] = p->convertFrom0to1 (it != in.end() ? p->convertTo0to1 (it->second) : p->getDefaultValue());
    }
    return out;
}

bool ModuleEffect::same (const Values& a, const Values& b) const
{
    if (a.size() != b.size()) return false;
    for (auto& [name, v] : a)
    {
        auto it = b.find (name);
        auto* p = apvts.getParameter (def.id (name.toRawUTF8()));
        if (it == b.end() || p == nullptr || std::abs (p->convertTo0to1 (v) - p->convertTo0to1 (it->second)) > 1.0e-4f) return false;
    }
    return true;
}

void ModuleEffect::apply (const Values& in)
{
    const auto now = getValues();
    juce::RangedAudioParameter* gesture = nullptr;
    for (auto& [name, v] : withDefaults (in))
    {
        auto* p = apvts.getParameter (def.id (name.toRawUTF8()));
        const float norm = p->convertTo0to1 (v);
        if (std::abs (p->getValue() - norm) < 1.0e-6f) continue;
        // One gesture around all of them, so the song gets one undo step.
        if (gesture == nullptr) { gesture = p; p->beginChangeGesture(); }
        p->setValueNotifyingHost (norm);
    }
    if (gesture != nullptr) gesture->endChangeGesture();
}

// ---- Presets --------------------------------------------------------------------------------------

juce::File ModuleEffect::standardPresetFolder (const EffectDef& d)
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("Loud Kid Audio").getChildFile ("Campus").getChildFile ("Presets").getChildFile (d.info.displayName);
}

juce::File ModuleEffect::presetFile (const juce::String& name) const
{
    const auto legal = juce::File::createLegalFileName (name.trim());
    return legal.isEmpty() ? juce::File() : folder.getChildFile (legal + ".lkapreset");
}

std::optional<ModuleEffect::Preset> ModuleEffect::readPreset (const juce::File& f, const EffectDef& d)
{
    const auto json = juce::JSON::parse (f);
    if (json["format"].toString() != "lka-preset" || json["effect"].toString() != d.type) return {};
    Preset p;
    p.name = f.getFileNameWithoutExtension();   // renaming the file renames the preset
    p.mode = json["mode"].toString();
    p.file = f;
    const auto prefix = juce::String (d.info.prefix) + "_";
    if (auto* obj = json["params"].getDynamicObject())
        for (auto& prop : obj->getProperties())
        {
            const auto id = prop.name.toString();
            const double v = prop.value.isDouble() || prop.value.isInt() || prop.value.isInt64() || prop.value.isBool() ? (double) prop.value : std::nan ("");
            if (id.startsWith (prefix) && std::isfinite (v)) p.values[id.substring (prefix.length())] = (float) v;
        }
    return p;
}

void ModuleEffect::refreshPresets()
{
    presets.clear();
    for (auto& f : def.presets())
    {
        Preset p { f.name, f.category, f.description, {}, {} };
        for (auto& [name, v] : f.values) p.values[name] = v;
        p.values = withDefaults (p.values);
        presets.push_back (std::move (p));
    }
    auto files = folder.findChildFiles (juce::File::findFiles, false, "*.lkapreset");
    std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    for (auto& f : files)
        if (auto p = readPreset (f, def))
        {
            p->values = withDefaults (p->values);   // a preset from before a control existed gets its default
            presets.push_back (std::move (*p));
        }
    lastSeen.clear();
}

void ModuleEffect::loadPreset (const Preset& p)
{
    comparing = false;
    presetName = p.name;
    reference = p.values;
    apply (p.values);
    lastSeen.clear();
    updatePresetTitle();
}

juce::Result ModuleEffect::savePreset (const juce::String& name)
{
    const auto f = presetFile (name);
    if (f == juce::File()) return juce::Result::fail ("Type a name for the preset.");
    if (auto r = folder.createDirectory(); r.failed()) return juce::Result::fail ("Couldn't make the presets folder: " + r.getErrorMessage());
    auto* params = new juce::DynamicObject();
    for (auto& [n, v] : getValues()) params->setProperty (def.id (n.toRawUTF8()), std::round ((double) v * 10000.0) / 10000.0);
    auto* root = new juce::DynamicObject();
    root->setProperty ("format", "lka-preset");
    root->setProperty ("version", 1);
    root->setProperty ("effect", def.type);
    root->setProperty ("name", f.getFileNameWithoutExtension());
    root->setProperty ("mode", apvts.getParameter (id ("type"))->getCurrentValueAsText());
    root->setProperty ("params", juce::var (params));
    if (! f.replaceWithText (juce::JSON::toString (juce::var (root)) + "\n"))
        return juce::Result::fail ("Couldn't write " + f.getFullPathName());
    comparing = false;
    presetName = f.getFileNameWithoutExtension();
    reference = getValues();
    refreshPresets();
    updatePresetTitle();
    return juce::Result::ok();
}

void ModuleEffect::updatePresetTitle()
{
    const auto now = getValues();
    if (now == lastSeen) return;
    lastSeen = now;
    if (comparing && ! same (now, reference)) comparing = false;   // edited or undone while comparing
    edited = false;
    if (presetName.isNotEmpty() && same (now, reference)) return;
    for (auto& p : presets)
        if (same (now, p.values))
        {
            presetName = p.name;
            reference = p.values;
            return;
        }
    if (presetName.isEmpty())
        reference = now;       // opened on a sound no preset matches: Compare goes back to this
    edited = ! same (now, reference);
    if (presetName.isEmpty()) presetName = "Custom";
}

juce::String ModuleEffect::getPresetTitle() const { return presetName + (edited ? " (edited)" : ""); }

void ModuleEffect::setSlot (int s)
{
    s = juce::jlimit (0, 1, s);
    if (s == slot) return;
    comparing = false;
    slots[(size_t) slot] = getValues();
    slot = s;
    if (slots[(size_t) s].has_value()) apply (*slots[(size_t) s]);
}

void ModuleEffect::setComparing (bool on)
{
    if (on == comparing || (on && ! edited)) return;
    if (on)
    {
        beforeCompare = getValues();
        comparing = true;
        apply (reference);
    }
    else
    {
        comparing = false;
        apply (beforeCompare);
    }
    lastSeen.clear();
    updatePresetTitle();
}
} // namespace campus
