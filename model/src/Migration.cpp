// LKA Campus session file: stepwise format upgrades. AGPLv3.
#include "Migration.h"
#include <algorithm>

namespace campus
{
namespace
{
juce::var fadeObject()
{
    auto* f = new juce::DynamicObject();
    f->setProperty ("length", 0);
    f->setProperty ("curve", 0.0);
    f->setProperty ("crossover", 0.0);
    f->setProperty ("manual", false);
    return juce::var (f);
}

juce::Result takesToClips (juce::var& root)
{
    auto* tracks = root["song"]["tracks"].getArray();
    if (tracks == nullptr) return juce::Result::ok();
    for (auto& track : *tracks)
    {
        auto* takes = track["takes"].getArray();
        if (takes == nullptr) continue;
        for (auto& take : *takes)
        {
            auto* t = take.getDynamicObject();
            if (t == nullptr) continue;
            const auto id = t->getProperty ("id").toString();
            juce::Array<juce::var> clips;
            if (t->hasProperty ("audio") && (juce::int64) t->getProperty ("length") > 0)
            {
                auto* c = new juce::DynamicObject();
                // The same id recordPass gives a take's first clip, so ids stay repeatable.
                c->setProperty ("id", "clp_" + id.fromFirstOccurrenceOf ("_", false, false));
                c->setProperty ("kind", "audio");
                c->setProperty ("lock", "time");
                c->setProperty ("start", t->getProperty ("start"));
                c->setProperty ("length", t->getProperty ("length"));
                c->setProperty ("source", t->getProperty ("audio"));
                c->setProperty ("offset", t->getProperty ("offset"));
                c->setProperty ("gain", 0.0);
                c->setProperty ("muted", false);
                c->setProperty ("fadeIn", fadeObject());
                c->setProperty ("fadeOut", fadeObject());
                clips.add (juce::var (c));
            }
            for (auto* key : { "audio", "start", "offset", "length" })
                t->removeProperty (key);
            t->setProperty ("clips", clips);
        }
    }
    return juce::Result::ok();
}
juce::Result passColours (juce::var& root)
{
    // Spec 19: the colour moves from each take to its pass. A pass keeps the colour of its first
    // take (so one track alone looks the same), and every take of it takes that colour.
    auto* song = root["song"].getDynamicObject();
    auto* tracks = root["song"]["tracks"].getArray();
    if (song == nullptr || tracks == nullptr) return juce::Result::ok();
    struct Found { juce::String id, colour, created; int order; };
    std::vector<Found> passes;
    int order = 0;
    for (auto& track : *tracks)
        if (auto* takes = track["takes"].getArray())
            for (auto& take : *takes)
            {
                auto* t = take.getDynamicObject();
                if (t == nullptr) continue;
                const auto pass = t->getProperty ("pass").toString();
                if (pass.isEmpty()) continue;
                const auto created = t->getProperty ("created").toString();
                auto it = std::find_if (passes.begin(), passes.end(), [&] (const Found& f) { return f.id == pass; });
                if (it == passes.end())
                    passes.push_back ({ pass, t->getProperty ("color").toString(), created, order++ });
                else if (created.isNotEmpty() && (it->created.isEmpty() || created < it->created))
                    it->created = created;
                t->removeProperty ("color");
            }
    if (passes.empty()) return juce::Result::ok();
    // Numbered in recording order (the earliest take of each), ties in file order.
    std::stable_sort (passes.begin(), passes.end(), [] (const Found& a, const Found& b)
    {
        if (a.created != b.created) return a.created < b.created;
        return a.order < b.order;
    });
    juce::Array<juce::var> list;
    for (size_t i = 0; i < passes.size(); ++i)
    {
        auto* p = new juce::DynamicObject();
        p->setProperty ("id", passes[i].id);
        p->setProperty ("number", (int) i + 1);
        p->setProperty ("color", passes[i].colour);
        list.add (juce::var (p));
    }
    song->setProperty ("passes", list);
    return juce::Result::ok();
}
} // namespace

const std::vector<MigrationStep>& shippedMigrations()
{
    // When the saved shape changes, add a step here:
    //   { 1, [] (juce::var& root) { ...upgrade 1 -> 2...; return juce::Result::ok(); } },
    static const std::vector<MigrationStep> steps {
        // 1 -> 2 (Spec 8): adds optional keys only (take "name", comp segment "fade", song "punch").
        // A format 1 song has none of them, so nothing to change.
        { 1, [] (juce::var&) { return juce::Result::ok(); } },
        // 2 -> 3 (free take lanes): a take kept one range of one file (audio, start, offset,
        // length); now a take is a lane of ordinary clips. Each take becomes a lane holding one
        // time-locked clip with exactly that range, so every comp plays the same samples.
        { 2, [] (juce::var& root) { return takesToClips (root); } },
        // 3 -> 4 (Spec 14): adds the optional clip "pitch" object only. A format 3 song has no
        // pitch edits, so nothing to change.
        { 3, [] (juce::var&) { return juce::Result::ok(); } },
        // 4 -> 5 (Spec 17): adds optional keys only (clip "gainLine", "clipFx", "cutTail"; track
        // "clipFx" ranges). A format 4 song has none, so nothing to change.
        { 4, [] (juce::var&) { return juce::Result::ok(); } },
        // 5 -> 6 (Spec 18): adds optional keys only (track "automation"; song
        // "automationFollowsEdits", "automationSuspended"). Nothing to change.
        { 5, [] (juce::var&) { return juce::Result::ok(); } },
        // 6 -> 7 (Spec 19): pass colours. The song gains "passes" ({ id, number, color }) and a
        // take's "color" moves to its pass; takes that were not recorded keep their own.
        { 6, [] (juce::var& root) { return passColours (root); } },
        // 7 -> 8 (step-grid rolls): adds optional note keys only ("rollTicks", "rollVelocity",
        // "rollPitch"). Nothing to change.
        { 7, [] (juce::var&) { return juce::Result::ok(); } },
        // 8 -> 9 (kit sounds on their own mixer channels): adds the optional row key "output"
        // only. Nothing to change.
        { 8, [] (juce::var&) { return juce::Result::ok(); } },
        // 9 -> 10 (the piano roll's Mute tool): adds the optional note key "muted" only.
        // Nothing to change.
        { 9, [] (juce::var&) { return juce::Result::ok(); } },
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
