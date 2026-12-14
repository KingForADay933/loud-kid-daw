// LKA Campus: chord stamp, chord names and chord recognition for the piano roll (Spec 15). AGPLv3.
//
// Headless, like PatternLogic: the piano roll draws with these and app/tests/PatternTests.cpp
// tests them. A stamped chord is only ordinary notes on the row (Spec 13 allows chords on one
// row), so nothing here touches the song file.
#pragma once
#include "PatternLogic.h"
#include <optional>

namespace campus::patterns
{
/** Triads and 7th chords (owner, 11 Dec 2026). augMaj7 is never offered in the Quality menu but
    Auto makes it on harmonic minor's third degree, so it has a name too. */
enum class Quality { maj, min, dim, aug, maj7, dom7, min7, min7b5, dim7, minMaj7, augMaj7 };

const std::vector<int>& intervalsOf (Quality);
bool isSeventh (Quality);
/** What follows the root in a chord name: "", "m", "dim", "aug", "maj7", "7", "m7", "m7b5", "dim7", "mMaj7", "+maj7". */
const char* suffixOf (Quality);
/** The Quality menu's word for it: "maj", "min", "dim", "aug", then the 7th suffixes. */
const char* menuNameOf (Quality);
/** The fixed qualities the Quality menu offers for a size (3 = triad, 4 = 7th). */
const std::vector<Quality>& fixedQualities (int size);

/** "Ab" or "G#" for a pitch class. */
juce::String pitchName (int pitchClass, bool flats);
/** "root position", "1st inversion", "2nd inversion", "3rd inversion". */
juce::String inversionName (int inversion);
/** "Fm", "Fm / Ab" (slash names show an inversion's bass note), "Dm7b5". */
juce::String chordName (int rootPc, Quality, int bassPc, bool flats);

/** The chord tool's settings (per user, never saved in the song). Empty quality = Auto. */
struct ChordSettings
{
    int size = 3;                           // 3 = triad, 4 = 7th
    int inversion = 0;                      // 0 = root position .. size - 1
    std::optional<Quality> triadQuality, seventhQuality;
    std::optional<Quality> quality() const { return size == 4 ? seventhQuality : triadQuality; }
    void setQuality (std::optional<Quality> q) { (size == 4 ? seventhQuality : triadQuality) = q; }
    void setSize (int s) { size = s == 4 ? 4 : 3; inversion = juce::jmin (inversion, size - 1); }
    void cycleInversion() { inversion = (inversion + 1) % size; }
};

struct StampedChord
{
    std::vector<int> notes;      // MIDI notes, low to high
    int root = 0;                // the clicked note
    Quality quality = Quality::maj;
    int inversion = 0;
    bool flats = false;
    bool fromParent = false;     // Auto on a pentatonic or blues key used its parent scale
    bool outOfKeyRoot = false;   // Auto on a root outside the scale: the shape of the next in-key chord up
    SongKey parent;              // the 7-note scale Auto built from
    juce::String name() const;   // "Fm / Ab"
    /** The toolbar's chord readout: "Fm / Ab (1st inversion)", plus where Auto took it from. */
    juce::String readout() const;
};

/** Builds the chord the Chord tool draws when `rootNote` is clicked (Spec 15). The clicked row is
    the root; inversions move the lowest notes up an octave, so the chord rises from it. Auto
    stacks thirds from the song key's scale (its parent for pentatonic and blues keys). */
StampedChord buildChord (int rootNote, const ChordSettings&, SongKey);

/** A group of notes that start together and form one of the chords above. */
struct FoundChord
{
    juce::int64 tick = 0, length = 0;
    int root = 0, bass = 0;              // pitch classes
    Quality quality = Quality::maj;
    int inversion = 0;
    int lowNote = 0, highNote = 0;
    juce::String name;
};

/** Names a set of notes if they form one of the known chords (3 or 4 different pitch classes,
    octave doubles allowed). */
std::optional<FoundChord> recogniseChord (const std::vector<int>& notes, bool flats);
/** Every recognised chord in a row (the ruler's chord strip). Stamped, drawn or played in alike. */
std::vector<FoundChord> findChords (const Pattern&, const juce::String& rowId, SongKey);
} // namespace campus::patterns
