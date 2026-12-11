# LKA Campus engine spike results

Saved 11 Dec 2026 13:49 by build 67b0ae3.

- Computer: DESKTOP-I24K63D, Windows 11, AMD Ryzen 9 6900HX with Radeon Graphics (8 cores)
- Processors are stand-ins for the LoudKidCore EQ/comp, Assembly and Honor Roll, with the same latencies (0, 77, 857 samples).
- Pass criteria: Spec 3, "Engine spike" (docs/specs/03-engine-threading.md).

## ASIO

Device: Focusrite USB ASIO, 48000 Hz, 128-sample buffer. Driver-reported latency: in 301, out 397 samples. Loopback correction (L_cal): -3 samples.

**Gate: 6 of 6 checks passed at full length and gate settings — GATE MET for this driver.**

| Check | Result | Length | Summary |
| --- | --- | --- | --- |
| Delay compensation | PASS | Full | Cancelled to digital silence |
| Record placement (loopback) | PASS | Full | 16 of 16 clicks within 1 sample (worst 0.40). Loopback correction -3 samples. |
| Graph swap | PASS | Full | No dropouts, memory flat (0.21 MB), 597 swaps. Owner: No clicks heard. |
| Long playback | PASS | Full | No dropouts and no disk under-runs for 30:00 |
| Long recording | PASS | Full | No dropouts; both takes complete and readable (30:00) |
| Crash safety | PASS | Full | Both take files are readable after the kill, missing 194.667 ms. Owner: Opened and played in another app. |

### Delay compensation: PASS

Pass when: An 857-sample delayed copy and an inverted dry copy cancel to below -90 dBFS. Run 11 Dec 2026 12:31, took 0.5 min.

