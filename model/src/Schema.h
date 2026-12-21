// LKA Campus session model: node types, property names and the saved shape (Specs 1 and 2). AGPLv3.
//
// The song lives in one juce::ValueTree. Every object is a node; every list of objects is a
// container node whose type is the list's JSON key ("tracks", "clips"...). Property names are
// the JSON keys, so the tree and the session file read the same.
//
// The table in Schema.cpp is the one place the saved shape is written down: which keys each
// object has, in which order they are saved, and what kind of value each holds.
#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <vector>

namespace campus
{
namespace NodeType
{
#define CAMPUS_ID(name) inline const juce::Identifier name { #name };
    CAMPUS_ID (Song)
    CAMPUS_ID (TempoPoint)
    CAMPUS_ID (TimeSig)
    CAMPUS_ID (Key)
    CAMPUS_ID (Loop)
    CAMPUS_ID (Punch)
    CAMPUS_ID (Marker)
    CAMPUS_ID (AudioFile)
    CAMPUS_ID (Pattern)
    CAMPUS_ID (Note)
    CAMPUS_ID (Track)
    CAMPUS_ID (Instrument) // same shape as Insert; the instrument that plays a track's patterns
    CAMPUS_ID (Row)
    CAMPUS_ID (Lane)
    CAMPUS_ID (Clip)
    CAMPUS_ID (FadeIn)
    CAMPUS_ID (FadeOut)
    CAMPUS_ID (Take)
    CAMPUS_ID (CompSegment)
    CAMPUS_ID (Strip)
    CAMPUS_ID (Insert)
    CAMPUS_ID (Send)
    CAMPUS_ID (FxRange)  // format 5 (Spec 17): clip FX on a stretch of a Vocal track's comp
    CAMPUS_ID (AutoLane) // format 6 (Spec 18): one automation lane of a track
    CAMPUS_ID (AutoClip) // format 6 (Spec 18): an automation clip on a lane
    CAMPUS_ID (Pass)     // format 7 (Spec 19): one recording pass, its number and colour
#undef CAMPUS_ID
}

/** Property names and list container types. Each is also the key in the session file. */
namespace P
{
#define CAMPUS_P(name) inline const juce::Identifier name { #name };
    // shared
    CAMPUS_P (id) CAMPUS_P (name) CAMPUS_P (color) CAMPUS_P (type)
    // song
    CAMPUS_P (sampleRate) CAMPUS_P (tempo) CAMPUS_P (timeSignature) CAMPUS_P (key) CAMPUS_P (loop)
    CAMPUS_P (punch) CAMPUS_P (markers) CAMPUS_P (patternLink) CAMPUS_P (playMode) CAMPUS_P (passCount)
    CAMPUS_P (audioPool) CAMPUS_P (patterns) CAMPUS_P (tracks) CAMPUS_P (passes)
    CAMPUS_P (bar) CAMPUS_P (bpm) CAMPUS_P (numerator) CAMPUS_P (denominator)
    CAMPUS_P (root) CAMPUS_P (scale) CAMPUS_P (enabled) CAMPUS_P (start) CAMPUS_P (end)
    CAMPUS_P (tick) CAMPUS_P (number)
    // audio file
    CAMPUS_P (file) CAMPUS_P (hash) CAMPUS_P (channels) CAMPUS_P (length)
    // pattern
    CAMPUS_P (track) CAMPUS_P (lengthTicks) CAMPUS_P (stepTicks) CAMPUS_P (swing) CAMPUS_P (notes)
    CAMPUS_P (row) CAMPUS_P (velocity) CAMPUS_P (note) CAMPUS_P (slide)
    // step-grid rolls (ratchets; format 8)
    CAMPUS_P (rollTicks) CAMPUS_P (rollVelocity) CAMPUS_P (rollPitch)
    // track
    CAMPUS_P (group) CAMPUS_P (busKind) CAMPUS_P (sendsPreFader) CAMPUS_P (input) CAMPUS_P (output)
    CAMPUS_P (armed) CAMPUS_P (monitor) CAMPUS_P (mute) CAMPUS_P (solo) CAMPUS_P (instrument)
    CAMPUS_P (rows) CAMPUS_P (lanes) CAMPUS_P (takes) CAMPUS_P (comp) CAMPUS_P (strip) CAMPUS_P (kind)
    CAMPUS_P (target)
    // lane, clip
    CAMPUS_P (clips) CAMPUS_P (lock) CAMPUS_P (source) CAMPUS_P (offset) CAMPUS_P (gain)
    CAMPUS_P (muted) CAMPUS_P (fadeIn) CAMPUS_P (fadeOut) CAMPUS_P (curve) CAMPUS_P (crossover)
    CAMPUS_P (manual)
    // inline tuning (Spec 14; format 4): a clip's pitch edits
    CAMPUS_P (pitch)
    // clip gain line and clip FX (Spec 17; format 5)
    CAMPUS_P (gainLine) CAMPUS_P (clipFx) CAMPUS_P (cutTail)
    // automation (Spec 18; format 6)
    CAMPUS_P (automation) CAMPUS_P (param) CAMPUS_P (insert) CAMPUS_P (mode) CAMPUS_P (points)
    CAMPUS_P (link) CAMPUS_P (lfo) CAMPUS_P (automationFollowsEdits) CAMPUS_P (automationSuspended)
    // take, comp
    CAMPUS_P (audio) CAMPUS_P (pass) CAMPUS_P (rating) CAMPUS_P (created) CAMPUS_P (take) CAMPUS_P (fade)
    // strip, insert, send
    CAMPUS_P (fader) CAMPUS_P (pan) CAMPUS_P (inserts) CAMPUS_P (sends) CAMPUS_P (slot) CAMPUS_P (bypass)
    CAMPUS_P (stateVersion) CAMPUS_P (params) CAMPUS_P (extra) CAMPUS_P (classId) CAMPUS_P (vendor)
    CAMPUS_P (version) CAMPUS_P (stateFile) CAMPUS_P (level) CAMPUS_P (preFader) CAMPUS_P (sidechainOnly)
    // render in place (Spec 21): an optional key on a render's track, for Unrender
    CAMPUS_P (renderedFrom)
#undef CAMPUS_P

