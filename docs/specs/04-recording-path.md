# LKA Campus Spec 4: Recording Path

Status: draft for owner review, 10 Dec 2026. Phase 0 spec; no code until approved.

## Signal flow

Every armed input is captured raw, before any insert, into a ring buffer in memory, and recording means copying that stream to disk. Nothing on disk is ever overwritten: each pass is a new file and a new take lane. This spec builds on Spec 1 (takes and comps), Spec 2 (audio files) and Spec 3 (threads).

1. **Input.** The audio thread receives the interface's input block. Each armed track reads its chosen input channel (mono) or pair (stereo).
2. **Capture ring.** The raw samples go into that input's capture ring buffer, which holds the last 10 seconds. This happens whenever the track is armed, recording or not. It is what makes pre-roll capture possible now and the always-on capture buffer possible in Phase 2.
3. **Record queue.** While recording, the same samples are also pushed into a record ring buffer, sized for 10 seconds per input, that the take writer drains. At the moment record starts, the pre-roll audio already in the capture ring is copied in first.
4. **Take writer.** On its own thread, it writes the stream to a 32-bit float WAV in `Audio/`, in chunks of about 0.5 seconds, and updates the WAV header every second so the file is always readable.
5. **Finalise.** When the pass ends, the writer closes the file. The message thread adds a take, a take lane and the comp update as one undo step (Spec 1), then autosaves (Spec 2).
6. **Monitor.** In parallel, the live input runs through the track's monitor path to the headphones (Spec 3). That path never feeds the file.

## Record states

A pass moves through five states and always ends in Finalising, whichever way it stops. That one rule is what guarantees a take is never dropped.

```mermaid
stateDiagram-v2
    direction LR
    Disarmed --> Armed: arm
    Armed --> PreRoll: record
    PreRoll --> Recording: range start
    Recording --> PostRoll: range end
    PostRoll --> Finalising: post-roll ends
    Finalising --> Armed: back to armed, song autosaved
    PreRoll --> Finalising: stop / disk full / device lost
    Recording --> Finalising: stop / disk full / device lost
    PostRoll --> Finalising: stop / disk full / device lost

    Armed: Armed (input monitored, capture ring on)
    PreRoll: Pre-roll (beat plays, file opens)
    Recording: Recording (take range being written)
    PostRoll: Post-roll (handle still being written)
    Finalising: Finalising (file closed, take added)
```

With pre-roll set to zero, Pre-roll is skipped; with post-roll at zero, Post-roll is skipped. Loop record stays in Recording across cycles and splits takes at each loop point. Punching during playback also stays in Recording for the whole pass: the file keeps being written, and each punch-in and punch-out only marks where a take starts and ends. The state lives on the message thread; the audio thread only sees "write to the record queue: on or off" through an atomic, switched at an exact sample.

## Pre-roll, punch and loop recording

The file always keeps more than the clip shows. Audio sung during pre-roll and post-roll is saved as handles, so a singer who comes in early or holds a note long never loses it; the clip edges can be dragged out to reveal it.

| Mode | How it starts | What goes on disk | What lands on the timeline |
| --- | --- | --- | --- |
| Selection record (default) | Select a range, press record. Playback starts 2 bars before the range (pre-roll) and stops 1 bar after (post-roll) | One file from pre-roll start to post-roll end | One take covering the selected range; wins that range in the comp |
| Record on the fly, with punches | Press record (Ctrl+Space) during playback, no selection. Press it again to punch out; playback keeps going. Press again for the next punch | One file for the whole pass, from the moment playback started to stop | One take per punched range, on the pass's take lane; each wins its range of the comp |
| From the playhead (nothing selected, stopped) | Press record. Playback starts 2 bars before the playhead (pre-roll); the take starts at the playhead and runs until stop, so there is no post-roll | One file from pre-roll start to stop | One take from the playhead on |
| Punch markers | Drop punch-in and punch-out markers; press record | One file with pre-roll and post-roll handles | One take between the markers; the comp outside them is untouched |
| Loop record | Turn loop on over a range; press record | One continuous file for the whole pass, so there is never a gap at the loop point | One take per loop cycle, each pointing at its slice of the file, stacked in lanes; the last full cycle wins the comp |

