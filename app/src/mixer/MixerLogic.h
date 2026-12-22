// LKA Campus mixer: what the mixer shows and which routes it offers (Spec 10). AGPLv3.
//
// Headless, so the timeline tests check it: strip order, the fader scale, the labels, which
// strips get an arrow in the routing view and which cables are drawn for a selected strip.
// The mixer panel (app/src/ui/MixerPanel) only draws this and calls SongEditor.
#pragma once
#include "Editor.h"

namespace campus::mixer
{
// ---- Fader scale ------------------------------------------------------------------------------
/** The fader's travel, 0 (bottom, -inf) to 1 (top, +6 dB). 0 dB sits at 0.8; below it the scale
    is even in dB down to -60 at the bottom, so the useful range gets most of the travel. */
double faderPosToDb (double pos);
double dbToFaderPos (double db);
inline constexpr double faderMaxDb = 6.0;
inline constexpr double sendMaxDb = 6.0;

/** "-inf", "0.0", "+1.5", "-12.3" */
juce::String formatDb (double db);
/** "C", "L18", "R40" (pan -1 to 1 shown as 0 to 50, like the mockup). */
juce::String panText (double pan);

// ---- Strips -----------------------------------------------------------------------------------
struct StripOrder
{
    std::vector<Track> scrolling;   // tracks and buses in song order (they scroll sideways)
    std::vector<Track> pinned;      // the mix bus, then the master (always in view, Spec 10)
};
StripOrder stripOrder (const Song&);

/** The mix bus, master and cue bus have no mute/solo buttons and are solo-safe (Spec 10). */
bool isSoloSafe (const Track&);
/** The mix bus and master cannot be deleted. */
bool isDeletable (const Track&);

/** FX buses are lettered in song order: A, B, C... */
juce::String fxLetter (const Song&, const juce::String& busId);
/** A send's label: "A Reverb" for an FX bus, the target's name otherwise, "SC Duck" style for
    a sidechain (prefixed "SC "). */
juce::String sendLabel (const Song&, const Send&);
/** Where a strip's output goes, for the output box: "Mix bus", "Master", "Main outs 1-2". */
juce::String outputLabel (const Song&, const Track&);

// ---- Routes -----------------------------------------------------------------------------------
/** Buses, groups, the mix bus and the master that `fromId` may output to (no loops, not itself;
    the master only goes to the main outputs). */
std::vector<Track> outputTargets (const Song&, const juce::String& fromId);
/** Strips that get an arrow in the routing view: buses `fromId` could send to that it does not
    feed yet (Spec 10, "Small arrow on another strip"). */
std::vector<Track> arrowTargets (const Song&, const juce::String& fromId);
/** Strips `fromId` may sidechain into: any strip but the master's input path loops and itself. */
std::vector<Track> sidechainTargets (const Song&, const juce::String& fromId);
/** Inserts on a strip that read a sidechain (Duck now; VST3 sidechain buses with Spec 11). */
std::vector<Insert> sidechainInserts (const Track&);

struct Cable
{
    enum class Kind { output, send, sidechain };
    juce::String from, to;          // track ids
    Kind kind = Kind::output;
    double levelDb = 0.0;           // sends; 0 for outputs
    juce::String sendId;            // sends and sidechains
    bool incoming = false;          // feeds the selected strip (drawn dimmer)
};
/** Every cable to draw for the selected strip: its output and sends (outgoing), and every strip
    that feeds it (incoming). */
std::vector<Cable> cablesFor (const Song&, const juce::String& selectedId);

// ---- Commands the routing view runs -------------------------------------------------------------
/** Click an arrow: a send at 0 dB (one undo step). Returns the send id, empty if refused. */
juce::String addSendAt0dB (SongDocument&, const juce::String& fromId, const juce::String& toId);
/** Right-click > Sidechain to this: a sidechain-only send, plus Duck on the target's first free
    slot when it has no insert that reads a sidechain. One undo step. */
juce::String sidechainTo (SongDocument&, const juce::String& fromId, const juce::String& toId);
/** True when `fromId` has a sidechain-only send into `toId`. */
bool isSidechained (const Song&, const juce::String& fromId, const juce::String& toId);
enum class SidechainRemoval
{
    none,        // there was no such sidechain
    removed,     // the sidechain is gone; the target had no Duck, or another strip still feeds it
    duckRemoved, // Duck went too: it was still at its defaults and nothing else feeds it
    duckKept     // nothing feeds Duck now, but it has settings or automation of its own, so it stays
};
/** The way back from sidechainTo. One undo step. */
SidechainRemoval removeSidechain (SongDocument&, const juce::String& fromId, const juce::String& toId);
/** "Route to this channel only": `toId` becomes the output, and normal sends to other buses go, so
    the strip isn't heard twice. FX and cue bus knobs and sidechains stay. One undo step. */
juce::Result routeOnlyTo (SongDocument&, const juce::String& fromId, const juce::String& toId);

enum class RouteAction { only, send, removeOutput, removeSend, sidechain, removeSidechain };
struct RouteOption
{
    RouteAction action;
    juce::String from, to;
    bool ticked = false;            // "only", when it is already so
};
/** The right-click menu of another strip's routing point while `selectedId` is selected: what the
    selected strip can do to it, then what it feeds into the selected strip and can stop feeding. */
std::vector<RouteOption> routeOptions (const Song&, const juce::String& selectedId, const juce::String& otherId);
/** The option's menu text, as read with `selectedId` selected. */
juce::String routeOptionText (const Song&, const RouteOption&, const juce::String& selectedId);
/** "+ FX bus": an FX bus with Reverb on it, then one with Delay, then empty ones ("FX 3"...), which puts a send knob on every
    strip (S1). Returns its id. */
juce::String addFxBus (SongDocument&);
/** "+ Bus": a plain bus, "Bus 1", "Bus 2"... */
juce::String addPlainBus (SongDocument&);
/** Track id and slot of an insert, found by its id (for plug-in windows). */
/** The insert's owner (a track, or a clip / comp FX range with clip FX, Spec 17) and slot. */
std::pair<juce::String, int> locateInsert (const Song&, const juce::String& insertId);
/** "Vocal 1", "Guitar / Loop (clip FX)", "Vocal 1 (comp FX)": for plug-in window titles. */
juce::String insertOwnerName (const Song&, const juce::String& ownerId);
} // namespace campus::mixer
