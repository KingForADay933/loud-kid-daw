// LKA Campus session model: automation lanes (Spec 18). AGPLv3.
//
// A track's `automation` list (format 6) holds one lane per parameter. A lane has points of
// [tick, value] / [tick, value, curve] / [tick, value, curve, shape], beat-locked (960 ticks per
// quarter note), and automation clips: reusable shapes placed on the lane, optionally repeating
// as an LFO. Values are the parameter's own units: dB for the fader and sends, -1..1 for pan,
// 0/1 for mute and bypass, a built-in's real value (as its `params` map saves it), or a VST3
// parameter's 0..1.
//
// Everything here is plain maths on plain data, so the engine reads the same lane the timeline
// draws, and the tests check both. Nothing here allocates once a Lane is built, so the audio
// thread may call valueAt().
#pragma once
#include <juce_core/juce_core.h>
#include <limits>
#include <vector>

namespace campus::autom
{
/** Segment shapes (Spec 18, "Right-click a segment"). The shape belongs to the point that starts
    the segment. */
enum class Shape { linear = 0, smooth = 1, hold = 2, stairs = 3, pulse = 4, sine = 5 };
inline constexpr int numShapes = 6;
juce::String shapeName (Shape);

/** Write modes (Spec 18): Read is every new lane's mode. */
enum class Mode { off, read, touch, latch, write };
juce::String toString (Mode);
Mode modeFrom (const juce::String&);   // unknown -> read
juce::String modeName (Mode);          // "Off", "Read", ...

struct Point
{
    double tick = 0;          // whole ticks when saved; double so the engine can ask between them
    double value = 0;
    double curve = 0;         // -1 .. 1, the curve dot (Spec 9 fades, Spec 17 gain line)
    Shape shape = Shape::linear;

    bool operator== (const Point&) const = default;
};
using Points = std::vector<Point>;

/** Repeat as LFO (Spec 18). */
enum class Wave { sine = 0, triangle = 1, square = 2, saw = 3, random = 4 };
juce::String waveName (Wave);

struct Lfo
{
    bool on = false;
    double rateTicks = 960;   // one cycle: a note value (1/1 .. 1/32, triplets, dotted) in ticks
    Wave wave = Wave::sine;
    double depth = 1.0;       // 0..1 of the parameter's range, peak to peak
    double phase = 0.0;       // 0..1 of a cycle

    bool operator== (const Lfo&) const = default;
};
Lfo lfoFrom (const juce::var&);
juce::var toVar (const Lfo&);   // void when off and default (key left out)
/** The note values the LFO rate menu offers, as (name, ticks): "1/1", "1/2" ... "1/16 T", "1/8 ." */
std::vector<std::pair<juce::String, double>> lfoRates();

/** An automation clip, read for playback: its place and its own shape (ticks from its start). */
struct ClipData
{
    juce::String id;
    double start = 0, length = 0;
    Points points;
    Lfo lfo;
    double centre = 0.5;      // the LFO swings around this (0..1): the drawn shape's average
    double end() const { return start + length; }
};

struct Range;
/** Sets a clip's LFO centre from its drawn shape (call after filling points). */
void prepareClip (ClipData&, const Range&);

/** How a parameter's values map onto a lane's height and its text. */
struct Range
{
    enum class Scale { linear, fader, toggle, skewed };
    double min = 0, max = 1, def = 0;
    Scale scale = Scale::linear;
    double skew = 1.0;          // skewed: JUCE NormalisableRange skew
    double interval = 0.0;      // > 0: values snap to steps (choices, whole numbers)
    juce::String unit;          // "dB", "%", "ms" ...

