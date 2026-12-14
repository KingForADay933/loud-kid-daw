// LKA Campus session model: a clip's gain line (Spec 17, "Clip gain"). AGPLv3.
//
// The line lives on the clip as `gainLine` (format 5): points of [file sample, dB] or
// [file sample, dB, curve]. Positions are samples of the clip's audio file, like pitch edits
// (Spec 14), so the line follows the audio through trims, splits, copies and take lanes. The
// clip's overall `gain` adds on top. Shared by the engine (playback, export) and the timeline.
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace campus::gain
{
inline constexpr double minDb = -144.0;   // silent
inline constexpr double maxDb = 36.0;

struct Point
{
    juce::int64 pos = 0;     // file sample
    double db = 0.0;
    double curve = 0.0;      // bends the segment to the next point: -1 (slow start) .. 0 .. 1 (fast start)

    bool operator== (const Point&) const = default;
};

using Line = std::vector<Point>;

/** Points as saved (sorted, rounded, clamped). Anything unreadable is skipped. */
Line fromVar (const juce::var&);
/** Void for an empty line, so the key is left out of the file. */
juce::var toVar (const Line&);

/** -144 .. +36 dB, rounded to 0.1 dB (Spec 17). */
double clampDb (double db);
/** 0 .. 1 -> 0 .. 1 along a bent segment. curve 0 is a straight line. */
double shape (double x, double curve);
/** The line's level at a file position, in dB: flat before the first point and after the last;
    0 dB for an empty line. */
double valueAt (const Line&, double pos);
/** Sorts by position; points at the same position keep the last one. */
void normalise (Line&);

/** Adds a point on the line (at its current level when db is NaN). Returns its index. */
int addPoint (Line&, juce::int64 pos, double db = std::numeric_limits<double>::quiet_NaN());
/** The Pro Tools range gesture: everything in [from, to) moves by deltaDb; points are added at
    the range's edges (with `ramp` samples to the old level outside) so the rest stays put. */
void raiseRange (Line&, juce::int64 from, juce::int64 to, double deltaDb, juce::int64 ramp);
/** Every point moves by deltaDb (a whole clip nudged while it has a line). */
void raiseAll (Line&, double deltaDb);
/** The index of the point nearest pos within maxDistance samples, or -1. */
int pointNear (const Line&, double pos, double maxDistance);
} // namespace campus::gain
