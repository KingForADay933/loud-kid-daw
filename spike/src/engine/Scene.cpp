// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#include "Scene.h"

namespace campus
{
void Scene::prepareProcessor (SharedProcessor& p)
{
    if (engine.getSampleRate() > 0)
        p.prepare (engine.getSampleRate(), engine.getMaxBlock(), 2);
}

int Scene::addClipTrack (const juce::File& file, std::vector<std::shared_ptr<SharedProcessor>> inserts,
                         float gain, float pan, juce::String& error)
{
    auto clip = std::make_shared<ClipStream> (file);
    auto r = clip->open (formats, engine.getSampleRate());
    if (r.failed())
    {
        error = r.getErrorMessage();
        return -1;
    }
    disk.add (clip);
    return addSourceTrack (clip, std::move (inserts), gain, pan);
}

int Scene::addSourceTrack (std::shared_ptr<Source> source, std::vector<std::shared_ptr<SharedProcessor>> inserts,
                           float gain, float pan)
{
    for (auto& p : inserts)
        prepareProcessor (*p);
    TrackSpec t;
    t.state = std::make_shared<TrackState> (nextId++);
    t.source = std::move (source);
    t.inserts = std::move (inserts);
    t.gain = gain;
    t.pan = pan;
    tracks.push_back (std::move (t));
    return tracks.back().state->id;
}

void Scene::setMaster (std::vector<std::shared_ptr<SharedProcessor>> chain)
{
    for (auto& p : chain)
        prepareProcessor (*p);
    master = std::move (chain);
}

void Scene::removeTrack (int id)
{
    for (auto& t : tracks)
        if (t.state->id == id)
            t.removing = true;
}

void Scene::clear()
{
    tracks.clear();
    master.clear();
}

std::vector<int> Scene::trackIds() const
{
    std::vector<int> ids;
    for (auto& t : tracks)
        if (! t.removing)
            ids.push_back (t.state->id);
    return ids;
}

void Scene::commit()
{
    GraphSpec spec;
    spec.tracks = tracks;
    spec.master = master;
    builder.submit (std::move (spec));
}

void Scene::tick()
{
    const auto before = tracks.size();
    tracks.erase (std::remove_if (tracks.begin(), tracks.end(),
                                  [] (const TrackSpec& t) { return t.removing && t.state->fadedOut.load (std::memory_order_acquire); }),
                  tracks.end());
    if (tracks.size() != before)
        commit();
    engine.collectGarbage();
}

void Scene::reprepare()
{
    for (auto& t : tracks)
    {
        for (auto& p : t.inserts)
            prepareProcessor (*p);
    }
    for (auto& p : master)
        prepareProcessor (*p);
    commit();
}

bool Scene::playFromStart (int primeTimeoutMs)
{
    engine.stopAndWait (500);
    disk.rewindAll();
    std::vector<std::shared_ptr<ClipStream>> clips;
    for (auto& t : tracks)
        if (auto c = std::dynamic_pointer_cast<ClipStream> (t.source))
            clips.push_back (c);
    const bool primed = disk.waitUntilPrimed (clips, primeTimeoutMs);
    engine.locate (0);
    engine.setPlaying (true);
    return primed;
}

void Scene::stop()
{
    engine.stopAndWait (500);
}

int Scene::expectedMixLatency() const
{
    int maxTrack = 0, masterLat = 0;
    for (auto& t : tracks)
    {
        int l = 0;
        for (auto& p : t.inserts) l += p->latencySamples();
        maxTrack = juce::jmax (maxTrack, l);
    }
    for (auto& p : master) masterLat += p->latencySamples();
    return maxTrack + masterLat;
}
}