    double toNorm (double value) const;     // 0 = lane bottom, 1 = top
    double fromNorm (double norm) const;
    double clamp (double value) const;
    /** Rounds as Spec 2 rounds levels: dB to 0.01, everything else to 4 decimals (or the step). */
    double round (double value) const;
    /** Thinning tolerance (Spec 18): 0.5 dB on dB ranges, else 1 % of the range. */
    double tolerance() const;
    bool isToggle() const { return scale == Scale::toggle; }
    juce::String format (double value) const;
};

/** Parameter ids for a strip's own controls. Insert parameters use their own ids with the
    insert's id beside them; "bypass" with an insert id is that slot's bypass. */
namespace ParamId
{
    inline constexpr const char* fader  = "fader";
    inline constexpr const char* pan    = "pan";
    inline constexpr const char* mute   = "mute";
    inline constexpr const char* bypass = "bypass";
    inline constexpr const char* sendPrefix = "send:"; // + the send's id
}
/** Range of a strip control (fader, pan, mute, send:..., bypass). Unknown ids give 0..1. */
Range stripRange (const juce::String& paramId);
/** The fader scale (Spec 10): 0 dB at 0.8 of the travel, -60 dB near the bottom, -inf at 0. */
double faderDbToPos (double db);
double faderPosToDb (double pos);
inline constexpr double silenceDb = -144.0;   // a lane's "-inf"

/** A lane's playable content. */
struct Lane
{
    Points points;
    std::vector<ClipData> clips;   // sorted by start, never overlapping
    Range range;
    bool isEmpty() const { return points.empty() && clips.empty(); }
};

// ---- Reading ----------------------------------------------------------------------------------
/** Points as saved, sorted by tick (same tick keeps the last). Unreadable entries are skipped. */
Points pointsFrom (const juce::var&);
/** [[tick, value(, curve(, shape))], ...]; void for no points. Ticks are whole numbers. */
juce::var toVar (const Points&, const Range& = {});

/** The value of points alone at `tick`: flat before the first and after the last point; NaN
    for no points. Toggle ranges always step (Spec 18: on/off never slopes). */
double valueAt (const Points&, double tick, bool toggle = false);
/** The lane's value: a clip's shape (or LFO) inside a clip, the points elsewhere. NaN when the
    lane is empty (then the control's own value plays). */
double valueAt (const Lane&, double tick);
/** An LFO's value at `ticksIntoClip`, around `centre` (0..1 of the range); result 0..1. */
double lfoNorm (const Lfo&, double ticksIntoClip, double centre);
/** The clip at `tick`, or nullptr. */
const ClipData* clipAt (const Lane&, double tick);

// ---- Editing (pure: each returns or changes a copy the caller saves) --------------------------
/** Adds a point; its value is the line's value there when value is NaN. Returns its index. */
int addPoint (Points&, double tick, double value = std::numeric_limits<double>::quiet_NaN(), bool toggle = false);
/** Index of the point within maxTicks of tick (nearest), or -1. */
int pointNear (const Points&, double tick, double maxTicks);
/** Index of the point that starts the segment holding tick, or -1 (before the first / after the last). */
int segmentAt (const Points&, double tick);
/** Pins the line's current values at `from` and `to` (adding points there), so what is between
    can change without moving anything outside. ramp > 0 leaves that many ticks for the change
    outside the range edges (Spec 18: "adding points at the edges"). */
void pinRange (Points&, double from, double to, bool toggle, double ramp = 0);
/** Moves everything inside [from, to] by delta in normalised units, keeping the outside as it was. */
void raiseRange (Points&, double from, double to, double deltaNorm, const Range&, double ramp);
/** Removes points strictly inside (from, to) and keeps the line's value at both edges. */
void clearRange (Points&, double from, double to, bool toggle);
/** Draws a shape across [from, to] (Spec 18, range menu): ramp up / down, hold, stairs, pulse,
    sine, square, at the grid step, between lowNorm and highNorm. */
enum class RangeShape { rampUp, rampDown, hold, stairs, pulse, sine, square };
juce::String rangeShapeName (RangeShape);
void drawRangeShape (Points&, double from, double to, RangeShape, double gridTicks, double lowNorm, double highNorm, const Range&);
/** Replaces [from, to] with a written pass (Touch / Latch / Write), thinned (Spec 18), keeping
    the line outside. `pass` is (tick, value) in order. */
void writePass (Points&, double from, double to, const std::vector<std::pair<double, double>>& pass, const Range&);
/** The fewest points within `tolerance` of a played pass (Spec 18 thinning). */
Points thin (const std::vector<std::pair<double, double>>& pass, double tolerance, bool toggle);
/** The points in [from, to], moved to start at 0, with points at both edges (making a clip). */
Points extract (const Points&, double from, double to, bool toggle);

// ---- Following clip edits (Spec 18, "Automation follows edits") ------------------------------
/** Moves the points in [from, to) by delta. What was at the destination is replaced; the source
    keeps its edges. */
void moveRange (Points&, double from, double to, double delta, bool toggle);
/** Copies the points in [from, to) to start at dest, replacing what was there. */
void copyRange (Points&, double from, double to, double dest, bool toggle);
/** Insert time: everything at or after `at` moves later by `length`. */
void insertTime (Points&, double at, double length);
/** Delete time: [from, to) goes; later points move earlier. */
void deleteTime (Points&, double from, double to, bool toggle);
} // namespace campus::autom
