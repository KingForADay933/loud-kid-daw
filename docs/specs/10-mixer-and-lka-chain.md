# LKA Campus Spec 10: Mixer and the Built-in LKA Chain

Status: draft for owner review, 10 Dec 2026. Phase 1 spec; no code until approved.

## Goal

Every track is mixed the moment it exists, and a new song sounds finished by default: VStrip on every vocal, Assembly on the mix bus, Honor Roll on the master. The user never patches a cable to hear something. This spec covers the auto-routed mixer, the channel strip, and how the three LKA processors (plus Talent Show, Spec 7) are compiled into Campus. It builds on Spec 1 (mixer objects), Spec 3 (graph, delay compensation, monitor path) and Spec 5 (LoudKidCore sharing).

## Default routing

```mermaid
flowchart LR
    V["Vocal tracks<br/>VStrip"] --> MB
    K["Instrument tracks<br/>(Talent Show, VST3)"] --> MB
    A["Audio tracks"] --> MB
    FX["FX buses and groups<br/>(reverb, delay, drum group...)"] --> MB
    MB["Mix bus<br/>Assembly"] --> M["Master<br/>Honor Roll"]
    M --> OUT["Main outputs"]
    V & K & A -. "pre-fader cue sends<br/>(only with a 2nd output pair)" .-> CUE["Cue bus"] --> HP["Headphone outputs"]
```

- **Every new track gets a strip** routed to the mix bus, named and coloured like its track. There is no unrouted state.
- **The mix bus and master always exist** (Spec 1). The mix bus can be routed around (a track's output set straight to the master) but not deleted.
- **Three kinds of bus,** all routed to the mix bus when made. A bus can feed another bus; the mixer refuses a route that would make a loop.
    - **FX bus** ("Add FX bus"): for shared effects such as a reverb or delay. Making one puts a send knob for it on every strip, existing and future, at -inf dB, labelled with the bus's letter and name (A Reverb, B Delay...). Turning the knob is the whole job (owner adopted Ableton's return tracks, 11 Dec 2026, behavior study S1). Pre or post fader is set on the bus (default post) and can be flipped on one send. Sends between FX buses are off until turned on in the bus's menu, to prevent feedback. New songs start with no FX buses until Campus ships its own reverb and delay.
    - **Group** (Ctrl+G on selected tracks, Spec 9): a folder track whose strip is the bus its tracks feed (S3).
    - **Bus** ("Add bus"): a plain bus that strips can be routed to by output or by a send made in the routing view. It adds no knobs anywhere.
- **Kit strips.** A Talent Show kit is one strip until "Split kit to strips" (Spec 7) adds one strip per active group output, in a Group whose strip is the kit's strip.
- **Cue bus** only when "Add vocal booth" made one (Spec 8). It is an FX bus whose sends default to pre-fader and whose output is the headphone pair.

## The channel strip

The mixer sits in the bottom panel (swapping with the grid) or on a second screen (design plan).

**Strip width and scrolling** (owner, 11 Dec 2026): strips are narrow (about 120 px, the master a little wider), with long names and plug-in names shortened and shown whole on hover. Track and bus strips scroll sideways; the Mix bus and Master stay pinned on the right, so the master meters are always in view.

Each strip, top to bottom:

| Part | Range and behaviour | Default |
| --- | --- | --- |
| Inserts | 8 slots, all always shown (owner, 11 Dec 2026). Click an empty slot for the built-ins and VST3 list (Spec 11). Drag to reorder. Each slot has bypass | Empty, except the defaults below |
| Sends | One knob per FX bus, made automatically, plus any sends made in the routing view; 4 shown, the rest scroll. Level -inf to +6 dB, pre or post fader. The same knobs show in the track header (Spec 9) | One per FX bus, at -inf dB |
| Pan | Mono tracks: constant-power pan, -3 dB at centre. Stereo tracks: balance | Centre |
| Fader | -inf to +6 dB, double-click for 0 dB, Ctrl-drag for fine moves | 0 dB |
| Meter | Peak with 2 s hold, plus RMS. Clip light at 0 dBFS, click to reset | Shown |
| Mute, solo | Solo in place. The mix bus, master and cue bus are solo-safe, so soloing a track still plays it through Assembly and Honor Roll | Off |
| Output | Mix bus, another bus, or the master | Mix bus |