    /** Song: the export panel's last settings (Spec 12). "export" is a C++ keyword, hence the name. */
    inline const juce::Identifier exportSettings { "export" };

    /** Keys found in a file that this version does not know. Kept and written back (Spec 2). */
    inline const juce::Identifier unknownKeys { "__unknownKeys" };
    /** Unknown keys at the file's top level (next to "format" and "song"). Lives on the Song node. */
    inline const juce::Identifier unknownRootKeys { "__unknownRootKeys" };

    // Runtime-only properties: never saved, never marked as a change to the song.
    /** AudioFile: true when its file was not found on load (Spec 2, missing files). */
    inline const juce::Identifier missing { "__missing" };
    /** Insert (VST3): the plug-in's own state bytes, saved to Plugins/<id>.vst3state. */
    inline const juce::Identifier vst3State { "__vst3State" };

    bool isRuntimeOnly (const juce::Identifier& p);
}

/** How one value is written in the session file. */
enum class FieldKind
{
    string,     // JSON string, or null when the property is void (an empty reference)
    integer,    // whole number (positions, lengths, counts) stored as int64
    boolean,
    number,     // decimal, written with up to 4 decimals
    level,      // decibels, 2 decimals; -inf is written as the string "-inf"
    pan,        // -1 to 1, 2 decimals
    object,     // free JSON object (params, extra), keys written in sorted order
    list,       // array of child nodes; the container node's type is the key
    points,     // array of short number arrays, one per line (gain line [offset, dB(, curve)]; automation [tick, value(, curve(, shape))])
    child       // one child node of the given type
};

struct Field
{
    juce::Identifier key;
    FieldKind kind;
    juce::Identifier childType {}; // node type of list items, or of the single child
};

/** Every node type's saved keys, in saved order. Keys of the Song node follow the order of
    Spec 1's object table. Returns nullptr for an unknown type. */
const std::vector<Field>* fieldsFor (const juce::Identifier& nodeType);

/** The current session format version (Spec 2, "Versioning and migration"). */
inline constexpr int currentFormatVersion = 10; // 2: take names, comp fades, punch markers (Spec 8)
                                                // 3: takes hold clips (free take lanes)
                                                // 4: clip "pitch" (inline VPitch edits, Spec 14)
                                                // 5: clip "gainLine", "clipFx", "cutTail"; track "clipFx" ranges (Spec 17)
                                                // 6: track "automation" lanes; song automation switches (Spec 18)
                                                // 7: song "passes"; a take's colour comes from its pass (Spec 19)
                                                // 8: note "rollTicks", "rollVelocity", "rollPitch" (step-grid rolls)
                                                // 9: row "output" (a kit sound on its own mixer channel)
                                                // 10: note "muted" (the piano roll's Mute tool)
inline constexpr const char* formatName = "campus-song";

/** Ticks per quarter note for beat-locked positions (Spec 1). */
inline constexpr juce::int64 ticksPerQuarter = 960;
} // namespace campus
