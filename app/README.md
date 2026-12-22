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

Time the timeline: `Campus.exe --pan-check` drags a busy song around with the middle mouse button, moves, trims and fades clips, and prints how long each step takes (`--library <folder>` adds a sample folder first). Scrolling and zooming must call `TimelineState::viewChanged()`, which redraws the timeline alone; `changed()` refreshes every panel. While a drag on the lanes is under way `changed()` also redraws the timeline alone, and the other panels catch up when the button is let go.

Hear it without an interface: `Campus.exe --bounce late-bus.wav` plays the demo song through the engine offline and writes a WAV (`--seconds N`, default 12; `--pattern` plays Pattern mode; add a `.campus` path to bounce your own song). Keys: Space plays, Ctrl+Space records (with nothing armed it arms the selected audio or vocal track; save the song first), numpad 7 turns the metronome on and off.

Timeline tests (headless, no loud-kid-audio needed):

```
cmake --build --preset app-tests
build\app\CampusTimelineTests_artefacts\Release\CampusTimelineTests.exe
```

The last line should read `345 checks, 0 failed`.

## What is here

| Folder | What it does |
| --- | --- |
| `src/timeline/` | Headless timeline logic: the view (zoom, scroll, quick zoom levels), the snap grid that follows zoom, the tools and smart-tool zones, and every arrangement edit (`TimelineEditor`) with automatic crossfades on overlaps |
| `src/transport/` | `Transport`, the interface the window plays through, and the silent `StubTransport` |
| `src/audio/` | `EngineTransport` (engine + device + saved device settings), Talent Show as a built-in instrument, VStrip, Assembly and Honor Roll as built-in inserts (`BuiltinInserts`), Reverb and Delay (`ModuleEffect`: one LoudKidCore module with presets, A/B, Compare and Wet only, Spec 25), Duck (the built-in sidechain compressor), the starter kit |
| `src/mixer/` | Headless mixer logic (Spec 10): fader scale, strip order, labels, which routes the routing view offers, cables, Add FX bus / Add bus, Sidechain to this |
| `src/ui/` | The app: top bar, sound browser, tool bar, ruler, track headers, lanes, overview strip, help strip, menus, keymap, files |
| `tests/` | `CampusTimelineTests` (timeline and mixer), `CampusEffectTests` (Reverb and Delay) and others |

## Spec 8 coverage (vocal booth, take lanes, comping)

**Add vocal booth** (top bar, Track menu, Ctrl+Shift+B) opens a panel over the timeline: track name, mic input (each input mono, then stereo pairs), headphones (only on interfaces with a second output pair; on a 2-output interface like the Scarlett 2i2 it says the headphones play the main mix and makes no cue bus), "direct monitor is on" (sets monitoring Off), VStrip preset (VStrip's factory presets, the default chain, or Off = bypassed), buffer size (the device's, for the whole app) with the round-trip latency and a warning above 12 ms, Arm now. Create is one undo step. With a booth already set up it offers "Add another vocal track on this booth".

**Take lanes** sit under each vocal track, newest on top: colour swatch, name (double-click to rename), 1-5 stars (click; same star clears; or select a take and press 1-5), Listen (plays that take whole instead of the comp). Right-click: rename, colour, delete (its comp ranges go silent, undoable), reveal the file. The arrow on the track header folds them; "Show" cycles All / 3 and up / 4 and up / 5 only (view only; a take the comp plays always shows). Monitor and input pickers are on the header.

**Comping**, in every tool: drag across a take lane = that range plays that take; click a take lane = the comp segment under the click switches take, edges kept; click a comp segment then Up / Down = the take above or below; drag a boundary = move the cut; drag the square on a boundary = its crossfade length (10 ms default, up to 1 s; Alt-click resets); Alt-drag on the comp lane = silence. Swipes follow snap (Alt = no snap); each is one undo.

**Recording**: Ctrl+Space / F12 / numpad 3. Stopped: punch markers if on, else the selection (it stays after the pass, so press again for another take), else from the playhead (pre-roll before it, no post-roll); pre-roll that does not fit before bar 1 is clicked in; pre- and post-roll from the "Roll" chip (2|1 bars; Ctrl+K toggles). Playing: punches in, then out (QuickPunch). Nothing armed: arms the selected vocal or audio track, else opens Add vocal booth. Ctrl+Period discards the pass (kept as unused audio). Alt+L loop record. Punch markers: Shift-drag the ruler's lower half, drag the pink flags, Ctrl+Shift+P or the Punch chip. Screenshot scenes 10 (take lanes) and 11 (booth panel); the demo song has a "Hook Vox" track with three takes.

Not yet: dragging the comp lane to move the comp and its takes together, routing the cue bus to a chosen headphone pair (only matters on 4+ output interfaces), the disk-light and gap flags in the transport bar, count-in.

