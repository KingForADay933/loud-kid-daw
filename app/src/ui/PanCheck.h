// LKA Campus: how long each step of a drag on the timeline takes. AGPLv3.
#pragma once
#include "MainComponent.h"

namespace campus
{
/** `Campus --pan-check [--library folder] [--size 1920x1040] [--wave-steps 4]`: fills the open song with clips, drags
    the timeline with the middle mouse button, then moves, trims and fades clips and moves a comp
    edge. Prints how long each kind takes per mouse move (until the window is ready for the next
    one), and calls `done` with whether every drag did what it should and undid in one step. Run it
    before and after changing how the timeline draws. */
void runPanCheck (MainComponent&, const juce::File& extraLibraryFolder, std::function<void (bool ok)> done);
} // namespace campus
