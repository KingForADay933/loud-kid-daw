# LKA Campus Spec 11: VST3 Plug-in Hosting

Status: draft for owner review, 10 Dec 2026. Phase 1 spec; no code until approved.

## Goal

Users can load the VST3 effects and instruments they already own, on any insert slot or as an instrument track, and a broken plug-in never costs them a song. VST3 is the only third-party format at MVP (owner decision; CLAP in Phase 3). Hosting goes through JUCE's VST3 support; the VST3 SDK is MIT-licensed since October 2025, so it fits AGPLv3. This spec covers finding plug-ins, loading them, running them inside Spec 3's engine, and what happens when one misbehaves.

## Finding plug-ins

Campus scans for plug-ins in a separate helper process, so a plug-in that crashes while being scanned takes down the helper, not Campus.

1. **Folders.** The standard Windows folder `C:\Program Files\Common Files\VST3` is always scanned. Users can add more folders in Preferences > Plug-ins.
2. **When.** The first launch scans everything (with a progress bar and a Skip button). Later launches scan only new or changed files, in the background, so startup is never held up.
3. **Helper process.** `CampusScan.exe` loads each plug-in, reads its name, vendor, version, category and VST3 class id, and reports back. If it crashes on one file, that file goes on the blocked list and the scan carries on. A file that takes more than 30 seconds is put aside and tried once more, with a 5-minute limit, after all the others; it is blocked only if that fails too.
   - **Shells.** One file can hold hundreds of plug-ins (Waves' WaveShell). For a file with more than 8 plug-ins, or one named WaveShell, the scan reads the file's own list and starts none of them. Starting them all took over a minute on a real WaveShell, and one that crashed on start lost the whole shell.
4. **Blocked list.** Shown in Preferences > Plug-ins with the reason ("crashed while scanning", "timed out"). Each entry has "Try again". An entry can be one plug-in inside a shell; the rest of the shell stays available. A plug-in that crashes Campus while it is being loaded is blocked at the next launch, because a song that uses it could not open otherwise.
5. **Cache.** Results are kept in `%APPDATA%\Loud Kid Audio\Campus\plugins.json`, not in any song, so a song never depends on one machine's scan.

LKA products in the list are shown once, as built-ins (Spec 10). If the VST3 versions of VStrip, Assembly or Honor Roll are installed, they are hidden from the list by default so users do not load the plug-in when they meant the built-in.

## Choosing a plug-in

Clicking an empty insert slot or "Add instrument" opens one list: built-ins first, then VST3 effects (or instruments) grouped by vendor, with a search box and a "Recent" group of the last 10 used. The full browser with tags arrives in Phase 2.

| Where | Shows |
| --- | --- |
| Insert slot on any strip | Built-in effects, then VST3 effects |
| "Add instrument" / Instrument track's instrument slot | Talent Show, then VST3 instruments |

## Running a plug-in

A VST3 runs inside the engine like any other node (Spec 3), with the format's own rules on top.

- **Threads.** Plug-ins are created, opened, closed and destroyed on the message thread, as VST3 requires, and prepared before they join a playback graph. Processing happens only on the audio thread; parameter changes from the plug-in's own window come back through JUCE's listener and are written into the model as commands, so they undo like anything else.
- **Bus layouts.** Phase 1 offers mono and stereo. An effect is asked for the track's channel count first, then stereo; if it accepts neither, it cannot go on that track and the list says why. A plug-in's side-chain input bus, when it has one, is offered to the routing view's "Sidechain to this" and to its own sidechain picker (Spec 10; owner adopted, 11 Dec 2026, behavior study S2). Extra outputs are not connected in Phase 1, but Campus keeps them on and throws their audio away, because some plug-ins (Omnisphere 2.8.5) write to every output even when it is off and would crash Campus.
- **Instruments.** A VST3 instrument receives MIDI from the step grid (note rows, Spec 6) and from a MIDI keyboard when its track is armed. Its main stereo output feeds the track's strip; extra outputs are ignored in Phase 1.
- **Tempo and transport.** Plug-ins get the song's tempo, time signature, play state and position every block, so tempo-synced delays and arpeggiators follow the song.
- **Latency.** Each plug-in's reported latency goes into delay compensation (Spec 3). A plug-in that changes its latency (a lookahead turned on) triggers a graph rebuild. On an armed track, any VST3 insert over 64 samples is skipped while monitoring and marked "live" on the header (Spec 3).
- **Editors.** A plug-in's own window opens floating, titled "Track name: Plug-in name", and stays on top of Campus. It opens by itself when you put the plug-in in a slot (owner, 22 Dec 2026), but not when a song opens. Windows reopen where they were. Plug-ins that do not support resizing are not resized.
- **State.** Saved to `Plugins/<insert id>.vst3state` as the plug-in's own bytes, untouched; a song opened without the plug-in keeps its slot and state (Spec 2).
- **Offline rendering.** During export (Spec 12) every plug-in is told it is rendering offline, so plug-ins that offer higher quality offline can use it.

## When a plug-in misbehaves

Third-party plug-ins run in Campus's own process in Phase 1; the optional out-of-process "safe mode" is Phase 3 (design plan). So the goal now is: detect what can be detected, and never lose work when something cannot be.

| What happens | What Campus does | What the user sees |
| --- | --- | --- |
| Plug-in fails to load on song open | Slot kept, state kept, audio passes through dry (Spec 2) | Slot marked "missing" with the plug-in's name |
| Plug-in produces NaN or infinite samples | That insert's output is replaced with silence for the rest of the block, and the insert is bypassed | Slot marked "bypassed: bad output", with "Turn back on" |
| Plug-in takes too long (the block finishes late more than 10 times in 2 seconds while it is the slowest node) | Nothing automatic; the CPU readout names the slowest plug-in | A hint naming the plug-in |
| Plug-in crashes Campus | Autosave (Spec 2) and the take files written so far (Spec 4) survive. On relaunch, Campus offers to open the song with that plug-in's slots bypassed | A recovery dialog naming the plug-in that was running when it crashed |

- Campus records which plug-in was processing when a crash happened by writing each node's id to a small memory-mapped file just before that node runs, which the relaunch reads. This is cheap enough for the audio thread (one atomic write per node).
- A plug-in that crashed Campus twice is offered for the blocked list.

## Open questions

Each has a default the build uses unless the owner changes it.

- [ ] **Scan in a helper process.** Default: yes, with a 30-second limit per file, one 5-minute second try, and a blocked list.
- [ ] **Background rescans.** Default: full scan on first launch, then only new or changed files, in the background.
- [ ] **Hide installed VST3 copies of LKA plug-ins.** Default: yes, the built-ins are shown instead.
- [x] **Side-chain inputs.** Connected in Phase 1 through Spec 10's routing view (owner, 11 Dec 2026).
- [ ] **Extra outputs.** Default: not in Phase 1.
- [ ] **Bad output (NaN) handling.** Default: silence that insert and bypass it, with a visible "Turn back on".
- [ ] **Crash recovery opens the song with the suspect plug-in bypassed.** Default: offered, not forced.
- [ ] **Plug-in windows.** Default: floating windows on top of Campus, reopened where they were.
