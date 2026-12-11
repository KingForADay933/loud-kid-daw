# Campus session model and session file

Phase 1, first piece: the song in memory ([Spec 1](../docs/specs/01-session-model.md)) and the song on disk ([Spec 2](../docs/specs/02-session-file-format.md)). Everything else in Phase 1 (grid, timeline, booth, mixer, export) reads and edits the song through this code.

## What is here

| File | What it does |
| --- | --- |
| `src/Schema.*` | Node types, property names, and the one table that defines the saved shape and key order of every object |
| `src/Ids.*` | Random 64-bit ids with a type prefix (`trk_3f9a0c21b7e4d518`) |
| `src/Model.*` | Typed, read-only views of the song tree (`Song`, `Track`, `Pattern`, `Clip`, `Take`...) |
| `src/SongDocument.*` | The open song: undo history (1,000 steps), gestures, unsaved flag, "rebuild" vs "parameter" change callbacks |
| `src/Editor.*` | Every edit as an undoable command (`SongEditor`): tracks, routing, inserts, patterns, rows, steps, clips, takes, comps |
| `src/Comp.*` | Comp rules: a pass or a swipe wins its range, deleted takes become silence |
| `src/TempoMap.*` | Ticks (960 per quarter note) to samples and back |
| `src/NewSong.*` | What a new song contains |
| `src/SessionJson.*` | Deterministic JSON writer and schema-checked reader; unknown keys kept |
| `src/Migration.*` | Stepwise format upgrades (none yet: this is format 1) |
| `src/SongFolder.*` | The song folder: atomic save, load, Save As, autosave, crash recovery, take file names, import, clean up unused audio |
| `tests/ModelTests.cpp` | Headless tests (177 checks) |
| `tests/fixtures/format-v1/` | A song saved in format 1. It must load and re-save byte for byte forever |

## Run the tests on Windows

From the **x64 Native Tools Command Prompt for VS**, in the repo folder:

```
cmake --preset windows
cmake --build --preset model-tests
build\model\CampusModelTests_artefacts\Release\CampusModelTests.exe
```

The last line should read `177 checks, 0 failed`. `ctest --test-dir build -C Release` runs these and the engine tests together.

## Rules for changing it

- Only the message thread touches the model. Every change goes through `SongEditor`, so undo covers it.
- Changing anything in `Schema.cpp` changes the file format: bump `currentFormatVersion`, add a step in `Migration.cpp`, and add a `format-vN` fixture saved by the old version. Never edit or delete an old fixture.
- The model never deletes audio. The only files `SongFolder` deletes are autosaves past the newest 10 and its own "song is open" marker.
