// LKA Campus session file: stepwise format upgrades (Spec 2, "Versioning and migration"). AGPLv3.
#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <vector>

namespace campus
{
/** Upgrades a parsed session file from fromVersion to fromVersion + 1, in place.
    Steps work on the parsed JSON, before it becomes a ValueTree, so a step can rename,
    move or split keys freely. */
struct MigrationStep
{
    int fromVersion;
    std::function<juce::Result (juce::var& root)> apply;
};

/** Every step Campus ships, in order. Empty while the format is at version 1.
    Each step must come with a fixture file of the old version in model/tests/fixtures,
    kept in the repo forever. */
const std::vector<MigrationStep>& shippedMigrations();

/** Runs steps one version at a time from `from` to `to`, updating "formatVersion" after each.
    Fails if a step is missing or a step fails. */
juce::Result migrate (juce::var& root, int from, int to, const std::vector<MigrationStep>& steps);
} // namespace campus