- Audio: clip01.wav streamed twice from disk
- Compensation latency (L_mix): 857 samples
- Residual peak after the sum: digital silence
- Driver-reported dropouts (xruns): driver does not report
- Late callbacks (took longer than the buffer): 0
- Disk under-runs: 0 (0 frames)
- Allocations on the audio thread: 0
- CPU (device manager) average / max: 0.2% / 0.6%
- Worst callback (share of the buffer's time): 3.1%
- Audio processed vs wall clock: 30.01 s of audio in 30.01 s (0.00 s missing; limit 0.1 s)
- Longest disk-reader pass: 0.9 ms (the rings hold 2,000 ms)

### Record placement (loopback): PASS

Pass when: Looped-back clicks land within 1 sample of where they were played, after calibration. Run 11 Dec 2026 12:32, took 0.4 min.

- L_mix (graph): 857 samples, 17.85 ms
- L_out (driver): 397 samples, 8.27 ms
- L_in (driver): 301 samples, 6.27 ms
- L_cal (measured correction): -3 samples, -0.06 ms
- Total shift: 1552 samples, 32.33 ms
- Calibration pass spread (8 clicks): 0.00 samples
- Check pass errors (16 clicks, samples): 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40, 0.40
- Lowest click SNR: 61.6

### Graph swap: PASS

Pass when: Add/remove a track every 0.5 s for 5 min: no clicks heard, no dropouts, memory flat. Run 11 Dec 2026 13:43, took 5.0 min.

- Driver-reported dropouts (xruns): driver does not report
- Late callbacks (took longer than the buffer): 0
- Disk under-runs: 0 (0 frames)
- Allocations on the audio thread: 0
- CPU (device manager) average / max: 3.3% / 19.5%
- Worst callback (share of the buffer's time): 79.5%
- Audio processed vs wall clock: 301.55 s of audio in 301.55 s (-0.00 s missing; limit 0.1 s)
- Longest disk-reader pass: 1.9 ms (the rings hold 2,000 ms)
- Track adds + removes: 597
- Graphs built / swapped in: 896 / 896
- Graphs still alive: 1
- Clip streams alive (0 expected): 0
- Private memory at 20 s / end: 97.0 MB / 97.2 MB (0.21 MB)
- Owner's answer: No clicks heard

### Long playback: PASS

Pass when: 16 stereo clips through EQ+comp, bus and master chains: 30 min, 0 dropouts, 0 disk under-runs. Run 11 Dec 2026 12:37, took 30.0 min.

- Driver-reported dropouts (xruns): driver does not report
- Late callbacks (took longer than the buffer): 0
- Disk under-runs: 0 (0 frames)
- Allocations on the audio thread: 0
- CPU (device manager) average / max: 4.1% / 21.0%
- Worst callback (share of the buffer's time): 70.6%
- Audio processed vs wall clock: 1800.06 s of audio in 1800.06 s (-0.00 s missing; limit 0.1 s)
- Longest disk-reader pass: 5.5 ms (the rings hold 2,000 ms)

### Long recording: PASS

Pass when: Same playback while recording In 1 and In 2: 30 min, 0 dropouts, both takes complete. Run 11 Dec 2026 13:07, took 30.0 min.

- Driver-reported dropouts (xruns): driver does not report
- Late callbacks (took longer than the buffer): 0
- Disk under-runs: 0 (0 frames)
- Allocations on the audio thread: 0
- CPU (device manager) average / max: 3.7% / 5.1%
- Worst callback (share of the buffer's time): 96.6%
- Audio processed vs wall clock: 1800.07 s of audio in 1800.07 s (-0.00 s missing; limit 0.1 s)
- Longest disk-reader pass: 4.6 ms (the rings hold 2,000 ms)
- Take files: longrec-20261211-130731_in1.wav: 86496384 frames (30:02), complete; longrec-20261211-130731_in2.wav: 86496384 frames (30:02), complete
- Frames captured / written: 86496384 / 86496384
- Gaps from a full record buffer: 0 (0 frames)
- Record buffer peak fill: 20.2% (Spec 4 shows a disk warning above 50%)
- Pre-roll handle: 96000 frames
- Slowest take-header update and flush: 25.5 ms

### Crash safety: PASS

Pass when: Kill the app mid-recording: the take opens in another app, missing at most the last 1 s. Run 9 Dec 2026 23:08.

- Take files after the kill: crash-20261209-230800_in1.wav: header says 711040 frames, 711040 on disk, JUCE opens it; crash-20261209-230800_in2.wav: header says 711040 frames, 711040 on disk, JUCE opens it
- Frames captured at the last marker (up to 50 ms before the kill): 720384
- Missing from the file: 9344 frames, 194.667 ms (limit 1 s)
- Take sidecar finalised: false (false means crash recovery would offer this take back)
- Take folder: C:\Users\Darius\Documents\CampusSpike\takes
- Owner's answer: Opened and played in another app

## Windows Audio (Exclusive Mode)

Device: Speakers (2- Focusrite USB Audio), 48000 Hz, 480-sample buffer. Driver-reported latency: in 960, out 960 samples. Loopback correction (L_cal): 9461 samples.

**Gate: 0 of 6 checks passed at full length and gate settings.**

| Check | Result | Length | Summary |
| --- | --- | --- | --- |
| Delay compensation | PASS | Full, not gate settings | Cancelled to digital silence |
| Record placement (loopback) | FAIL | Full, not gate settings | 0 of 8 clicks came back. Check the cable from Line Out 2 to Input 2, the Input 2 gain, and that Direct Monitor is off. |
| Graph swap | FAIL | Full, not gate settings | No dropouts, memory flat (-0.53 MB), 597 swaps. Owner: Clicks heard. |
| Long playback | PASS | Full, not gate settings | No dropouts and no disk under-runs for 30:00 |
| Long recording | FAIL | Full, not gate settings | A take file is incomplete.  |
| Crash safety | PASS | Full, not gate settings | Both take files are readable after the kill, missing 99 ms. Owner: Opened and played in another app. |

### Delay compensation: PASS

Pass when: An 857-sample delayed copy and an inverted dry copy cancel to below -90 dBFS. Run 9 Dec 2026 23:40, took 0.5 min.

- Audio: clip01.wav streamed twice from disk
- Compensation latency (L_mix): 857 samples
- Residual peak after the sum: digital silence
- Driver-reported dropouts (xruns): 0
- Late callbacks (took longer than the buffer): 0
- Disk under-runs: 0 (0 frames)
- Allocations on the audio thread: 0
- CPU (device manager) average / max: 0.1% / 0.3%
- Worst callback (share of the buffer's time): 1.4%
- Note: Not at the gate settings (48 kHz, 128 samples); does not count for the gate

### Record placement (loopback): FAIL

Pass when: Looped-back clicks land within 1 sample of where they were played, after calibration. Run 9 Dec 2026 23:41, took 0.2 min.

- Note: Not at the gate settings (48 kHz, 128 samples); does not count for the gate

### Graph swap: FAIL

Pass when: Add/remove a track every 0.5 s for 5 min: no clicks heard, no dropouts, memory flat. Run 9 Dec 2026 23:41, took 5.0 min.

- Driver-reported dropouts (xruns): 0
- Late callbacks (took longer than the buffer): 0
- Disk under-runs: 0 (0 frames)
- Allocations on the audio thread: 0
- CPU (device manager) average / max: 2.6% / 8.3%
- Worst callback (share of the buffer's time): 24.8%
- Track adds + removes: 597
- Graphs built / swapped in: 896 / 896
- Graphs still alive: 1
- Clip streams alive (8 expected): 8
- Private memory at 20 s / end: 113.6 MB / 113.1 MB (-0.53 MB)
- Owner's answer: Clicks heard

### Long playback: PASS

Pass when: 16 stereo clips through EQ+comp, bus and master chains: 30 min, 0 dropouts, 0 disk under-runs. Run 9 Dec 2026 23:46, took 30.0 min.

- Driver-reported dropouts (xruns): 0
- Late callbacks (took longer than the buffer): 0
- Disk under-runs: 0 (0 frames)
- Allocations on the audio thread: 0
- CPU (device manager) average / max: 4.3% / 16.4%
- Worst callback (share of the buffer's time): 42.2%
- Note: Not at the gate settings (48 kHz, 128 samples); does not count for the gate

### Long recording: FAIL

Pass when: Same playback while recording In 1 and In 2: 30 min, 0 dropouts, both takes complete. Run 10 Dec 2026 0:16, took 30.0 min.

- Driver-reported dropouts (xruns): 0
- Late callbacks (took longer than the buffer): 0
- Disk under-runs: 0 (0 frames)
- Allocations on the audio thread: 0
- CPU (device manager) average / max: 3.2% / 7.2%
- Worst callback (share of the buffer's time): 27.9%
- Take files: longrec-20261210-001622_in1.wav: 72343200 frames (25:07), PROBLEM; longrec-20261210-001622_in2.wav: 72343200 frames (25:07), PROBLEM
- Frames captured / written: 72343200 / 72343200
- Gaps from a full record buffer: 0 (0 frames)
- Record buffer peak fill: 20.1% (Spec 4 shows a disk warning above 50%)
- Pre-roll handle: 96000 frames
- Note: Not at the gate settings (48 kHz, 128 samples); does not count for the gate

### Crash safety: PASS

Pass when: Kill the app mid-recording: the take opens in another app, missing at most the last 1 s. Run 9 Dec 2026 23:37.

- Take files after the kill: crash-20261209-233706_in1.wav: header says 610656 frames, 610656 on disk, JUCE opens it; crash-20261209-233706_in2.wav: header says 610656 frames, 610656 on disk, JUCE opens it
- Frames captured at the last marker (up to 50 ms before the kill): 615408
- Missing from the file: 4752 frames, 99 ms (limit 1 s)
- Take sidecar finalised: false (false means crash recovery would offer this take back)
- Note: Not at the gate settings (48 kHz, 128 samples); does not count for the gate
- Take folder: C:\Users\Darius\Documents\CampusSpike\takes
- Owner's answer: Opened and played in another app

