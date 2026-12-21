# LKA Campus: specs

LKA Campus is the full product name of the Loud Kid Audio DAW (owner decision, 9 Dec 2026). "Campus" is the short name used inside the app and in these specs. Per the owner's rule, no code is written until the owner approves a spec.

## Phase 0 (foundation)

| Spec | Covers |
| --- | --- |
| [1. Session model](01-session-model.md) | Song objects, beat- and time-locked positions, ids, pattern linking toggle, takes and comps, commands and undo |
| [2. Session file format](02-session-file-format.md) | Song folder, JSON session file, audio files, plug-in state, versioning, saving and crash recovery |
| [3. Engine threading model](03-engine-threading.md) | Threads, audio-thread rules, playback graph swap, delay compensation, monitor path, engine spike gate |
| [4. Recording path](04-recording-path.md) | Capture to take file, record states, pre-roll, punch and loop, latency placement, monitoring, failures |
| [5. Sharing LoudKidCore](05-shared-code.md) | How Campus builds against LoudKidCore from the plug-in repo: pinned fetch, local-clone switch, smoke test |

Also: [name check](../name-check.md) for "Campus".

## Phase 1 (MVP alpha)

Phase 1 is the smallest app in which one person makes a beat, tracks and comps a vocal over it, and exports a mastered song. Its gate is one full song made in Campus alone. These specs build on Specs 1 to 5 and change nothing in them, except two small additions noted in their own text: an `Exports/` folder in the song folder (Spec 12) and a "live" switch for VStrip (Spec 10).

On 11 Dec 2026 the owner chose which behaviors Campus takes from FL Studio, Ableton, Pro Tools and LMMS (the behavior study). Those picks revised Specs 1, 4, 6, 8, 9, 10, 11, 13, 16, 17, 18, 19 and 21; each change names its study item (R1, M2, T4...).

| Spec | Covers |
| --- | --- |
| [6. Step grid and patterns](06-step-grid-and-patterns.md) | The grid open on launch, hit rows and note rows, the pattern pool, pattern clips, Pattern / Song mode |
| [7. Talent Show as the built-in instrument](07-talent-show-instrument.md) | Pad sources and chromatic pads, how Campus drives Talent Show, the clean-room starter kit and its licence |
| [8. Vocal booth, take lanes and comping](08-vocal-booth-takes-comping.md) | "Add vocal booth" (and the 2-output case), recording controls and metronome, take lanes, ratings, swipe comping |
| [9. Arrangement, timeline tools and navigation](09-arrangement-smart-cursor.md) | Timeline layout, FL-style tools with the smart cursor as one, edit commands and keymap, navigation, fades and overlap crossfades, snap |
| [10. Mixer and the built-in LKA chain](10-mixer-and-lka-chain.md) | Auto routing, the channel strip, VStrip / Assembly / Honor Roll by default, compiling the plug-ins in, symbol clashes |
| [11. VST3 hosting](11-vst3-hosting.md) | Scanning in a helper process, loading and running VST3s, misbehaving plug-ins |
| [12. WAV export](12-wav-export.md) | The export panel, offline render, tails and dither, the loudness report |
| [13. Basic piano roll](13-piano-roll.md) | Editing a note row's notes: draw, move, stretch, velocity, keep in key; how the grid shows chords and off-step notes |

Each spec ends with open questions. Each question has a default, which the build uses unless the owner changes it.

Phase 0 ends when the engine spike passes Spec 3's table on the owner's PC. Phase 1 code starts after that gate and after the owner approves Specs 6 to 13.

## Phase 2 (beta)

Phase 2 makes Campus the place a vocal gets finished, not only recorded. Its gate: testers tune their vocals without another app (Spec 14 gives the test). These specs build on Specs 1 to 13. They add to the session file (each says what, and `formatVersion` goes up), and change two earlier choices on purpose: pitch edits hang off the **take** on Vocal tracks, not the clip as Spec 1 first said, and take colours follow the pass across tracks (Spec 8 coloured lanes one track at a time).

| Spec | Covers |
| --- | --- |
| [14. Inline VPitch](14-inline-vpitch.md) | Offline pitch analysis of takes, the Pitch editor, per-note correction, real-time playback with VPitch's own DSP, the gate test |
| [15. Piano roll in key](15-piano-roll-in-key.md) | Chord stamp (triads and 7ths, every inversion, named), ghost notes, fold to scale, more scales |
| [16. Recording a MIDI keyboard](16-midi-recording.md) | Recording into patterns in Pattern and Song mode, which row notes land on, timing, overdub and undo |
| [17. Clip gain and clip FX](17-clip-gain-and-fx.md) | The Pro Tools-style gain line, clip FX chains, and what follows the take versus the timeline |
| [18. Automation lanes](18-automation-lanes.md) | What can be automated, drawing, Pro Tools write modes, automation following edits, the engine side |
| [19. Capture buffer and pass colours](19-capture-buffer-and-pass-colours.md) | Getting back audio and MIDI played without pressing record; one colour per pass across tracks |
| [20. Sound browser](20-sound-browser.md) | User folders, tags, search and filters, preview, sound-alike and swapping sounds on the grid, the library index |
| [21. Render in place](21-render-in-place.md) | Rendering patterns, tuned vocals and tracks to audio, where the result goes, Unrender |

