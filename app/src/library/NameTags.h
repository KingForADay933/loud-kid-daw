// LKA Campus sound browser: what a sample's file and folder names say about it (Spec 20, "Tags" 1). AGPLv3.
//
// "Drum kits 2025/808s/808 - Sub Dark (F) 140bpm.wav" gives the words {drum, kits, 2025, 808s, 808,
// sub, dark, f, 140bpm}, the type 808, the key F and 140 BPM. Headless; tested in CampusLibraryTests.
#pragma once
#include <juce_core/juce_core.h>
#include <optional>

namespace campus::library
{
/** Spec 20's type list (open question 52), in the Type menu's order. Ids are lower case. */
const juce::StringArray& types();
/** "open hat" -> "Open hat"; "fx" -> "FX". */
juce::String typeLabel (const juce::String& typeId);
/** Types that have a pitch worth showing a key for. */
bool isTonalType (const juce::String& typeId);

struct NameInfo
{
    juce::StringArray words;   // lower case, in order, no repeats
    juce::String type;         // a types() id, or empty when the names don't say
    juce::String key;          // "F", "C#m", "Bbm" style (sharps written as "#"), or empty
    double bpm = 0;            // 0 = not in the name
    bool saysLoop = false;     // "loop" in a name
};

/** Reads the file name (without extension) and the folder names under the library folder it was
    found in (outermost first). The file name wins over folders for type and key. */
NameInfo readNames (const juce::String& fileStem, const juce::StringArray& folders);

/** A key written in a name ("Cmin", "C# minor", "F#m", "Ebmaj", "in A") in Campus's form, or
    empty. Single letters count only when they stand alone ("F" in "808 F"). */
juce::String keyFromWords (const juce::StringArray& tokens);

/** Pitch class 0-11 of a key's tonic and whether it is minor; nullopt for an unreadable key. */
std::optional<std::pair<int, bool>> parseKey (const juce::String& key);
/** Campus's form of a key: "C#m", "F". Flats are written as sharps ("Bb" -> "A#"). */
juce::String keyName (int pitchClass, bool minor);
} // namespace campus::library
