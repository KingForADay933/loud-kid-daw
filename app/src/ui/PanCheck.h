// LKA Campus: how long one step of dragging the timeline takes. AGPLv3.
#pragma once
#include "MainComponent.h"

namespace campus
{
/** `Campus --pan-check [--library folder] [--size 1920x1040] [--wave-steps 4]`: fills the open song with clips, drags
    the timeline with the middle mouse button, prints the time each step takes (from the mouse
    event until the window is ready for the next one, then drawing the timeline and the window on
    their own), and calls `done` with whether the view followed the mouse. Run it
    before and after changing how the timeline draws. */
void runPanCheck (MainComponent&, const juce::File& extraLibraryFolder, std::function<void (bool followed)> done);
} // namespace campus
