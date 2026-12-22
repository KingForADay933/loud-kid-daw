// LKA Campus track and take-lane sizes. AGPLv3.
#include "TrackSizes.h"

namespace campus::sizes
{
namespace
{
int clampHeight (int h) { return juce::jlimit (minHeight, maxHeight, h); }

int find (const std::map<juce::String, int>& m, const juce::String& id, int fallback)
{
    auto it = m.find (id);
    return it != m.end() ? it->second : fallback;
}
} // namespace

const std::vector<Preset>& presets()
{
    static const std::vector<Preset> list {
        { "mini", "Mini", minHeight }, { "small", "Small", 52 }, { "medium", "Medium", 70 },
        { "large", "Large", 120 }, { "xlarge", "Extra large", 200 }, { "jumbo", "Jumbo", maxHeight },
    };
    return list;
}

const Preset* findPreset (const juce::String& key)
{
    for (auto& p : presets())
        if (key == p.key) return &p;
    return nullptr;
}

int Sizes::trackHeight (const juce::String& trackId, int fallback) const { return find (tracks, trackId, fallback); }
void Sizes::setTrackHeight (const juce::String& trackId, int height) { tracks[trackId] = clampHeight (height); }

void Sizes::scaleTrack (const juce::String& trackId, const juce::StringArray& takeIds, double factor)
{
    auto scaled = [factor] (int h) { return clampHeight (juce::roundToInt (h * factor)); };
    tracks[trackId] = scaled (trackHeight (trackId));
    if (takeIds.isEmpty() || lockedTo (trackId) != nullptr) return;
    for (auto& id : takeIds)
        if (auto it = lanes.find (id); it != lanes.end()) it->second = scaled (it->second);
    booths[trackId] = scaled (find (booths, trackId, defaultLane));   // lanes with no size of their own
}

int Sizes::laneHeight (const juce::String& trackId, const juce::String& takeId) const
{
    if (auto* p = lockedTo (trackId)) return p->height;
    return find (lanes, takeId, find (booths, trackId, defaultLane));
}

bool Sizes::setLaneHeight (const juce::String& trackId, const juce::String& takeId, int height)
{
    if (lockedTo (trackId) != nullptr) return false;
    lanes[takeId] = clampHeight (height);
    return true;
}

bool Sizes::setAllLanes (const juce::String& trackId, const juce::StringArray& takeIds, int height)
{
    if (lockedTo (trackId) != nullptr) return false;
    for (auto& id : takeIds) lanes.erase (id);
    booths[trackId] = clampHeight (height);
    return true;
}

void Sizes::lockLanes (const juce::String& trackId, const juce::String& presetKey)
{
    if (findPreset (presetKey) != nullptr) locks[trackId] = presetKey;
    else locks.erase (trackId);
}

const Preset* Sizes::lockedTo (const juce::String& trackId) const
{
    auto it = locks.find (trackId);
    return it != locks.end() ? findPreset (it->second) : nullptr;
}

int Sizes::waveSteps (const juce::String& trackId) const { return find (waves, trackId, 0); }

void Sizes::setWaveSteps (const juce::String& trackId, int steps)
{
    steps = wavezoom::clampSteps (steps);
    if (steps == 0) waves.erase (trackId);
    else waves[trackId] = steps;
}

juce::String Sizes::toJson() const
{
    auto heights = [] (const std::map<juce::String, int>& m)
    {
        auto o = std::make_unique<juce::DynamicObject>();
        for (auto& [id, h] : m) o->setProperty (id, h);
        return juce::var (o.release());
    };
    auto lockObject = std::make_unique<juce::DynamicObject>();
    for (auto& [id, key] : locks) lockObject->setProperty (id, key);

    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty ("tracks", heights (tracks));
    root->setProperty ("takeLanes", heights (lanes));
    root->setProperty ("boothLanes", heights (booths));
    root->setProperty ("waveformSteps", heights (waves));
    root->setProperty ("lockedLanes", juce::var (lockObject.release()));
    return juce::JSON::toString (juce::var (root.release()));
}

Sizes Sizes::fromJson (const juce::String& text)
{
    Sizes s;
    const auto root = juce::JSON::parse (text);
    auto readHeights = [&root] (const char* key, std::map<juce::String, int>& into)
    {
        if (auto* o = root[key].getDynamicObject())
            for (auto& p : o->getProperties())
                if (p.value.isInt() || p.value.isInt64() || p.value.isDouble())
                    into[p.name.toString()] = clampHeight ((int) p.value);
    };
    readHeights ("tracks", s.tracks);
    readHeights ("takeLanes", s.lanes);
    readHeights ("boothLanes", s.booths);
    if (auto* o = root["waveformSteps"].getDynamicObject())
        for (auto& p : o->getProperties())
            if (p.value.isInt() || p.value.isInt64() || p.value.isDouble()) s.setWaveSteps (p.name.toString(), (int) p.value);
    if (auto* o = root["lockedLanes"].getDynamicObject())
        for (auto& p : o->getProperties()) s.lockLanes (p.name.toString(), p.value.toString());
    return s;
}
} // namespace campus::sizes
