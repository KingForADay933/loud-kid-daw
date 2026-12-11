# Campus app: the window and the arrangement timeline

Phase 1 piece: the first Campus you can click. The window in the Loud Kid look (Sunset tokens from LoudKidCore's `LkaLook`, as in the round 1 mockups), the arrangement timeline of [Spec 9](../docs/specs/09-arrangement-smart-cursor.md), and new, open, save and autosave on the session model in `model/`.

The window talks to the audio engine only through `campus::Transport` ([src/transport/Transport.h](src/transport/Transport.h)). The app plays it with `EngineTransport` ([src/audio](src/audio)): the engine in `engine/`, the audio device (ASIO first, then Windows Audio; Options > Audio settings), and Talent Show compiled in as the Kit track's instrument, loaded with the starter kit (CC0, `resources/starter-kit`, copied next to `Campus.exe` as `StarterKit`). Tests and screenshots use the silent `StubTransport`; `--no-audio` does too.

Not playing yet: the built-in effects (VStrip, Assembly and Honor Roll pass audio through until the mixer piece) and VST3 (Spec 11). With no limiter on the master yet, the starter kit's pads start at -12 dB so the demo song stays under 0 dBFS.

## Run it on Windows

From the **x64 Native Tools Command Prompt for VS**, in the repo folder:

```
cmake --preset windows
cmake --build --preset app
build\app\Campus_artefacts\Release\Campus.exe --demo
```

`--demo` writes a sample song ("Late Bus": two beats, a guitar loop with an automatic crossfade, a vocal with a drawn fade, markers and a loop range) to a temp folder and opens it. Without it, Campus opens a new song. Configuring downloads `loud-kid-audio` at the pinned commit with your own git sign-in, as `tools/lkc-smoke` does; `-DCAMPUS_LKA_DIR=<your clone>` uses a local clone instead.

Hear it without an interface: `Campus.exe --bounce late-bus.wav` plays the demo song through the engine offline and writes a WAV (`--seconds N`, default 12; `--pattern` plays Pattern mode; add a `.campus` path to bounce your own song). Keys: Space plays, Ctrl+Space records (with nothing armed it arms the selected audio or vocal track; save the song first), numpad 7 turns the metronome on and off.

Timeline tests (headless, no loud-kid-audio needed):

```
cmake --build --preset app-tests
build\app\CampusTimelineTests_artefacts\Release\CampusTimelineTests.exe
```

The last line should read `207 checks, 0 failed`.

## What is here

| Folder | What it does |
| --- | --- |
| `src/timeline/` | Headless timeline logic: the view (zoom, scroll, quick zoom levels), the snap grid that follows zoom, the tools and smart-tool zones, and every arrangement edit (`TimelineEditor`) with automatic crossfades on overlaps |
| `src/transport/` | `Transport`, the interface the window plays through, and the silent `StubTransport` |
| `src/audio/` | `EngineTransport` (engine + device + saved device settings), Talent Show as a built-in instrument, the starter kit |
| `src/ui/` | The app: top bar, sound browser, tool bar, ruler, track headers, lanes, overview strip, help strip, menus, keymap, files |
| `tests/` | `CampusTimelineTests` |

## Spec 9 coverage

Built: Draw (default), Paint, Slice, Slip, Mute, Delete, Select, Playback and Smart tools on FL's letters (tap to switch, hold to borrow); edges trim and top corners fade in every tool; Ctrl-drag range, Shift-drag copy and Alt for no snap in every tool; Shift+right-click clip menu; right-click deletes in Draw, Paint and Mute; double-click; Smart zones (6 px trim, 10 px fade corners, upper half select, lower half move, smaller zones on clips under 40 px); split, heal, delete (no ripple), duplicate, copy/cut/paste, mute clip and track, nudge, loop selection, crossfade (F), insert time, delete time, add marker, go to marker (numpad period, number, period), Ctrl-click marker to select to the next; FL navigation (Ctrl+scroll, Page Up/Down, Shift+1 to 5, Alt+A, Alt+F, Ctrl+right-drag box zoom and Ctrl+right-click back, middle-drag, overview strip, Home); stop returns to where playback started with N to stay; follow Page and Smooth, paused by moving the view; fade length and curve handles (Alt-click resets); automatic equal-power crossfades on overlaps, none on touching clips, no automatic edge fades; snap on by default, following zoom; help strip; sound browser with drag and drop; track headers with arm, mute, solo, rename, resize (Ctrl for all), group folding, Ctrl+G and Add track; waveform overviews built off the message thread.

Not yet (each waits on another piece): the step grid and piano roll in the bottom panel (double-click a pattern clip says so), vocal take lanes and swipe comping (Spec 8; comps show read-only), the fade box (Ctrl+F) and the crossover handle (the model's `setFade` has no crossover yet), punch markers, input pickers and FX-bus send knobs in the headers, the keymap page in Settings, Tab to transient (Phase 2), and the starter kit in the browser.
