# LKA Campus Spec 3: Engine Threading Model

Status: draft for owner review, 10 Dec 2026. Phase 0 spec; no code until approved.

## Threads

Campus runs on six kinds of thread, and only one of them, the audio thread, is real-time. Everything slow (the model, disk, analysis, rebuilding the graph) happens elsewhere and reaches the audio thread through lock-free queues, ring buffers or atomics, so the audio thread never waits on anyone. This spec builds on Spec 1 (the model) and is paired with Spec 4 (the recorder).

```mermaid
flowchart TB
    MSG["Message thread<br/>UI, session model, undo<br/>frees old graphs"]
    GB["Graph builder<br/>compiles snapshots<br/>into playback graphs"]
    AR["Analysis and render<br/>waveform overviews, bounce,<br/>export; pitch analysis later"]
    AU["Audio thread (device callback)<br/>plays the graph, keeps the transport,<br/>writes meters to atomics"]
    DR["Disk reader<br/>streams clips 2 s ahead"]
    TW["Take writer<br/>one WAV file per pass"]
    SF[("Song folder on disk:<br/>session file, Audio, Plugins")]

    MSG -- snapshot --> GB
    MSG <-- "jobs and results" --> AR
    GB -- "new graph (atomic swap)" --> AU
    MSG <-- "parameters, transport / meters, old graphs back" --> AU
    DR -- "clip ring buffers" --> AU
    AU -- "record ring buffer" --> TW
    SF --> DR
    TW --> SF

    style AU stroke-width:3px
```

Every arrow is a lock-free queue, ring buffer or atomic.

The message thread owns the model and the UI; the graph builder turns model snapshots into playback graphs; the disk reader and take writer move audio between the song folder and the audio thread; the analysis and render worker handles overviews, bounces and export. VST3 plug-ins are created and destroyed on the message thread, as the format requires, and prepared before they join a graph.

## Audio thread rules

The audio thread has about 2.7 ms to fill each 128-sample block at 48 kHz, and a single stall is an audible dropout. So code that runs on it follows these rules, and the engine is built so it never needs to break them.

| Never on the audio thread | Done instead |
| --- | --- |
| Lock a mutex or wait on anything | Lock-free single-producer, single-consumer queues and atomics |
| Allocate or free memory | Buffers sized when the graph is built; old graphs freed on the message thread |
| Read or write files | Disk reader and take writer threads, linked by ring buffers |
| Touch the session model | Plays a compiled playback graph only |
| Log, print or throw | Counters in atomics, read by the UI |
| Call into the OS for time, threads or windows | Sample counter kept by the engine itself |

- Denormals are flushed to zero for the whole callback.
- Every node's work is bounded: no loop runs longer because of what the user did elsewhere.
- A debug build checks these rules: it traps allocations and locks taken on the audio thread, so a mistake fails in testing, not on a session.
- LoudKidCore modules already follow these rules inside the plug-ins; the engine keeps that contract for built-ins and asks the same of third-party plug-ins, which it cannot enforce.

## Playback graph

The engine plays a playback graph: a flat, pre-sorted list of nodes (clip players, inputs, inserts, faders, sends, buses, the master) with every buffer already allocated. Edits never change the running graph. A new one is built beside it and swapped in between two blocks.

1. A command changes the model (Spec 1). The model takes a read-only snapshot of what the engine needs.
2. The graph builder thread turns the snapshot into a new graph: sorts nodes so each runs after its inputs, sums latency along every path, adds delay compensation, and allocates buffers.
3. The builder publishes the new graph through one atomic pointer.
4. At the start of its next block, the audio thread picks the new graph up. It hands the old one back through a queue.
5. The message thread frees the old graph. Nothing is freed on the audio thread.

**No clicks on swap.** Processors (VStrip, a VST3, a sampler voice) live outside any one graph and are shared by old and new graphs, so their delay lines, envelopes and reverb tails carry on. Only connections change. A node that appears or disappears fades over 5 ms.

**Not every change rebuilds.** Fader, pan, mute, solo and plug-in parameter moves go straight to the engine as atomic values or through a parameter queue, so they take effect on the next block. Rebuilds happen for structural changes: adding a track, an insert or a send, moving or trimming a clip, or a new comp. Several edits within 20 ms are batched into one rebuild.

## Delay compensation and the low-latency monitor path

Playback is always lined up to the sample; live monitoring is allowed to skip what is slow. Those two goals conflict, so they run as two different paths through the graph.

**Playback compensation.** Every node reports its latency in samples (LoudKidCore modules already sum theirs; VST3s report their own). The graph builder finds the longest path to each mix point and adds a delay on every shorter path so they all arrive together. Honor Roll's 857 samples at 48 kHz and Assembly's 77 are examples of what it must absorb. When a plug-in changes its latency (a lookahead switched on), the graph is rebuilt.

