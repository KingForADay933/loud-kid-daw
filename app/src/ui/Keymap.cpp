// LKA Campus keymap. AGPLv3.
#include "Keymap.h"

namespace campus
{
namespace
{
using K = juce::KeyPress;
using M = juce::ModifierKeys;
constexpr int ctrl = M::commandModifier, shift = M::shiftModifier, alt = M::altModifier;

K key (int code, int mods = 0) { return K (code, M (mods), 0); }

std::vector<KeyBinding> makeKeymap()
{
    return {
        { Command::playStop,         "Play / stop",              "Space",            "FL Studio / Pro Tools", { key (K::spaceKey) } },
        { Command::record,           "Record",                   "Ctrl+Space, F12, numpad 3", "Pro Tools", { key (K::spaceKey, ctrl), key (K::F12Key), key (K::numberPad3) } },
        { Command::discardPass,      "Stop and discard the pass", "Ctrl+Period",     "Pro Tools", { key ('.', ctrl) } },
        { Command::togglePrePostRoll, "Pre- and post-roll on / off", "Ctrl+K",       "Pro Tools", { key ('K', ctrl) } },
        { Command::toggleLoopRecord, "Loop record on / off",     "Alt+L",            "Pro Tools", { key ('L', alt) } },
        { Command::togglePunch,      "Punch markers on / off",   "Ctrl+Shift+P",     "Campus", { key ('P', ctrl | shift) } },
        { Command::addVocalBooth,    "Add vocal booth...",       "Ctrl+Shift+B",     "Campus", { key ('B', ctrl | shift) } },
        { Command::compTakeUp,       "Comp: take above",         "Up",               "Campus", { key (K::upKey) } },
        { Command::compTakeDown,     "Comp: take below",         "Down",             "Campus", { key (K::downKey) } },
        { Command::toggleMetronome,  "Metronome",                "Numpad 7",         "Pro Tools", { key (K::numberPad7) } },
        { Command::audioSettings,    "Audio settings...",        "",                 "Campus", {} },
        { Command::pluginSettings,   "Plug-ins...",              "",                 "Campus", {} },
        { Command::stayWhereStopped, "Stay where stopped",       "N",                "Campus", { key ('N') } },
        { Command::goToStart,        "Go to song start",         "Home",             "FL Studio", { key (K::homeKey) } },
        { Command::loopSelection,    "Loop selection",           "L",                "Campus", { key ('L') } },
        { Command::toggleLoop,       "Loop on / off",            "Ctrl+L",           "Campus", { key ('L', ctrl) } },
        { Command::newSong,          "New song",                 "Ctrl+N",           "Pro Tools", { key ('N', ctrl) } },
        { Command::openSong,         "Open song",                "Ctrl+O",           "Pro Tools", { key ('O', ctrl) } },
        { Command::saveSong,         "Save",                     "Ctrl+S",           "Pro Tools", { key ('S', ctrl) } },
        { Command::saveSongAs,       "Save as",                  "Ctrl+Shift+S",     "Pro Tools", { key ('S', ctrl | shift) } },
        { Command::importAudio,      "Import audio",             "Ctrl+Shift+U",     "Campus", { key ('U', ctrl | shift) } },
        // Spec 12 suggested Ctrl+E, but that is Split here (Pro Tools keys). Ctrl+Alt+B (Pro Tools'
        // Bounce Mix) went to Render in place with Spec 21 (Q58), so export takes Shift as well.
        { Command::exportSong,       "Export (WAV)...",          "Ctrl+Alt+Shift+B", "Campus", { key ('B', ctrl | alt | shift) } },
        { Command::undo,             "Undo",                     "Ctrl+Z",           "Pro Tools", { key ('Z', ctrl) } },
        { Command::redo,             "Redo",                     "Ctrl+Shift+Z",     "Pro Tools", { key ('Z', ctrl | shift), key ('Y', ctrl) } },
        { Command::split,            "Split",                    "Ctrl+E",           "Pro Tools", { key ('E', ctrl) } },
        { Command::heal,             "Heal",                     "Ctrl+H",           "Pro Tools", { key ('H', ctrl) } },
        { Command::deleteSelection,  "Delete",                   "Delete",           "Pro Tools", { key (K::deleteKey), key (K::backspaceKey) } },
        { Command::duplicate,        "Duplicate",                "Ctrl+D (or Ctrl+B)", "Pro Tools / FL Studio", { key ('D', ctrl), key ('B', ctrl) } },
        { Command::copy,             "Copy",                     "Ctrl+C",           "Pro Tools", { key ('C', ctrl) } },
        { Command::cut,              "Cut",                      "Ctrl+X",           "Pro Tools", { key ('X', ctrl) } },
        { Command::paste,            "Paste",                    "Ctrl+V",           "Pro Tools", { key ('V', ctrl) } },
        { Command::muteClips,        "Mute clip",                "Ctrl+M",           "Pro Tools", { key ('M', ctrl) } },
        { Command::muteTrack,        "Mute track",               "Shift+M",          "Campus", { key ('M', shift) } },
        { Command::nudgeLeft,        "Nudge left",               "Comma",            "Pro Tools", { key (',') } },
        { Command::nudgeRight,       "Nudge right",              "Period",           "Pro Tools", { key ('.') } },
        { Command::crossfade,        "Crossfade",                "F",                "Pro Tools", { key ('F') } },
        { Command::insertTime,       "Insert time",              "Ctrl+Shift+I",     "Campus", { key ('I', ctrl | shift) } },
        { Command::deleteTime,       "Delete time",              "Ctrl+Shift+Delete", "Campus", { key (K::deleteKey, ctrl | shift) } },
        { Command::addMarker,        "Add marker",               "M, numpad Enter",  "Pro Tools", { key ('M'), key (K::returnKey) } },
        { Command::groupTracks,      "Group tracks",             "Ctrl+G",           "Ableton", { key ('G', ctrl) } },
        { Command::selectAll,        "Select all clips",         "Ctrl+A",           "Pro Tools", { key ('A', ctrl) } },
        { Command::zoomIn,           "Zoom in",                  "Page Up",          "FL Studio", { key (K::pageUpKey) } },
        { Command::zoomOut,          "Zoom out",                 "Page Down",        "FL Studio", { key (K::pageDownKey) } },
        { Command::zoom1,            "Zoom to about 1 bar",      "Shift+1",          "FL Studio", { key ('1', shift), key ('!', shift) } },
        { Command::zoom2,            "Zoom to about 4 bars",     "Shift+2",          "FL Studio", { key ('2', shift), key ('@', shift) } },
        { Command::zoom3,            "Zoom to about 16 bars",    "Shift+3",          "FL Studio", { key ('3', shift), key ('#', shift) } },
        { Command::zoomSong,         "Zoom to whole song",       "Shift+4, Alt+A",   "FL Studio / Pro Tools", { key ('4', shift), key ('$', shift), key ('A', alt) } },
        { Command::zoomSelection,    "Zoom to selection",        "Shift+5, Alt+F",   "FL Studio / Pro Tools", { key ('5', shift), key ('%', shift), key ('F', alt) } },
        // Pro Tools' vertical audio zoom keys; here they work on one track, the last one selected.
        { Command::waveTaller,       "Waveform taller (last selected track)", "Ctrl+Alt+]", "Pro Tools", { key (']', ctrl | alt) } },
        { Command::waveShorter,      "Waveform shorter (last selected track)", "Ctrl+Alt+[", "Pro Tools", { key ('[', ctrl | alt) } },
        { Command::waveReset,        "Waveform height back to normal", "Ctrl+Alt+\\", "Campus", { key ('\\', ctrl | alt) } },
        { Command::toggleBrowser,    "Sound browser",            "F8",               "FL Studio", { key (K::F8Key) } },
        { Command::toggleBrowserAutoHide, "Auto-hide sound browser", "Shift+F8",     "Campus", { key (K::F8Key, shift) } },
        { Command::toggleHelp,       "Help strip",               "F1",               "Campus", { key (K::F1Key) } },
        { Command::toggleMixer,      "Mixer",                    "F9",               "FL Studio", { key (K::F9Key) } },
        { Command::toggleSnap,       "Snap on / off",            "Ctrl+Shift+N",     "Campus", { key ('N', ctrl | shift) } },
        { Command::insertPattern,    "Insert pattern at playhead", "Insert",         "Campus", { key (K::insertKey) } },
        { Command::showStepGrid,     "Step grid",                "F6",               "FL Studio", { key (K::F6Key) } },
        { Command::showPianoRoll,    "Piano roll",               "F7",               "FL Studio", { key (K::F7Key) } },
        { Command::showPitch,        "Pitch editor",             "Ctrl+Shift+T",     "Campus", { key ('T', ctrl | shift) } },
        { Command::maximisePanel,    "Maximise bottom panel",    "F11",              "Campus", { key (K::F11Key) } },
        { Command::collapsePanel,    "Collapse bottom panel",    "Shift+F11",        "Campus", { key (K::F11Key, shift) } },
        // Spec 17. Pro Tools on Windows uses Start+Shift+Up / Down for clip gain; Windows keeps
        // Start+Shift+Up for itself (stretch window), so Campus offers Ctrl+Shift.
        { Command::toggleGainLine,   "Clip gain line",           "Ctrl+Shift+Minus", "Pro Tools", { key ('-', ctrl | shift), key ('_', ctrl | shift) } },
        { Command::clipGainUp,       "Clip gain up 1 dB",        "Ctrl+Shift+Up",    "Pro Tools", { key (K::upKey, ctrl | shift) } },
        { Command::clipGainDown,     "Clip gain down 1 dB",      "Ctrl+Shift+Down",  "Pro Tools", { key (K::downKey, ctrl | shift) } },
        // Spec 18
        { Command::showAutomationLane, "Show automation of last touched control", "Ctrl+Alt+A", "Campus", { key ('A', ctrl | alt) } },
        { Command::keepLastMove,     "Keep last move",           "Ctrl+Alt+K",       "Campus", { key ('K', ctrl | alt) } },
        { Command::toggleAutomationFollowsEdits, "Automation follows edits", "",     "Pro Tools", {} },
        { Command::suspendAutomation, "Suspend automation",      "",                 "Campus", {} },
        // Spec 19
        { Command::capture,          "Capture",                  "Ctrl+Shift+C",     "Ableton Live", { key ('C', ctrl | shift) } },
        { Command::toggleCaptureBuffer, "Keep a capture buffer while armed", "",     "Campus", {} },
        { Command::findSound,        "Search sounds",            "Ctrl+F",           "Campus", { key ('F', ctrl) } },
        { Command::soundAlikeNext,   "Row sound: next sound-alike", "Alt+Down",      "Campus", { key (K::downKey, alt) } },
        { Command::soundAlikePrevious, "Row sound: previous sound-alike", "Alt+Up",  "Campus", { key (K::upKey, alt) } },
        // Spec 21
        { Command::renderInPlace,    "Render in place...",       "Ctrl+Alt+B",       "Pro Tools", { key ('B', ctrl | alt) } },
        { Command::consolidate,      "Consolidate",              "Alt+Shift+3",      "Pro Tools", { key ('3', alt | shift), key ('#', alt | shift) } },
    };
}

bool sameKey (const K& a, const K& b)
{
    auto norm = [] (int c) { return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c; };
    return norm (a.getKeyCode()) == norm (b.getKeyCode())
        && a.getModifiers().withoutMouseButtons() == b.getModifiers().withoutMouseButtons();
}
} // namespace

const std::vector<KeyBinding>& keymap()
{
    static const auto table = makeKeymap();
    return table;
}

const KeyBinding& bindingFor (Command c)
{
    for (auto& b : keymap())
        if (b.command == c) return b;
    return keymap().front();
}

std::optional<Command> commandForKey (const juce::KeyPress& k)
{
    for (auto& b : keymap())
        for (auto& bk : b.keys)
            if (sameKey (bk, k)) return b.command;
    return std::nullopt;
}
} // namespace campus
