// LKA Campus: the built-in inserts, made by type. AGPLv3.
#include "BuiltinInserts.h"
#include "Ducker.h"
#include "ModuleEffect.h"
#include "Model.h"
#include "VStrip/Source/PluginProcessor.h"
#include "Assembly/Source/PluginProcessor.h"
#include "HonorRoll/Source/PluginProcessor.h"
#include "VPitch/Source/PluginProcessor.h"

namespace campus
{
std::shared_ptr<engine::Processor> makeBuiltinInsert (const engine::InsertInfo& info)
{
    if (info.type == InsertType::vstrip)
    {
        auto p = std::make_unique<vstrip::VStripProcessor>();
        auto* raw = p.get();
        auto& s = raw->getValueTreeState();
        return std::make_shared<PluginInsert> (std::move (p), s, info, [raw] (bool live) {
            if (raw->isLiveMonitoring() != live) raw->setLiveMonitoring (live);
        });
    }
    if (info.type == InsertType::assembly)
    {
        auto p = std::make_unique<assembly::AssemblyProcessor>();
        auto& s = p->getValueTreeState();
        return std::make_shared<PluginInsert> (std::move (p), s, info);
    }
    if (info.type == InsertType::honorRoll)
    {
        auto p = std::make_unique<honorroll::HonorRollProcessor>();
        auto& s = p->getValueTreeState();
        return std::make_shared<PluginInsert> (std::move (p), s, info);
    }
    if (info.type == InsertType::vpitch)
    {
        auto p = std::make_unique<lkavpitch::VPitchProcessor>();
        auto& s = p->getValueTreeState();
        return std::make_shared<PluginInsert> (std::move (p), s, info);
    }
    if (auto* effect = findEffect (info.type))
    {
        auto p = std::make_unique<ModuleEffect> (*effect);
        auto& s = p->getValueTreeState();
        return std::make_shared<PluginInsert> (std::move (p), s, info);
    }
    if (info.type == InsertType::duck)
        return std::make_shared<Ducker> (info.params);
    return nullptr;
}

juce::String builtinName (const juce::String& type)
{
    if (type == InsertType::vstrip) return "VStrip";
    if (type == InsertType::assembly) return "Assembly";
    if (type == InsertType::honorRoll) return "Honor Roll";
    if (type == InsertType::talentShow) return "Talent Show";
    if (type == InsertType::vpitch) return "VPitch";
    if (type == InsertType::duck) return "Duck";
    if (type == InsertType::bass808) return "808";
    if (type == InsertType::reverb) return "Reverb";
    if (type == InsertType::delay) return "Delay";
    return type;
}

juce::StringArray builtinInsertTypes()
{
    return { InsertType::vstrip, InsertType::vpitch, InsertType::reverb, InsertType::delay,
             InsertType::assembly, InsertType::honorRoll, InsertType::duck };
}
} // namespace campus
