// LKA Campus: headless logic for take lanes, swipe comping, the vocal booth and record ranges
// (Spec 8, Spec 4; behavior study R1-R3, X2). AGPLv3.
//
// Everything here reads the song and returns decisions; the window turns them into SongEditor
// commands. Tested in CampusTimelineTests (tests/VocalTests.cpp).
#pragma once
#include "Model.h"
#include "Roll.h"
#include <optional>

namespace campus::vocal
{
// ---- Take lanes ---------------------------------------------------------------------------

/** "Show" under the lanes (Spec 8): hides lanes from view only. */
enum class RatingFilter { all, threeUp, fourUp, fiveOnly };
int minRating (RatingFilter);
juce::String filterLabel (RatingFilter);       // "All", "3 and up", "4 and up", "5 only"
RatingFilter nextFilter (RatingFilter);

/** Its number in recording order: T1 is the first take recorded on the track. */
int takeNumber (const Track&, const juce::String& takeId);
/** Its own name, or "T<number>". */
juce::String takeName (const Track&, const Take&);
/** "P4": the take's pass number, the same on every track it recorded on (Spec 19); empty for a lane
    that was not recorded. */
juce::String passLabel (const Take&);

/** Take lanes top to bottom: newest first (Spec 8), filtered by rating. A take that plays in the
    comp is always shown, so the comp never points at a hidden lane. */
std::vector<Take> laneTakes (const Track&, RatingFilter);

// ---- Comping ------------------------------------------------------------------------------

struct Range
{
    juce::int64 start = 0, end = 0;
    juce::int64 length() const { return end - start; }
    bool isEmpty() const { return end <= start; }
};

/** A drag across a take lane from a to b (samples, either order), kept between the lane's first
    clip start and last clip end. Empty when it misses the take. */
Range swipeRange (const Take&, juce::int64 a, juce::int64 b);

/** A click on a take lane at `position`: the comp segment under the click switches to this take,
    keeping its edges (cut to the take's range). Outside the comp, or on silence, the take fills
    that gap, up to the edges of the clip under the click. Empty when no clip is under `position`. */
Range clickRange (const Track&, const Take&, juce::int64 position);

/** Up / Down (Spec 8): the take in the lane above (dir -1) or below (dir +1) the one segment
    `index` plays, skipping takes whose clips do not cover the whole segment. Empty at either end. */
juce::String neighbourTake (const Track&, int segmentIndex, int dir, RatingFilter);

/** Index of the comp boundary within `tolerance` samples of `position` (1..n-1: the start of
    that segment, between two touching segments), or -1. */
int boundaryNear (const std::vector<CompSegment>&, juce::int64 position, juce::int64 tolerance);

/** The crossfade a boundary plays, in samples (its own, or the 10 ms default). */
juce::int64 boundaryFade (const CompSegment&, int sampleRate);

// ---- Vocal booth (Spec 8) -----------------------------------------------------------------

/** Spec 4 input names for a mono input or a stereo pair: "in1", "in1+2". */
juce::String inputName (int firstInput, bool stereo);
/** What the Mic input menu lists for an interface with these input channel names:
    each input mono, then each odd/even pair. */
juce::StringArray inputChoices (const juce::StringArray& channelNames, juce::StringArray* labels = nullptr);
/** "Vocal 1", then "Vocal 2"... (first number not used by a track name). */
juce::String nextVocalName (const Song&);
/** The booth already set up: the first vocal track with an input, else invalid. */
Track existingBooth (const Song&);
/** Round trip above this suggests a smaller buffer (Spec 8 default). */
inline constexpr double latencyWarningMs = 12.0;
/** Round trip for a buffer size, when the engine cannot say: in + out buffers plus a 2 ms
    allowance for converters and the driver. */
double estimatedRoundTripMs (int bufferSize, double sampleRate);

// ---- Recording (Spec 4, Spec 8) -----------------------------------------------------------

/** Pre- and post-roll as chosen in the transport bar (Ctrl+K turns both off and on). */
struct RollSettings
{
    double prerollBars = 2.0, postrollBars = 1.0;
    bool enabled = true;
    double pre() const { return enabled ? prerollBars : 0.0; }
    double post() const { return enabled ? postrollBars : 0.0; }
};

/** What a press of record would play and record when stopped, in ticks: `range` from recordRange(),
    else from the playhead (no post-roll there: nothing says where the take ends). */
RollPlan rollPlan (const std::optional<Range>& range, juce::int64 playheadTick, const RollSettings&, juce::int64 ticksPerBar);
/** "Pre-roll 2 bars, recording from 5.1.1 to 9.1.1, post-roll 1 bar." Empty with no roll at all. */
juce::String describeRoll (const RollPlan&, const TempoMap&);

/** Which range a press of record uses when stopped (ticks): punch markers when punch is on,
    else the timeline selection, else none (record from the playhead). */
std::optional<Range> recordRange (const Song&, const Range& selectionTicks);

/** R1: with nothing armed, the track record should arm: the focused track if it is a Vocal or
    Audio track, else the first Vocal track, else none (open "Add vocal booth"). */
juce::String trackToArm (const Song&, const juce::String& focusedTrackId);
bool anyArmed (const Song&);
} // namespace campus::vocal
