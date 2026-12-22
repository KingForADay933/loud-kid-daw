// LKA Campus track and take-lane sizes: presets, one booth's lanes locked to a preset (Specs 8, 9). AGPLv3.
//
// Headless, so the timeline tests check it. Sizes belong to the view, not the song: they are not
// undo steps and don't mark the song unsaved. They are kept in the song folder's Cache/.
#pragma once
#include "WaveZoom.h"
#include <juce_core/juce_core.h>
#include <map>
#include <vector>

namespace campus::sizes
{
struct Preset
{
    const char* key;    // in the sizes file
    const char* name;   // in the menus
    int height;
};

/** The one list of sizes for tracks and take lanes, smallest first. */
const std::vector<Preset>& presets();
const Preset* findPreset (const juce::String& key);

constexpr int minHeight = 34, maxHeight = 300;
constexpr int defaultTrack = 70, defaultLane = 52;   // Medium and Small

/** The heights of one song's tracks and take lanes. */
class Sizes
{
public:
    // ---- Tracks (the main row) ----
    int trackHeight (const juce::String& trackId, int fallback = defaultTrack) const;
    void setTrackHeight (const juce::String& trackId, int height);
    void resetTrack (const juce::String& trackId) { tracks.erase (trackId); }

    /** Grows or shrinks one track and its take lanes (and later takes) together. Locked lanes stay
        at their preset. Alt+scroll does this to every track. */
    void scaleTrack (const juce::String& trackId, const juce::StringArray& takeIds, double factor);

    // ---- Take lanes ----
    /** A locked booth's preset, else the lane's own size, else the booth's size, else the default. */
    int laneHeight (const juce::String& trackId, const juce::String& takeId) const;
    /** Resizes one lane. Does nothing (returns false) while the booth's lanes are locked. */
    bool setLaneHeight (const juce::String& trackId, const juce::String& takeId, int height);
    /** Resizes every lane of a booth, and the takes recorded into it later. False while locked. */
    bool setAllLanes (const juce::String& trackId, const juce::StringArray& takeIds, int height);

    /** Holds all of a booth's lanes, and new takes, at a preset. An empty or unknown key unlocks:
        each lane goes back to the size it had before the lock. */
    void lockLanes (const juce::String& trackId, const juce::String& presetKey);
    /** The preset the booth's lanes are locked to, or nullptr. */
    const Preset* lockedTo (const juce::String& trackId) const;

    // ---- Waveforms ----
    /** How tall a track's waveforms are drawn inside its clips, in wavezoom steps (0 = normal). */
    int waveSteps (const juce::String& trackId) const;
    void setWaveSteps (const juce::String& trackId, int steps);

    void clear() { *this = {}; }
    juce::String toJson() const;
    /** Ignores anything it can't read: a damaged file only means default sizes. */
    static Sizes fromJson (const juce::String&);

private:
    std::map<juce::String, int> tracks, lanes, booths;   // by track id, take id, vocal track id
    std::map<juce::String, int> waves;                   // by track id; only tracks not at normal
    std::map<juce::String, juce::String> locks;          // vocal track id -> preset key
};
} // namespace campus::sizes