## Spec 10 coverage (the mixer)

F9 or the Mixer button opens it as the bottom panel's Mixer tab, beside Step grid and Piano roll (the panel's Maximise fills the window; drag its top edge to resize). Built: a strip per track and bus, Mix bus and Master pinned on the right; all 8 insert slots (click empty for the built-ins, click to open the plug-in's own editor, dot to bypass, drag to reorder, right-click to replace or remove); the LKA chain compiled in (VStrip, Assembly, Honor Roll, from the pinned loud-kid-audio source) with parameters saved in the song as undo steps; send knobs (one per FX bus on every strip, 4 shown, wheel scrolls; drag, double-click 0 dB, right-click pre/post); pan (constant power for mono); fader -inf to +6 dB (double-click 0 dB, Ctrl-drag fine); peak + RMS meters with 2 s hold and a clip light; mute/solo (solo-safe Mix bus and Master); output picker that refuses loops; master loudness (momentary, short-term, integrated LUFS, true peak) read after Honor Roll; + FX bus and + Bus; the routing view (click a strip name: cables, arrows, click = send at 0 dB, Ctrl-click = output, right-click = sidechain, dashed sidechain cables, hovering a send lights its cable); Duck, Campus's own sidechain compressor, added automatically by Sidechain to this; VStrip runs with 0 latency on armed tracks (its live switch). Screenshot scenes 8 and 9.

Not yet: send knobs in the track headers and the thin cables beside them with the mixer closed, Split kit to strips (Spec 7), VST3 inserts (Spec 11), the "Start new songs with the LKA chain" preference page, and the "low-latency mix" switch.

## Spec 9 coverage

Built: Draw (default), Paint, Slice, Slip, Mute, Delete, Select, Playback and Smart tools on FL's letters (tap to switch, hold to borrow); edges trim and top corners fade in every tool; Ctrl-drag range, Shift-drag copy and Alt for no snap in every tool; Shift+right-click clip menu; right-click deletes in Draw, Paint and Mute; double-click; Smart zones (6 px trim, 10 px fade corners, upper half select, lower half move, smaller zones on clips under 40 px); split, heal, delete (no ripple), duplicate, copy/cut/paste, mute clip and track, nudge, loop selection, crossfade (F), insert time, delete time, add marker, go to marker (numpad period, number, period), Ctrl-click marker to select to the next; FL navigation (Ctrl+scroll, Page Up/Down, Shift+1 to 5, Alt+A, Alt+F, Ctrl+right-drag box zoom and Ctrl+right-click back, middle-drag, overview strip, Home); stop returns to where playback started with N to stay; follow Page and Smooth, paused by moving the view; fade length and curve handles (Alt-click resets); automatic equal-power crossfades on overlaps, none on touching clips, no automatic edge fades; snap on by default, following zoom; help strip; sound browser with drag and drop; track headers with arm, mute, solo, rename, resize (Ctrl for all), group folding, Ctrl+G and Add track; waveform overviews built off the message thread; waveform height per track (track menu, Ctrl+Alt+] / [ / \ on the last selected track), a picture setting that never touches the sound.

Not yet (each waits on another piece): the step grid and piano roll in the bottom panel (double-click a pattern clip says so), vocal take lanes and swipe comping (Spec 8; comps show read-only), the fade box (Ctrl+F) and the crossover handle (the model's `setFade` has no crossover yet), punch markers, input pickers and FX-bus send knobs in the headers (they are in the mixer), the keymap page in Settings, Tab to transient (Phase 2), and the starter kit in the browser.

## VST3 hosting and WAV export (Specs 11, 12)

- `src/plugins/`: `PluginCatalog` (plugins.json scan cache, blocked list, Recent), `PluginScanner`
  + `CampusScan` helper (`scan/ScanMain.cpp`, one file per process, 30 s limit, then a second try with 5 min; `Vst3Listing` reads shells such as
  WaveShell without starting their plug-ins), `Vst3Insert`
  (a VST3 as an engine Processor: stereo/mono layouts, side-chain bus, play head, NaN guard,
  state bytes), `CrashMarker` (which plug-in was running), `PluginHost` (the app's one service).
- `src/export/ExportLogic` (headless: settings, names, ranges, tail, TPDF dither, loudness range,
  report) and `src/audio/Exporter` (offline render through a fresh engine, pre-roll, latency trim).
- UI: `PluginPicker` (slot menus and search), `PluginsWindow` (Options > Plug-ins),
  `ExportPanel` (File > Export, Ctrl+Alt+Shift+B).
- `Campus --export out.wav [--mix] [--bits N] [song]` and `Campus --scan-plugins`.
- Tests: `CampusPluginTests` (preset `plugin-tests`) builds two tiny VST3s (`tests/plugins`) and
  runs them through CampusScan, the engine, save/reopen and the exporter.
