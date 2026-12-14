// LKA Campus: writing automation by moving controls (Spec 18, "Writing modes", "Keep last move"). AGPLv3.
//
// Every control that a lane can drive (mixer fader, pan, mute, sends, insert bypass, plug-in
// parameters) reports its grabs, moves and releases here. Depending on the lane's mode and the
// transport, the move either goes to the song as usual (no lane, Off, an empty Read lane) or is
// played live through the engine's lane override, and written to the lane when the pass ends:
//
//   Read   held: plays while held, snaps back on release; nothing written (but remembered for
//          Keep last move)
//   Touch  held: plays and writes while held; glides back to the lane over 250 ms
//   Latch  writes from the first touch until playback stops, holding its last value
//   Write  writes the whole time the transport runs, touched or not; drops to Latch after
//
// Each lane's pass is one undo step, saved when playback stops, thinned to 0.5 dB / 1 % (Spec 18).
// Headless: the timeline tests drive it with the silent transport.
#pragma once
#include "Editor.h"
#include "Transport.h"
#include <map>

namespace campus
{
/** Which control: a track's strip control, or an insert's parameter (Automation.h ids). */
struct ParamRef
{
    juce::String trackId, param, insertId;
    bool isValid() const { return trackId.isNotEmpty() && param.isNotEmpty(); }
    juce::String key() const { return trackId + "|" + param + "|" + insertId; }
    bool operator== (const ParamRef& o) const { return key() == o.key(); }
};

class AutomationWriter
{
public:
    AutomationWriter (SongDocument&, Transport&);

    void setDocument (SongDocument&);
    /** The range of a parameter (strip controls are known; plug-ins ask the engine). */
    std::function<autom::Range (const ParamRef&)> rangeOf;

    // ---- From the controls --------------------------------------------------------------------
    /** Mouse down on a control. True = automation took it: the caller must not write the song
        (it calls move() and release() instead). False = change the song as usual. */
    bool grab (const ParamRef&, double value);
    /** A held control moved (or, when grab() said false, a normal move: remembered for Keep last
        move while playing). Returns true when automation has it. */
    bool move (const ParamRef&, double value);
    void release (const ParamRef&);
    /** A one-shot change (a mute click, a bypass toggle): grab, move and release in one. */
    bool set (const ParamRef&, double value);

    /** What a control should show now: held or latched value, else the lane at the playhead,
        else `own` (the song's value). */
    double displayValue (const ParamRef&, double own) const;
    /** True when the control has a lane that plays (it follows the lane). */
    bool isAutomated (const ParamRef&) const;
    /** True when the control has a lane with something on it (the dot on the control). */
    bool hasLaneData (const ParamRef&) const;
    /** The lane for a control, or invalid. */
    AutoLane laneFor (const ParamRef&) const;

    /** Call often (the window's timer, about 30 times a second): follows the transport, records
        latched and Write lanes, and saves passes when playback stops. */
    void tick();

    // ---- Keep last move (Spec 18) ------------------------------------------------------------
    /** Ctrl+Alt+K / right-click: writes the last move made on the control while playing in Read
        into its lane (made if needed), one undo step. False when there is no move to keep. */
    bool keepLastMove (const ParamRef&);
    bool hasLastMove (const ParamRef&) const;
    /** The control last grabbed (Ctrl+Alt+A shows its lane). */
    ParamRef getLastTouched() const { return lastTouched; }
    /** Something to tell the user ("Writing Fader (Touch)"), cleared when read. */
    juce::String takeMessage() { auto m = message; message.clear(); return m; }

    static constexpr double touchGlideMs = 250.0;   // Spec 18 Q33

private:
    struct Pass
    {
        double from = 0, to = 0;
        std::vector<std::pair<double, double>> values;  // (tick, value)
    };
    struct Live
    {
        ParamRef ref;
        juce::String laneId;
        autom::Mode mode = autom::Mode::read;
        double value = 0;
        bool held = false;        // the mouse is on the control
        bool latched = false;     // Latch / Write: keeps playing its value after release
        bool recording = false;   // a pass segment is open
        std::vector<Pass> passes;
    };

    double nowTick() const;
    autom::Range range (const ParamRef&) const;
    bool lanePlays (const AutoLane&) const;
    void record (Live&, double tick, double value);
    void closeSegment (Live&);
    void startWriteLanes();
    void commit();
    void forget (Live&);
    juce::String nameOf (const ParamRef&) const;
public:
    /** The control's own value in the song (what plays without automation). */
    double ownValue (const ParamRef&) const;
private:

    SongDocument* doc;
    Transport& transport;
    std::map<juce::String, Live> live;                          // by ParamRef::key()
    std::map<juce::String, std::vector<std::pair<double, double>>> currentMove, lastMove;
    ParamRef lastTouched;
    bool wasPlaying = false;
    double lastTick = -1;
    juce::String message;
};
} // namespace campus
