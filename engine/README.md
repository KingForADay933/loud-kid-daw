# Campus engine (`engine/`)

The real audio engine for LKA Campus, grown out of the Phase 0 spike (`spike/`, which stays as-is).
It plays and records a song from the session model (`model/`, Specs 1-2) and follows Spec 3
(threading) and Spec 4 (recording), plus the Phase 1 parts the engine owns: transport, metronome,
step-grid and piano-roll notes, mixer routing and PDC (Spec 10), solo/mute, sends, sidechain feed.

Two CMake libraries:

| Target | What it is |
|---|---|
| `CampusEngine` | The engine itself. No device code, so tests drive it block by block. |
| `CampusEngineDevice` | `DeviceHost`: opens the audio interface (ASIO first, 48 kHz / 128) and feeds `CampusEngine`. |

## The API the UI calls

Everything is `campus::engine::Engine` (`src/Engine.h`), called on the message thread.

```cpp
campus::engine::Engine engine (processorFactory);   // factory makes inserts (built-ins, VST3 later)
campus::engine::DeviceHost device (engine);
device.initialise (savedDeviceXml);                 // ASIO first, then WASAPI
engine.startThreads();
engine.attach (songDocument, songFolder);           // listens to the model; rebuilds when it changes

// A timer on the message thread (about 30-60 Hz):
engine.service();                                   // batched rebuilds, finished takes, clean-up

engine.play(); engine.stop(); engine.togglePlay();
engine.locate (samples); engine.locateTicks (ticks);
engine.getPosition();          // where the engine is now
engine.getAudiblePosition();   // what you hear now (minus output latency): draw the playhead from this
engine.setMetronome (true);
engine.record();               // Ctrl+Space: stopped = record from here (or loop/selection), playing = punch in/out
engine.discardPass();          // Ctrl+Period
engine.setCurrentPattern (trackId, patternId);   // pattern mode
engine.readMeter (trackId); engine.readMasterPeak();
engine.onPassFinished = [] (const PassResult&, const CommitResult&) { /* refresh takes lane */ };
engine.onProblem = [] (const juce::String& message) { /* show a banner */ };
```

Loop on/off and loop range live in the model (`SongEditor::setLoop`), so they undo with the song.
Stop-returns-to-start is the app's job (it calls `locate` after `stop`), as Spec 9 says.

## Threads (Spec 3)

| Thread | Does |
|---|---|
| Message | Model, snapshots (`Snapshot.cpp`), solo sums, commits takes as one undo step |
| Builder | Turns a snapshot into a `CompiledGraph` (PDC sort, delay lines, sends) |
| Audio | `CompiledGraph::process`: no locks, no allocation (checked by `RtCheck` in tests) |
| Disk reader | Renders each track's clips into a 2 s ring ahead of the playhead |
| Take writer | Writes recordings as 32-bit float WAV, header updated every 0.5 s |

New graphs swap in through one atomic pointer at a block boundary; old ones are freed on the
message thread. Processors, faders, meters and delay lines live outside the graph, so a rebuild
never resets them, and a moved fader never rebuilds.

## Guesses that need the owner's OK

- Input names in the model are `in1` (mono) or `in1+2` (stereo); outputs `out1+2`.
- Discarding a pass keeps its file in the song's pool (undoable) but makes no takes.
- Pressing play with a track armed opens a QuickPunch pass (file from playback start, Spec 4 / R2).
- No count-in yet. No resampling when a file's rate differs from the device (it warns instead).
- Sidechain audio goes to every insert on the target strip that asks for it.
- Loopback correction defaults to 0; the spike measured -3 samples on the Scarlett 2i2 and the
  device host saves whatever value is measured.
- WAV files over 4 GB (about 3 hours of stereo at 48 kHz) are not handled yet.

## Build and test on Windows

From the x64 Native Tools / Developer PowerShell for VS 2026, in the repo folder:

```
cmake --preset windows
cmake --build --preset engine-tests
build\engine\CampusEngineLibTests_artefacts\Release\CampusEngineLibTests.exe
build\engine\CampusEngineDeviceCheck_artefacts\Release\CampusEngineDeviceCheck.exe
```

The first prints "N checks, 0 failed". The second lists the audio drivers and devices it can see
(the Scarlett should show under ASIO). Windows CI runs the same tests on every PR.
