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
