// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "Checks.h"

namespace campus
{
/** Markdown report of every driver's results, for the owner to commit or paste in the thread. */
juce::String buildReport (const ResultsStore& store);
/** Writes spike-results/campus-spike-results.md and returns the file. */
juce::File saveReport (const ResultsStore& store, const juce::File& folder);
}
