# LKA Campus Spec 31: Plug-in Safe Mode and Freeze

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

A plug-in that crashes must never take the song down with it, and a heavy plug-in must never stop a session from playing. **Safe mode** runs chosen third-party plug-ins in a separate process (the design plan's "optional out-of-process safe mode; the LKA chain stays in-process"). **Freeze** renders a heavy track to audio behind the scenes and swaps it back when the user wants to edit; Spec 21 left Freeze out of Phase 2.

## Safe mode

### What it is

A helper process, `CampusHost.exe` (and `CampusHost` on macOS later, Spec 32), loads one or more third-party plug-ins and processes their audio through shared memory. If the helper crashes, Campus keeps running: the slot goes silent (or dry), says "plug-in crashed", and offers **Restart**, which relaunches the helper and restores the plug-in's last saved state.

### Which plug-ins run there

| Setting (Preferences > Plug-ins) | Behaviour | Default |
| --- | --- | --- |
| Off | Everything in Campus's process, as in Phase 1 | |
| Only plug-ins that have crashed | A plug-in named by the crash marker (Spec 11) or that failed the scan once moves to safe mode automatically | Yes |
| All third-party plug-ins | Every VST3 and CLAP runs in the helper | |

Each insert also has **Run in safe mode** in its right-click menu. Built-ins (the LKA chain, effects and generators) always run in-process.

### How it works

- **One helper per plug-in vendor**, so one vendor's crash does not take down another's plug-ins, and plug-ins from one vendor that share code stay together.
- **Audio.** Each block is copied into a shared-memory ring, the helper is woken, processes, and writes back. The host waits for the result in the same block with a spin-then-wait, so safe mode adds **no extra latency** when the helper keeps up. If the helper misses the block deadline, the insert outputs the previous block's audio faded out and the CPU readout names it; three misses in a row add one block of latency to that insert (reported to delay compensation, Spec 3) until playback stops.
- **Windows.** The plug-in's editor opens in the helper's own window, parented to stay on top of Campus, with the same title, position memory, Pin and Keys toggle as in-process plug-ins (PR 28).
- **State, automation, MIDI and transport** go through the same shared memory; nothing in the model changes.
- **Cost.** About 1 to 3 % CPU per helper on top of the plug-in; the help text says so.

### On a crash

1. The slot is bypassed and marked "crashed in safe mode", the song keeps playing.
2. A toast offers **Restart plug-in** (state from the last save or autosave, plus any parameter values Campus already knows).
3. Two crashes in one session offer the blocked list, as Spec 11 does.

## Freeze

- Right-click a track header > **Freeze** (Ctrl+Alt+F). Campus renders the track's clips through its instrument and inserts (Render in place's "With inserts" path, Spec 21) to a hidden file in `Cache/freeze/`, then plays that file and unloads the plug-ins from the graph, freeing their CPU.
- A frozen track shows a snowflake on its header and greys its inserts. Its clips can still be moved, copied and deleted (the frozen audio follows), but not edited inside.
- Opening a frozen insert, or editing a clip's notes, asks "Unfreeze to edit?" Unfreeze is instant (the plug-ins reload and the cache file is dropped).
- **Flatten** turns a frozen track into a plain Audio track (the Render in place result), as a separate, visible step.
- Freeze files are cache: they are not part of the song folder's audio, and are rebuilt if missing.

## What is saved

Inserts gain `safeMode: true` when the user chose it. Tracks gain `frozen: true` and the cache file's hash. `formatVersion` goes up by one.

## Open questions

- [ ] **106. Safe mode default.** Default: only plug-ins that have crashed or failed a scan.
- [ ] **107. Helper grouping.** Default: one helper per vendor.
- [ ] **108. Late helper.** Default: no added latency until three missed blocks, then one block for that insert until stop.
- [ ] **109. Freeze key.** Default: Ctrl+Alt+F.
- [ ] **110. Freeze edits.** Default: frozen clips can move but not be edited inside; editing asks to unfreeze.
