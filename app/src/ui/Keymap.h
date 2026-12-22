// LKA Campus keymap (Spec 9, "Edit commands and keys", "Navigation"; Spec 8 recording keys). AGPLv3.
//
// Two layers (owner, 11 Dec 2026): FL Studio single letters for tools and navigation; Pro Tools
// (Windows) Ctrl, Alt, number-pad and recording keys. One table, so the menus, the help strip
// and the future keymap page in Settings all read the same thing.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>

namespace campus
{
enum class Command
{
    // transport
    playStop, record, discardPass, togglePrePostRoll, toggleLoopRecord, togglePunch, addVocalBooth,
    compTakeUp, compTakeDown, toggleMetronome, stayWhereStopped, goToStart, loopSelection, toggleLoop,
    // options
    audioSettings, pluginSettings,
    // file
    newSong, openSong, saveSong, saveSongAs, importAudio, exportSong,
    // edit
    undo, redo, split, heal, deleteSelection, duplicate, copy, cut, paste, muteClips, muteTrack,
    nudgeLeft, nudgeRight, crossfade, insertTime, deleteTime, addMarker, groupTracks, selectAll,
    // view
    zoomIn, zoomOut, zoom1, zoom2, zoom3, zoomSong, zoomSelection, waveTaller, waveShorter, waveReset, toggleBrowser, toggleHelp, toggleSnap, toggleMixer,
    // patterns (Specs 6, 13)
    insertPattern, showStepGrid, showPianoRoll, maximisePanel, collapsePanel,
    // inline VPitch (Spec 14)
    showPitch,
    // clip gain (Spec 17)
    toggleGainLine, clipGainUp, clipGainDown,
    // automation (Spec 18)
    showAutomationLane, keepLastMove, toggleAutomationFollowsEdits, suspendAutomation,
    // capture (Spec 19)
    capture, toggleCaptureBuffer,
    // sound browser (Spec 20)
    findSound, soundAlikeNext, soundAlikePrevious, toggleBrowserAutoHide,
    // render in place (Spec 21)
    renderInPlace, consolidate,
};

struct KeyBinding
{
    Command command;
    juce::String name;
    juce::String keyText;   // as shown to the user, e.g. "Ctrl+E"
    juce::String from;      // "FL Studio", "Pro Tools", "Campus"
    std::vector<juce::KeyPress> keys;
};

const std::vector<KeyBinding>& keymap();
const KeyBinding& bindingFor (Command);
/** The command a key press runs, if any. Tool letters are not here; see Tools.h. */
std::optional<Command> commandForKey (const juce::KeyPress&);
} // namespace campus
