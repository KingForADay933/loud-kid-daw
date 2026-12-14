// LKA Campus session model: object ids (Spec 1, "Time and identity"). AGPLv3.
#pragma once
#include <juce_core/juce_core.h>

namespace campus
{
/** Type prefixes. An id is "<prefix>_" + 16 lower-case hex characters, for example
    "trk_3f9a0c21b7e4d518". Ids are random, never reused and never change. */
namespace IdPrefix
{
    inline constexpr const char* song      = "sng";
    inline constexpr const char* track     = "trk";
    inline constexpr const char* lane      = "lan";
    inline constexpr const char* clip      = "clp";
    inline constexpr const char* take      = "tak";
    inline constexpr const char* pass      = "pas";
    inline constexpr const char* audioFile = "aud";
    inline constexpr const char* pattern   = "pat";
    inline constexpr const char* row       = "row";
    inline constexpr const char* insert    = "ins";
    inline constexpr const char* send      = "snd";
    inline constexpr const char* marker    = "mrk";
    inline constexpr const char* fxRange   = "cfx";
    inline constexpr const char* autoLane  = "aut";   // automation lane (Spec 18)
    inline constexpr const char* autoClip  = "acl";   // automation clip
    inline constexpr const char* autoLink  = "lnk";   // shared by linked automation clips
}

namespace Ids
{
    /** A fresh random id with the given prefix. Thread-safe. */
    juce::String make (const char* prefix);

    /** True if s looks like "<3 letters>_<16 hex>". */
    bool isWellFormed (const juce::String& s);

    /** The prefix of an id ("trk" for "trk_..."), or empty. */
    juce::String prefixOf (const juce::String& id);

    /** Tests only: makes the id sequence repeatable. Pass 0 to go back to true randomness. */
    void seedForTests (juce::uint64 seed);
}
} // namespace campus
