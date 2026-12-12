# Campus engine spike (Phase 0)

A throwaway Windows app that proves [Spec 3](../docs/specs/03-engine-threading.md) (engine threading) and [Spec 4](../docs/specs/04-recording-path.md) (recording path) on your own PC before any DAW feature is built. Phase 0's gate is met when all six checks in Spec 3's pass table pass at full length on BMO with the Scarlett 2i2, on the Focusrite ASIO driver first and then WASAPI.

The spike's code is not kept as the engine. What carries forward is the measured numbers (CPU, safe buffer sizes, the loopback correction) and any change they force in the specs.

## 1. Build it (Visual Studio 2026)

You need Visual Studio 2026 with the **Desktop development with C++** workload (it includes CMake and Ninja), and Git. The first build downloads JUCE 9.0.6, so it takes a few minutes.

1. In GitHub Desktop, fetch and switch to this branch (or to `main` once the PR is merged).
2. Open **Developer PowerShell for VS 2026** from the Start menu. It starts on the 32-bit compiler, so switch it to 64-bit first:

   ```powershell
   & "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64
   ```

3. Go to the repo folder (in GitHub Desktop, **Repository > Show in Explorer** shows where it is) and run:

   ```powershell
   cd "$env:USERPROFILE\Documents\GitHub\loud-kid-daw\loud-kid-daw"
   cmake --preset windows
   cmake --build --preset spike
   cmake --build --preset tests
   ```

4. Check the engine tests first. They need no audio device and should end with `ALL PASSED`:

   ```powershell
   .\build\spike\CampusEngineTests_artefacts\Release\CampusEngineTests.exe
   ```

5. Start the app:

   ```powershell
   & ".\build\spike\CampusSpike_artefacts\Release\Campus Engine Spike.exe"
   ```

If you prefer the Visual Studio window: **File > Open > Folder**, pick the repo folder, choose the `windows` configure preset and the **Spike app (Release)** build preset in the toolbar, then **Build > Build All**, and pick `Campus Engine Spike.exe` as the startup item.

## 2. Set up the Scarlett

- **Direct Monitor off** (button on the front, or in Focusrite Control 2). With it on, the loopback cable makes a feedback loop.
- **Loopback cable:** a jack lead from **Line Output 2** (right) on the back to **Input 2** on the front. On Input 2: INST off, Air off, 48V off, gain about a quarter.
- A mic or nothing on Input 1. The long-recording and crash checks record both inputs; what they record does not matter.
- Turn the monitors and headphones down for the loopback check. It plays short chirps on the right side.
- Close other audio apps. Set Windows to the Best performance power mode and stop the PC from sleeping for at least 35 minutes, because the long checks run 30 minutes each.

## 3. Run the checks

1. In the device panel on the left, pick **ASIO** and **Focusrite USB ASIO**, 48000 Hz, buffer 128. If the buffer size is greyed out, use the **Control Panel** button, set 128 in Focusrite's panel, and come back. The app picks the Focusrite ASIO driver by itself when it finds one.
2. The status box must show In 1, In 2, Out 1 and Out 2 **on**, and "(gate settings)" next to the rate.
3. Press **Prepare test clips** once. It writes 16 stereo 90-second clips (about 400 MB) to `Documents\CampusSpike\clips`.
4. Do a quick pass first: untick **Full gate length** and press **Run all (except crash)**. It takes about 7 minutes and shows that everything works. Quick results never count for the gate.
5. Tick **Full gate length** and press **Run all (except crash)** again. It takes about 70 minutes: delay compensation (30 s), loopback placement (about 40 s), graph swap (5 min), long playback (30 min), long recording (30 min).
   - During **Graph swap**, listen for clicks or pops. When it ends, answer the question under the checks.
6. Run **Crash safety** on its own. After 10 seconds of recording, press **Kill the app now** (or end Campus Engine Spike in Task Manager). Open the app again. It checks the take files and asks you to open one in another app (Audacity, or Windows Media Player). **Show take folder** opens it. Answer the question.
7. Switch the device type to **Windows Audio (Exclusive Mode)**, pick the Scarlett at 48000 Hz and the buffer nearest 128, and repeat steps 4 to 6. Results are kept per driver.

