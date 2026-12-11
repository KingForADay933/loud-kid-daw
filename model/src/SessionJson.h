// LKA Campus session file: the song tree to and from deterministic JSON (Spec 2). AGPLv3.
//
// Two saves of the same song are byte-identical: UTF-8 without BOM, 2-space indent, one key
// per line, keys in the fixed order of Schema.cpp (unknown keys after them, as they were read),
// "\n" line endings, whole numbers for every position, levels and pans rounded to 0.01.
#pragma once
#include "Migration.h"
#include "Schema.h"

namespace campus
{
namespace SessionJson
{
    /** The whole session file for a Song tree. */
    juce::String write (const juce::ValueTree& song, const juce::String& savedBy);

    struct ReadResult
    {
        juce::Result result = juce::Result::ok();
        juce::ValueTree song;
        int fileVersion = 0;          // the formatVersion the file had before any upgrade
        bool newerThanApp = false;    // open read-only and ask the user to update Campus
        juce::String savedBy;
    };

    /** Parses, upgrades and builds the Song tree. Unknown keys are kept on their nodes. */
    ReadResult read (const juce::String& text,
                     const std::vector<MigrationStep>& steps = shippedMigrations());

    /** Formats a decimal the way the file does: rounded to `decimals`, trailing zeros
        trimmed but at least one decimal ("-3.0", "0.35"). */
    juce::String formatDecimal (double v, int decimals);
}
} // namespace campus