- **Punching during playback** (owner adopted Pro Tools' QuickPunch without its mode, 11 Dec 2026, behavior study R2). While the transport plays with any track armed, the take writer writes the armed inputs to a pass file from playback start, so every punch has handles back to that point. If no punch happens before stop, the file is deleted. Disk use rises by one stream per armed input whenever playback runs, which the disk-space warning (below) counts. There is no limit on punches per pass. Ctrl+Period discards the whole pass, as Spec 8 says.
- Pre-roll and post-roll lengths come from the transport bar (defaults 2 bars and 1 bar) and can be set to zero.
- Pre-roll that would lie before bar 1 is counted in with clicks instead, whatever the metronome switch says. The take still starts exactly where asked.
- A selection or punch pass plays straight through a loop that ends inside it, so the loop never skips the punch-out or the post-roll. The loop is back for the next playback.
- The ruler shows the roll as dashed pink lines while a track is armed, and the transport bar's Roll chip reads Count-in, Pre-roll or Post-roll while one plays.
- A loop cycle cut short by stop is kept as a take but does not win the comp.
- Takes recorded together on several armed tracks share one pass id (Spec 1).

## Latency and placement

A take is placed where the singer heard the beat, not where the samples happened to arrive. The singer hears the beat late (the mix's own latency plus the interface's output latency), sings in time with that, and the voice reaches Campus later still (the interface's input latency). The recorder adds those delays up and moves the take back by the total.

```
shift = L_mix + L_out + L_in + L_cal
```

- L_mix is the playback graph's compensation latency at that moment (Spec 3); L_out and L_in are what the driver reports.
- L_cal is a per-interface correction from a loopback test: the user patches an output to an input with a cable, Campus plays a click and measures where it comes back. Drivers often misreport by a few samples to a few milliseconds; this removes the error. It is stored with the device settings, not the song.
- The shift is applied to the take's start position in the model. The file itself is not trimmed, so the shift can be redone if the calibration changes.
- The Phase 0 spike must show a looped-back click landing within 1 sample of where it was played (Spec 3).

## Monitoring and the vocal booth

"Add vocal booth" sets up monitoring in one step: it makes a vocal track with VStrip, picks the mic input, creates a headphone cue send, and turns on automatic input monitoring. It is one undo step.

| Track state | Transport stopped | Playing | Recording |
| --- | --- | --- | --- |
| Not armed | Plays its clips | Plays its clips | Plays its clips |
| Armed, monitor Auto (default) | Hears the live input | Hears the clips, except inside a punch range or selection, where it hears the live input | Hears the live input while punched in; hears the clips again the instant it punches out |
| Armed, monitor On | Live input | Live input | Live input |
| Armed, monitor Off | Nothing | Clips | Nothing (for singers using the interface's own direct monitoring) |

- The cue send is a pre-fader send to a cue bus that feeds the chosen headphone output, so the singer's mix does not move when the engineer rides the fader.
- The live input runs through the low-latency monitor path (Spec 3): inserts reporting more than 64 samples are skipped while monitoring.
- The monitor button sits on the track header beside the arm button and the input picker, per the design plan's interaction rules.

## Failure handling

A failure during recording must never cost the singer a take silently. Each case below has one defined behaviour, and every one is visible to the user.

| What goes wrong | What Campus does | What the user sees |
| --- | --- | --- |
| Disk too slow; record buffer more than half full | Keeps recording; the writer catches up | A yellow disk light in the transport bar |
| Record buffer full | Keeps writing what it can, marks the gap in the take with its length | Take flagged "has a gap" in red, with the time of the gap |
| Disk nearly full (under 2 minutes of record time left for the armed inputs) | Warns before record starts and during it | A warning with the minutes left |
| Disk full mid-take | Stops the pass cleanly, keeps everything written | The take up to that point, and a message |
| App crashes or power is lost | The WAV header was updated within the last second, so the file holds all but at most the last second | On relaunch, crash recovery offers the orphaned take back (Spec 2) |
| Interface unplugged mid-take | Stops the pass, keeps the take, stops the transport | A message naming the device |
| CPU overload (audio dropout) | Recording continues. If the driver reports lost input, the take is flagged with the time of the gap | The dropout counter goes up |

Recording never stops because of a warning; only a full disk or a lost device ends a pass early.

## Open questions

Each has a default the build uses unless the owner changes it.

- [ ] **Pre-roll and post-roll defaults.** Default: 2 bars before, 1 bar after.
- [ ] **Loop record: which cycle wins the comp?** Default: the last full cycle.
- [x] **Record on the fly keeps audio before the press.** The pass file runs from playback start, so each punch has handles back to it, and a second press punches out (owner, 11 Dec 2026).
- [ ] **Cue mix on 2-output interfaces.** The owner's Scarlett 2i2 4th Gen has one pair of line outputs, and its headphone jack appears to play the same mix ([Focusrite guide](https://userguides.focusrite.com/hc/en-gb/articles/19640363197458-2i2-4th-Gen-hardware-features); to confirm on the unit). If so, on that interface the cue bus and the main mix go to the same place, and "Add vocal booth" skips the separate cue send. Default: offer a cue send only when the interface has a second output pair.
- [ ] **Inputs at MVP.** Default: up to 8 armed inputs at once, enough for a vocal plus a guitar or a small group; more after the spike measures disk speed.