**Monitor path.** When a track is armed, its live input does not wait for the rest of the mix to catch up. It runs through a short path: input, then the track's inserts with any insert reporting more than 64 samples (1.3 ms at 48 kHz) bypassed, then the cue send and the track fader, straight to the outputs. The beat still reaches the headphones late by the mix's own latency, so the recorder shifts each take back by that amount plus the driver latencies, and the take lands where the singer heard it (Spec 4). A "low-latency mix" switch bypasses high-latency inserts on the master and buses too while recording, for singers who feel the delay.

- The track header shows a small "live" mark on any insert that is skipped while monitoring, so nothing is a surprise.
- Inserts never touch the recorded file. Takes are captured before any insert (Spec 4), so monitoring choices never change what is on disk.
- Total live latency (driver in and out plus monitor path) is shown in the transport bar in milliseconds.

## Devices, transport, disk streaming and meters

**Devices.** Audio I/O goes through JUCE's device manager: ASIO first on Windows (the SDK is now GPLv3-compatible), WASAPI exclusive as the fallback. The target buffer is 128 samples at 48 kHz; 64 and 256 are offered. A device or buffer change stops the engine, rebuilds the graph at the new size, and starts it again with a short fade, never mid-block.

**Transport.** The engine owns the play position as a 64-bit sample counter. Play, stop, locate and loop arrive as messages on a queue and act at the next block boundary; loop points wrap inside a block, sample-exact. The UI reads the position from an atomic at screen rate (60 times a second) to draw the playhead.

**Disk streaming.** Audio clips are not loaded whole. A disk reader thread keeps about 2 seconds of each playing clip ahead in a ring buffer, and starts filling from the locate point as soon as the user clicks. If a buffer runs dry, that clip plays silence for the gap and a counter goes up; the audio thread never waits for the disk. Short files (one-shots, kit samples under 10 seconds) are loaded fully into memory instead.

**Meters.** Each meter tap writes its peak and RMS to atomics every block. The UI reads and decays them on its own timer. LoudKidCore's loudness and true-peak meters run on the master tap the same way.

**Using more than one core.** Phase 1 processes the whole graph on the device callback thread, which keeps the first engine simple and is enough for the MVP's track counts. A worker pool that runs independent tracks in parallel comes later behind the same graph interface, once the spike measures where the limit is.

## Engine spike

The spike is a throwaway Windows app that proves this spec and Spec 4 on the owner's own PC before any DAW feature is built. It has no real UI: a window with a device picker, play, record, a CPU readout and counters. Phase 0's gate is met when every check below passes on BMO, the owner's main PC, with its Focusrite Scarlett 2i2 4th Gen.

| Check | Setup | Pass when |
| --- | --- | --- |
| Long playback | 16 stereo WAV clips streaming from disk, each through a LoudKidCore EQ and compressor, plus Assembly and Honor Roll, 128-sample buffer at 48 kHz | 30 minutes with 0 dropouts and 0 disk under-runs |
| Long recording | Same playback while recording 2 mono inputs | 30 minutes with 0 dropouts; both take files complete and playable |
| Delay compensation | One track through a test node that only delays and reports 857 samples (Honor Roll's latency), and an inverted dry copy of the same audio | The two cancel to below -90 dBFS |
| Record placement | Output looped back into an input with a cable, a click recorded | Recorded click within 1 sample of where it was played, after the measured offset |
| Graph swap | Add and remove a track every 0.5 s for 5 minutes during playback | No clicks heard, no dropouts, memory flat |
| Crash safety | Kill the app mid-recording | The take file opens in another app up to at most the last 1 second |

The spike's code is not kept as the engine. What carries forward is the measured numbers (CPU per track, safe buffer sizes, the loopback offset) and any change they force in these specs.

## Open questions

Each has a default the spike and build use unless the owner changes it.

- [x] **Which audio interface is on BMO?** A Focusrite Scarlett 2i2 4th Gen, used on both PCs (owner, 9 Dec 2026). The spike runs on its Focusrite ASIO driver first and WASAPI second. It has 2 inputs, so the long-recording check uses both. For the loopback check, a cable runs from line output 2 to input 2.
- [ ] **Monitor-path cutoff.** Default: inserts reporting more than 64 samples are skipped while monitoring. If VStrip's limiter lookahead is above that, VStrip runs with only its limiter skipped while live.
- [ ] **Target buffer size.** Default: 128 samples at 48 kHz.
- [ ] **Single audio thread at MVP.** Default: yes, with a parallel worker pool added once the spike shows the need.
