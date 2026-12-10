// LKA Campus engine spike. AGPLv3. See LICENSE.md at the repo root.
#pragma once
#include "Engine.h"

namespace campus
{
/** Message-thread stand-in for the session model: a list of tracks and a master chain.
    Every change is sent to the graph builder as a snapshot (Spec 3 step 1). */
class Scene
{
public:
    Scene (EngineCore& e, GraphBuilder& b, DiskStreamer& d, juce::AudioFormatManager& f)
        : engine (e), builder (b), disk (d), formats (f) {}

    /** Adds a stereo clip streamed from disk. Returns the track id, or -1 with error set. */
    int addClipTrack (const juce::File& file, std::vector<std::shared_ptr<SharedProcessor>> inserts,
                      float gain, float pan, juce::String& error);
    int addSourceTrack (std::shared_ptr<Source> source, std::vector<std::shared_ptr<SharedProcessor>> inserts,
                        float gain, float pan);
    void setMaster (std::vector<std::shared_ptr<SharedProcessor>> chain);
    /** Fades the track out over 5 ms, then drops it on a later tick(). */
    void removeTrack (int id);
    void clear();
    int numTracks() const { return (int) tracks.size(); }
    std::vector<int> trackIds() const;

    /** Sends the current snapshot to the graph builder. */
    void commit();
    /** Message-thread timer: drops faded-out tracks, frees retired graphs. */
    void tick();
    /** After a device restart at the same rate: prepare every processor for the new size, then commit.
        (The app clears the scene instead when the rate changes, since clips must match it.) */
    void reprepare();

    /** Stops, rewinds every clip to its start, waits for the disk, then plays from 0. */
    bool playFromStart (int primeTimeoutMs = 3000);
    void stop();

    /** L_mix as the builder will compute it for the current scene. */
    int expectedMixLatency() const;

private:
    void prepareProcessor (SharedProcessor& p);

    EngineCore& engine;
    GraphBuilder& builder;
    DiskStreamer& disk;
    juce::AudioFormatManager& formats;
    std::vector<TrackSpec> tracks;
    std::vector<std::shared_ptr<SharedProcessor>> master;
    int nextId = 1;
};
}
