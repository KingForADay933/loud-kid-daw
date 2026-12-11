// LKA Campus: a sample song for screenshots and first looks ("Campus --demo"). AGPLv3.
#pragma once
#include "SongSession.h"

namespace campus
{
/** Builds "Late Bus" in a fresh folder under `parent`: a Kit with two beats, an imported guitar
    loop with an automatic crossfade, a vocal clip with a drawn fade, markers and a loop range.
    The audio is synthesised here, so nothing outside the repo is needed. Saves it and returns
    the session file, or an empty file on failure. */
juce::File writeDemoSong (const juce::File& parent);
} // namespace campus