- Fader, pan, mute, solo and send levels move without rebuilding the graph (Spec 3); adding or moving an insert or send rebuilds it.
- **Master meters.** The master strip adds LoudKidCore's loudness (momentary, short-term, integrated LUFS) and true-peak meters, fed by Spec 3's meter taps. They read the signal after Honor Roll, so they show what export will produce.
- **Bypass keeps timing.** A bypassed insert still delays its dry signal by its reported latency, so bypassing Honor Roll does not shift the song against anything, and toggling bypass never rebuilds the graph.

## Routing view

Routing is shown, not hidden in menus: selecting a strip draws its cables (owner adopted FL Studio's mixer routing, 11 Dec 2026, behavior study S2).

| What is drawn | Meaning |
| --- | --- |
| Solid cable from the selected strip | Its output and each send, brighter when the level is higher |
| Dimmer cable into the selected strip | A strip that feeds it |
| Dashed cable | A sidechain feed |
| Small arrow on another strip | The selected strip may send there. Strips that would make a loop show no arrow |

- **Click an arrow** to add a send to that strip at 0 dB. **Ctrl-click** it to make that strip the output instead. **Right-click** it for a menu: route to this channel only, also send to it, or sidechain to it.
- **Route to this channel only** makes that strip the output and removes normal sends to other buses. FX and cue sends and sidechains stay.
- **Click a cable's end** (the ring on the other strip) for the same menu with what can be removed: the output, the send, the sidechain. A strip whose output is removed has no output and is heard only through its sends. The mix bus, cue bus and master always keep theirs.
- **Click the orange x** on the strip at the other end of a sidechain to remove it. It shows from both ends: with the source selected it is on the ducked strip, with the ducked strip selected it is on the source. Right-clicking a strip's name lists the same removals.
- **Dragging a strip's name sideways** reorders the strips, and the playlist's tracks with them (one shared order). It never changes routing or groups. The mix bus and master stay pinned.
- **Hovering a send knob** lights its cable, in the mixer or in a track header.
- With the mixer closed, the selected track's cables show as thin lines beside the track headers.

### Sidechain

A sidechain send carries audio to a plug-in's sidechain input without being heard on that bus. "Sidechain to this" makes a send marked sidechain-only and offers the target strip's inserts that have a sidechain input: built-ins that support one, and VST3 plug-ins with a sidechain bus (Spec 11). The source still plays through its own output. A plug-in's sidechain picker lists every strip, so it can also be set from the plug-in side.

Removing a sidechain also removes the Duck on the target when nothing else feeds it and its settings are untouched. A Duck with changed settings or automation stays.

## Finished by default

| Where | Built-in | Setting it starts on | Can be removed |
| --- | --- | --- | --- |
| Every vocal track | VStrip | The preset picked in "Add vocal booth" (default: VStrip's default chain) | Yes |
| Mix bus | Assembly | Assembly's default settings | Yes |
| Master | Honor Roll | Honor Roll's default settings | Yes |

Each one is a normal insert: it can be bypassed, swapped for a VST3, or deleted, and the choice is saved with the song. A preference, "Start new songs with the LKA chain", is on by default; turning it off makes new songs start with empty mix bus and master slots.

## Compiling the LKA processors in

VStrip, Assembly, Honor Roll and Talent Show run inside Campus as internal processors: the plug-ins' own processing code, built from the pinned `loud-kid-audio` source (Spec 5's `CAMPUS_LKA_SOURCE_DIR`), not loaded as VST3 files. That gives one sound everywhere, no missing-plug-in case (Spec 2) and no plug-in scan for the core chain.

1. **One static library per product.** Campus's CMake builds each plug-in's `Source/` files into its own library, with that plug-in's own definitions (`VSTRIP_VERSION_STRING` and so on), against the same JUCE 9.0.6 and LoudKidCore. Factory presets come along, since they are generated source files.
2. **One wrapper type.** A `BuiltinInsert` holds the product's `juce::AudioProcessor` subclass (`vstrip::VStripProcessor`...) and gives the engine the same interface a VST3 insert has: prepare, process, latency, parameters, state, editor. The engine does not care which kind it is playing.
3. **Their own editors.** The product's editor opens in a Campus window, unchanged. Because Campus defines `lkc::productSettingsName()` as `"Campus"` (Spec 5), every built-in editor shares Campus's theme setting.
4. **Saved state.** Parameters as a readable map with `stateVersion`, plus an `extra` object for anything beyond parameters, as Spec 2 already defines. The plug-ins' own migration code upgrades old state.
5. **Pinned versions.** A Campus release carries exactly the plug-in versions at its pin. A song saved by a newer built-in (a higher `stateVersion`) opens read-only, as Spec 2 requires for newer files.

### Symbol clashes to fix first (in the plug-in repo)

Two functions are defined once in every plug-in, so linking four plug-ins into one app fails on duplicates:

| Symbol | Where each plug-in defines it | Status |
| --- | --- | --- |
| `lkc::productSettingsName()` | `Source/PluginEditor.cpp` | Already noted in Spec 5 as the Phase 1 settings-name clash |
| `createPluginFilter()` | `Source/PluginProcessor.cpp` | Found while writing this spec; same kind of fix |

Both fixes are the same small change in `loud-kid-audio`: move each plug-in's two definitions into its own `Source/PluginEntry.cpp`, which the plug-in target compiles and Campus leaves out. It changes no processing code, and the usual byte-for-byte render proof (AGENTS.md rule 6) shows no plug-in's sound moved. That change is its own PR in the plug-in repo, followed by a pin bump here (Spec 5); this spec does not make it.

### VStrip while monitoring

VStrip reports 1.5 ms of latency (72 samples at 48 kHz) even with its optional limiter off, which is over Spec 3's 64-sample monitor cutoff, so the monitor path would skip VStrip entirely and the singer would hear a dry voice. Spec 3's default already says VStrip should run live with only its limiter skipped. To make that possible, `BuiltinInsert` gets a "live" switch that Campus turns on for armed tracks; VStrip answers it by skipping the limiter's lookahead delay and reporting 0 samples. This is a VStrip change in the plug-in repo that only Campus calls, so VStrip in other DAWs is unaffected. Assembly (77 samples) and Honor Roll (857) are on buses, so they are only skipped when the user turns on Spec 3's "low-latency mix" switch.

## Open questions

Each has a default the build uses unless the owner changes it.

- [x] **Insert slots per strip.** 8, all shown on every strip (owner, 11 Dec 2026).
- [ ] **Pan law.** Default: constant power, -3 dB at centre, for mono tracks; balance for stereo tracks.
- [ ] **Fader range.** Default: -inf to +6 dB.
- [ ] **LKA chain on new songs.** Default: on, at each product's default settings, with a preference to turn it off.
- [ ] **Bypass keeps latency.** Default: yes, so bypass never shifts timing or rebuilds the graph.
- [ ] **Built-in editors.** Default: the plug-ins' own editors, unchanged, in Campus windows.
- [ ] **Symbol-clash fix.** Default: move `productSettingsName()` and `createPluginFilter()` into a `PluginEntry.cpp` per plug-in, as its own plug-in-repo PR with render proof, before the first Campus build that links them.
- [ ] **VStrip live switch.** Default: VStrip skips its limiter's lookahead while monitoring inside Campus, so the singer hears VStrip with 0 added latency.
- [x] **Sends.** An FX bus puts a send knob on every strip automatically; the cue bus is an FX bus defaulting to pre-fader (owner, 11 Dec 2026).
- [x] **Routing view.** Selecting a strip draws its cables; arrows make sends; right-click makes a sidechain (owner, 11 Dec 2026).
- [x] **Groups.** Ctrl+G makes a group track that is also a bus (owner, 11 Dec 2026).
- [ ] **FX buses in new songs.** Default: none until Campus has its own reverb and delay, then two (Reverb and Delay).
