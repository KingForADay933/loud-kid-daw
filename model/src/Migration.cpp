// LKA Campus session file: stepwise format upgrades. AGPLv3.
#include "Migration.h"

namespace campus
{
const std::vector<MigrationStep>& shippedMigrations()
{
    // When the saved shape changes, add a step here:
    //   { 1, [] (juce::var& root) { ...upgrade 1 -> 2...; return juce::Result::ok(); } },
    static const std::vector<MigrationStep> steps {
        // 1 -> 2 (Spec 8): adds optional keys only (take "name", comp segment "fade", song "punch").
        // A format 1 song has none of them, so nothing to change.
        { 1, [] (juce::var&) { return juce::Result::ok(); } },
    };
    return steps;
}

juce::Result migrate (juce::var& root, int from, int to, const std::vector<MigrationStep>& steps)
{
    for (int v = from; v < to; ++v)
    {
        const MigrationStep* step = nullptr;
        for (auto& s : steps)
            if (s.fromVersion == v)
                step = &s;

        if (step == nullptr)
            return juce::Result::fail ("No upgrade from session format " + juce::String (v)
                                       + " to " + juce::String (v + 1) + ".");

        auto r = step->apply (root);
        if (r.failed())
            return juce::Result::fail ("Upgrading from format " + juce::String (v) + " failed: " + r.getErrorMessage());

        if (auto* o = root.getDynamicObject())
            o->setProperty ("formatVersion", v + 1);
    }
    return juce::Result::ok();
}
} // namespace campus
