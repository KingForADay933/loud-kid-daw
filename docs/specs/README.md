# LKA Campus: Phase 0 specs

LKA Campus is the full product name of the Loud Kid Audio DAW (owner decision, 9 Dec 2026). "Campus" is the short name used inside the app and in these specs. Phase 0 starts with these four specs. Per the owner's rule, no code is written until the owner approves them.

| Spec | Covers |
| --- | --- |
| [1. Session model](01-session-model.md) | Song objects, beat- and time-locked positions, ids, pattern linking toggle, takes and comps, commands and undo |
| [2. Session file format](02-session-file-format.md) | Song folder, JSON session file, audio files, plug-in state, versioning, saving and crash recovery |
| [3. Engine threading model](03-engine-threading.md) | Threads, audio-thread rules, playback graph swap, delay compensation, monitor path, engine spike gate |
| [4. Recording path](04-recording-path.md) | Capture to take file, record states, pre-roll, punch and loop, latency placement, monitoring, failures |
| [5. Sharing LoudKidCore](05-shared-code.md) | How Campus builds against LoudKidCore from the plug-in repo: pinned fetch, local-clone switch, smoke test |

Also: [name check](../name-check.md) for "Campus".

Each spec ends with open questions. Each question has a default, which the build uses unless the owner changes it.

After approval, the rest of Phase 0 is the engine spike (Spec 3's pass table is the gate) and splitting LoudKidCore into a shared library.
