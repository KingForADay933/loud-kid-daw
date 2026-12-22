// LKA Campus track size tests: presets, resizing take lanes, locking a booth's lanes. AGPLv3.
#include "TrackSizes.h"
#include <cstdio>

using namespace campus::sizes;

void runTrackSizesTests (int& checks, int& failures)
{
    std::printf ("Track and take lane sizes\n");
    auto expect = [&] (bool ok, const char* what)
    {
        ++checks;
        if (! ok) { ++failures; std::printf ("  [FAIL] %s\n", what); }
    };

    bool rising = true;
    for (size_t i = 1; i < presets().size(); ++i) rising = rising && presets()[i].height > presets()[i - 1].height;
    expect (rising && presets().front().height == minHeight && presets().back().height == maxHeight, "presets run from the smallest size to the largest");

    Sizes s;
    expect (s.trackHeight ("v1") == defaultTrack && s.laneHeight ("v1", "a") == defaultLane, "new tracks and lanes start at the defaults");
    s.setTrackHeight ("v1", 5000);
    expect (s.trackHeight ("v1") == maxHeight, "sizes stop at the largest");
    s.resetTrack ("v1");
    expect (s.trackHeight ("v1", 30) == 30, "a reset track uses the caller's default");

    expect (s.setLaneHeight ("v1", "a", 180), "an unlocked lane resizes");
    expect (s.laneHeight ("v1", "a") == 180 && s.laneHeight ("v1", "b") == defaultLane, "only the dragged lane changes");
    s.setLaneHeight ("v1", "a", 3);
    expect (s.laneHeight ("v1", "a") == minHeight, "lanes stop at the smallest");
    s.setLaneHeight ("v1", "a", 180);

    s.lockLanes ("v1", "large");
    expect (s.lockedTo ("v1") != nullptr && s.laneHeight ("v1", "a") == 120 && s.laneHeight ("v1", "b") == 120, "a lock sizes every lane");
    expect (s.laneHeight ("v1", "recorded later") == 120, "a take recorded while locked gets the locked size");
    expect (s.laneHeight ("v2", "x") == defaultLane, "another booth is not locked");
    expect (! s.setLaneHeight ("v1", "a", 60) && ! s.setAllLanes ("v1", { "a", "b" }, 60) && s.laneHeight ("v1", "a") == 120, "locked lanes refuse a resize");

    const auto back = Sizes::fromJson (s.toJson());
    expect (back.toJson() == s.toJson() && back.laneHeight ("v1", "a") == 120, "sizes and locks survive saving");

    s.lockLanes ("v1", {});
    expect (s.lockedTo ("v1") == nullptr && s.laneHeight ("v1", "a") == 180 && s.laneHeight ("v1", "b") == defaultLane, "unlocking brings each lane's own size back");
    expect (s.setAllLanes ("v1", { "a", "b" }, 90) && s.laneHeight ("v1", "a") == 90 && s.laneHeight ("v1", "new") == 90, "resizing all lanes includes later takes");

    Sizes z;
    z.setLaneHeight ("v1", "a", 100);
    z.lockLanes ("v2", "medium");
    z.scaleTrack ("v1", { "a", "b" }, 1.5);
    z.scaleTrack ("v2", { "c" }, 1.5);
    expect (z.trackHeight ("v1") == 105 && z.laneHeight ("v1", "a") == 150 && z.laneHeight ("v1", "b") == 78, "scaling keeps a track's and its lanes' proportions");
    expect (z.trackHeight ("v2") == 105 && z.laneHeight ("v2", "c") == 70, "scaling leaves locked lanes at their preset");
    z.scaleTrack ("v1", { "a", "b" }, 0.01);
    expect (z.trackHeight ("v1") == minHeight && z.laneHeight ("v1", "a") == minHeight, "scaling stops at the smallest size");

    expect (Sizes::fromJson ("not json {").laneHeight ("v1", "a") == defaultLane, "a damaged file gives the defaults");
    s.setWaveSteps ("v1", 4);
    s.setWaveSteps ("g1", -2);
    const auto waves = Sizes::fromJson (s.toJson());
    expect (waves.waveSteps ("v1") == 4 && waves.waveSteps ("g1") == -2 && waves.waveSteps ("x") == 0, "waveform heights survive saving");
    expect (Sizes::fromJson (R"({"waveformSteps":{"v1":99}})").waveSteps ("v1") == campus::wavezoom::maxSteps, "an odd waveform height is limited");
    s.setWaveSteps ("v1", 0);
    s.setWaveSteps ("g1", 0);
    expect (! s.toJson().contains ("g1"), "a normal height leaves nothing behind");
    const auto odd = Sizes::fromJson (R"({"takeLanes":{"a":9999,"b":"tall"},"lockedLanes":{"v1":"gigantic"}})");
    expect (odd.laneHeight ("v1", "a") == maxHeight && odd.laneHeight ("v1", "b") == defaultLane && odd.lockedTo ("v1") == nullptr, "odd values are limited or skipped");
}
