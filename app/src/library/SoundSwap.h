// LKA Campus sound browser: Alt + Up / Down on a step grid row (Spec 20, "Swap on the grid"). AGPLv3.
//
// Swapping walks a list anchored on the sound the row had when swapping started: the anchor,
// then its sound-alikes nearest first (same type). Alt+Down moves one further from the anchor,
// Alt+Up one back, so a beatmaker can try ten kicks and come back to the first. When the row's
// sound is not in the list (it was changed some other way), the list starts again from it.
// Headless; tested in CampusLibraryTests.
#pragma once
#include "LibraryIndex.h"

namespace campus::library
{
struct SwapChain
{
    juce::String anchor;               // path of the sound swapping started from
    std::vector<juce::String> paths;   // anchor first, then its sound-alikes
};

struct SwapResult
{
    juce::String path;                 // the sound to put on the row; empty = nothing to do
    juce::String message;              // for the help strip
    int position = 0;                  // 0 = the anchor, 1 = nearest sound-alike, ...
};

/** The next (dir +1) or previous (dir -1) sound-alike for a row playing `currentPath`. `chain`
    is the row's own, kept by the caller between presses. */
SwapResult swapSound (const LibraryIndex&, SwapChain& chain, const juce::String& currentPath, int dir, int chainLength = 40);
} // namespace campus::library
