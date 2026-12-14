// LKA Campus: the starter kit that Talent Show loads on a new Kit track (Spec 7). AGPLv3.
//
// The 26 sounds (CC0) live in app/resources/starter-kit and are copied next to Campus.exe as
// "StarterKit" when it builds. A Kit track says which sound each pad plays in its instrument's
// `extra` (Spec 2):
//
//   extra = { "kit": "starter",
//             "pads": { "A1": { "file": "starter:kick-1-trap-punch.wav" },
//                       "A7": { "file": "starter:808-1-short.wav", "chromatic": true,
//                               "root": 36, "midiChannel": 2, "voices": "mono" }, ... } }
//
// "starter:<name>" means the file in the kit folder, so a song moves between PCs without
// carrying the kit. "song:<path>" is a file inside the song folder (a sound from the library,
// copied into Audio/ by Spec 2's import rule, Spec 20). Any other "file" is a full path.
// A pad given a library sound also keeps "source": the library file it came from, so the
// sound-alike swap (Spec 20) knows where it is in the library.
#pragma once
#include "SongDocument.h"

namespace campus::kit
{
struct PadSound
{
    const char* pad;         // "A1"
    const char* file;        // file name in the kit folder
    bool chromatic = false;  // 808s and keys play notes, not just hits
    int root = 60;           // the sound's own pitch as a MIDI note
    int midiChannel = 0;     // chromatic pads: their own MIDI channel (2 to 16)
    bool poly = false;       // chords (keys) or one note that slides (808)
};

/** Every kit sound is mastered near 0 dBFS. Pads start 6 dB down so a kick and an 808 on the
    same step leave Assembly some headroom on the mix bus; Honor Roll limits the master. */
inline constexpr double padGainDb = -6.0;

/** The first sound for each of pads A1 to A8 (the hybrid defaults from the starter kit review). */
const std::vector<PadSound>& defaultPads();

/** Where the kit's WAV files are: CAMPUS_STARTER_KIT if set, else "StarterKit" next to the
    app, else the source tree's copy (developer builds). Empty when none is found. */
juce::File folder();

/** The file a pad entry names ("starter:<name>", "song:<path>" or a full path). */
juce::File resolve (const juce::String& fileRef);
/** The open song's folder, for "song:" files (set when a song opens or is saved somewhere new). */
void setSongFolder (const juce::File&);

/** Every sound in the kit folder, grouped the way the sound browser lists them. */
struct KitSound
{
    juce::String file;       // "kick-1-trap-punch.wav"
    juce::String group;      // "Kicks", "Snares", ... "808s", "Keys"
    juce::String label;      // "Kick 1 trap punch"
    bool chromatic = false;  // 808s and keys
    int root = 60;
};
std::vector<KitSound> sounds();
/** The sound's entry for a Talent Show pad (Spec 7), with a free MIDI channel for chromatic
    sounds given the pads already in use (the instrument's `extra.pads`). */
juce::var padEntryFor (const juce::String& file, const juce::var& existingPads);
/** How to set up a pad for a sound from the library (Spec 20): tonal types play notes. */
struct PadHints
{
    bool chromatic = false;
    int root = 60;           // the sound's own note
    bool poly = false;       // keys play chords; 808s and bass slide
    juce::String source;     // the library file it came from
};
juce::var padEntryFor (const juce::String& fileRef, const juce::var& existingPads, const PadHints&);
/** The first pad (A1..D16) that no row and no pad entry uses yet. */
juce::String nextFreePad (const Track&);

/** Gives every Talent Show instrument that has no pad sounds yet the starter kit. Not an undo
    step, and the song does not become "unsaved" because of it. */
void fillEmptyKits (SongDocument&);
} // namespace campus::kit