Open questions in the Phase 2 specs are numbered 1 to 59 across all eight, so a reply can say "12: change to ...".

Phase 2 code starts after the Phase 1 gate and after the owner approves Specs 14 to 21. Spec 14 needs a small `loud-kid-audio` change first (VPitch's DSP as a source list, offline analysis, a driven PSOLA mode).

## Phase 3 (1.0)

Phase 3 turns the beta into Campus 1.0: a sketch pad for jamming before arranging, audio that follows the song tempo, a full set of built-in effects and instruments, racks, a way to take songs to other DAWs, a second plug-in format and plug-in safety. Campus 1.0 stays Windows only (owner, 15 Dec 2026). These specs build on Specs 1 to 21 and the end-of-Phase 2 work (gliding 808, step-grid rolls, kit channels, VST3 instruments). Each says what it adds to the session file; `formatVersion` goes up once per spec that adds keys.

The owner settled three choices on 15 Dec 2026: the sketch pad is a Scenes tab in the bottom panel (61), songs leave Campus as stems plus DAWproject (98), and 1.0 stays Windows only, with macOS (and Audio Units) after 1.0 (111). Spec 32 is kept as a parked spec for the Mac version and is not part of Phase 3's approval.

Not in Phase 3 on purpose, because the owner has them planned as separate work: the known-gaps cleanup, protecting old songs (undo journal, crash recovery, old-format open tests) and performance testing.

| Spec | Covers |
| --- | --- |
| [22. Sketch pad](22-sketch-pad.md) | The Scenes tab, Sketch mode beside Pattern and Song, launching slots and scenes, Commit scene and Record to timeline |
| [23. Tempo changes and tempo-following audio](23-tempo-following-audio.md) | Many tempo and time-signature points, the warped lock mode, warp markers, stretch modes, in-tempo browser preview |
| [24. Vocal timing in the pitch editor](24-vocal-timing.md) | Moving and stretching sung notes in time on the take, quantize, align doubles to a guide |
| [25. Built-in effects](25-built-in-effects.md) | The 22 effects of the stock effects plan as one family, 68 character modes, presets, the picker, Reverb and Delay FX buses in new songs |
| [26. Built-in instruments and note generators](26-built-in-generators.md) | Synth, Keys, Drum Synth and Arp (Talent Show, 808 and Rolls already exist) |
| [27. Racks, macros and track templates](27-racks-and-macros.md) | Grouping inserts into racks with parallel chains and macros, saved racks, track and song templates |
| [28. Transform menu](28-transform-menu.md) | Strum, Arpeggiate, Humanize, Chop and Reverse on selected notes (behavior study M3) |
| [29. Stems and session interchange](29-stems-and-interchange.md) | Stem export with a sum check, DAWproject export and import, AAF as an option |
| [30. CLAP hosting](30-clap-hosting.md) | Scanning and running CLAP plug-ins beside VST3, what CLAP adds |
| [31. Plug-in safe mode and Freeze](31-safe-mode-and-freeze.md) | Third-party plug-ins in a helper process that can crash without taking Campus down; freezing heavy tracks |
| [32. macOS](32-macos.md) (parked, after 1.0) | Apple Silicon build, Core Audio, Audio Units, Cmd keys, songs moving between Windows and Mac, signing and CI |
| [33. Song folder care](33-song-folder-care.md) | Keeping the replaced version on save, Clean up unused audio, the absolute-path hint (REA findings 14 to 16) |

Open questions in the Phase 3 specs are numbered 61 to 120 (112 to 115 belong to the parked macOS spec), running on from Phase 2, so a reply can say "79: change to ...".

**Suggested build order.** Reverb and Delay first (Spec 25), since they unlock FX buses; then the stretcher (Spec 23), which Spec 24 and the browser preview need; then racks (Spec 27) before the rest of the effects; CLAP (30) before safe mode (31). Specs 22, 26, 28, 29 and 33 can go in any order.

**1.0 gate.** Two testers on Windows each make a full song in Campus: start in the sketch pad, commit it to the timeline, use a warped loop, record and tune a vocal, mix with built-ins only, export the master and stems, and open the DAWproject in another DAW. Neither needs another app, and neither loses work to a plug-in crash.

Phase 3 code starts after the owner approves Specs 22 to 31 and 33. Specs 25 and 26 need `loud-kid-audio` work first (module source lists, the four new effect modules, the Synth, Keys and Drum Synth DSP).