You can stop any check with **Stop check**. Each row's tooltip shows its pass rule.

## 4. Send the results

Press **Save report**. It writes `spike-results/campus-spike-results.md` inside the repo folder, covering every driver you ran. Then either:

- tell Claude in the project thread that the results are saved (Claude can read that folder on your PC), or
- press **Copy report** and paste it into the thread, or
- commit `spike-results/` with GitHub Desktop.

The raw state (`results-state.json`), the clips and the takes stay in `Documents\CampusSpike`.

## What each check does

| Check | What runs | Pass when |
| --- | --- | --- |
| Delay compensation | A clip through a node that only delays (857 samples, Honor Roll's latency) plus an inverted dry copy of the same clip | The sum is below -90 dBFS (you hear silence) |
| Record placement | Chirps played on Out 2 through the Honor Roll stand-in, recorded back on In 2. An 8-chirp pass measures the loopback correction (L_cal); a 16-chirp pass checks it | Every chirp lands within 1 sample of where it was played, using Spec 4's shift (L_mix + L_out + L_in + L_cal) |
| Graph swap | A steady 8-tone chord playing; a silent clip track (still streamed and through EQ+comp) added or removed every 0.5 s, so any click you hear is the engine | No clicks heard, no dropouts or disk under-runs, memory growth under 2 MB, old graphs freed |
| Long playback | 16 stereo clips streaming from disk, each through EQ+comp, into the Assembly and Honor Roll stand-ins | 30 min with 0 dropouts and 0 disk under-runs |
| Long recording | The same, while recording In 1 and In 2 | 30 min with 0 dropouts; both 32-bit float takes complete, readable, no gaps |
| Crash safety | Recording, then the process is killed | The takes open in another app, missing at most the last 1 s |

A **dropout** is either a driver-reported xrun (ASIO overload, WASAPI glitch) or a callback the engine measured taking longer than the buffer's time. The app also counts heap allocations made on the audio thread (Spec 3 forbids them); every check reports that number and needs it to be 0.

## Limits of the spike

- **Stand-in processors.** The EQ+comp, Assembly and Honor Roll nodes are simple clean-room stand-ins with the same latencies (0, 77 and 857 samples), because LoudKidCore is being split out in a separate PR. CPU numbers are for the stand-ins; the real modules replace them once LoudKidCore is in this repo.
- **No input monitoring.** The monitor path from Spec 3 is not in the spike, which also keeps the loopback cable from feeding back through the app.
- **Record start and stop at block boundaries**, which are exact samples. Selection record, punch and loop record are later work.
- **One audio thread**, as Spec 3 sets for the MVP.

## Code map

- `src/engine/` is platform-neutral and has no device code: lock-free queue and ring buffers, the compiled playback graph with delay compensation and the atomic graph swap, the graph builder thread, the disk reader, the recorder and take writer, and the audio-thread allocation trap.
- `src/app/` is the window, the device host (ASIO first, then WASAPI), the six checks and the report.
- `tests/EngineTests.cpp` runs the engine without a device: the null test, 2,000 graph swaps, placement through a simulated cable, and the take header mid-pass.

On Linux the app builds with JACK for development runs. `CAMPUS_SPIKE_DEVICE_TYPE=JACK CAMPUS_SPIKE_AUTORUN=quick` runs every quick check unattended, saves the report and quits; patching the app's output 2 to its input 2 in JACK stands in for the cable (connect `out_2` to `in_2` before disconnecting `system:capture_2`, or JUCE restarts the device). `CAMPUS_SPIKE_AUTORUN=crash` starts the crash check and kills the app itself; a following `CAMPUS_SPIKE_AUTORUN=report` launch evaluates the takes and saves the report. Results from a shared cloud VM show dropouts because nothing there runs in real time; only runs on BMO count.
