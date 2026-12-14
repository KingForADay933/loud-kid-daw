# LKA Campus Spec 16: Recording a MIDI Keyboard into Patterns

Status: draft for owner review, 11 Dec 2026. Phase 2 spec; no code until approved.

## Goal

A producer plays a part on a MIDI keyboard or pad controller and it lands in a pattern, as notes they can then fix in the grid or piano roll. Phase 1 already plays a keyboard live through the armed instrument (Spec 6); Phase 2 records it. Recorded notes are ordinary pattern notes (Spec 6, Spec 13), so nothing new is stored.

## Where the notes go

Recording into patterns keeps Campus's one rule for beats: notes live in patterns, and the timeline holds pattern clips (Spec 6). Where a pass lands depends on the Pattern / Song switch, which never flips by itself (Spec 6).

| Mode | Press record (Ctrl+Space, Spec 8) | Result |
| --- | --- | --- |
| Pattern | Every track's current pattern loops together from its start after the count-in (Spec 6) | Notes go into the armed track's current pattern. Each loop cycle adds to what is there (overdub) |
| Song, armed Instrument track | Records over the timeline like an audio pass: selection, punch or on the fly (Spec 4) | A new pattern clip over the recorded range, holding a new pattern. The pattern belongs to that track (Spec 6). Passes longer than 16 bars (Spec 6's longest pattern) become consecutive 16-bar patterns, named "Keys rec 1", "Keys rec 2"... |

### Which row a note lands on

| Track's instrument | Notes played | Land on |
| --- | --- | --- |
| Talent Show, key on a drum pad's note (36 to 99, Spec 7) | A kick, snare... | That pad's hit row. A pad with no row yet gets a new hit row |
| Talent Show, selected row is a note row (chromatic pad, Spec 7) | Any key | The selected note row, at the pitch played. Campus sends them on that pad's own MIDI channel, as the grid does |
| VST3 instrument | Any key | The selected note row (a new pattern gets one note row) |

A note row picked in the grid before recording stays the target for the whole pass. Changing rows mid-pass starts sending later notes to the new row, so a user can play bass then chords in one loop.

## Timing

- **Latency.** A note is placed where the player heard the music when they pressed the key: its arrival time minus the output latency (Spec 3), the same compensation Spec 4 applies to audio. MIDI driver jitter is not corrected.
- **Input quantize.** Off by default: notes are kept exactly as played, between steps if that is where they fell (Spec 13 shows them with a notch in the grid). A menu next to record offers "Quantize as I play" to the snap value. Q in the piano roll quantizes afterwards (Spec 13).
- **Count-in.** Pattern mode always counts in 1 bar, using the metronome sound (Spec 8), whether the metronome is on or off. Song mode follows Spec 8's pre-roll and count-in.

## What is recorded

| Played | Recorded as |
| --- | --- |
| Note on and off | A note with its velocity and length |
| Sustain pedal (CC 64) | Lengths: a held note runs until the pedal comes up. No pedal data is kept |
| Pitch bend, mod wheel, other controllers | Played live through the instrument, not recorded in Phase 2 |
| Notes held past the pattern's end | Cut at the end. In Pattern mode, a note held over the loop point is cut at the end and does not restart |

## Undo and overdub

- **Each loop cycle in Pattern mode is one undo step,** so Ctrl+Z after a bad cycle takes off only that cycle. Stopping ends the pass.
- **Overdub vs replace.** The record menu offers "Replace": each cycle clears the target row before adding. Default: overdub.
- **Ctrl+Period** (Spec 8's discard) during a pass removes everything that pass added.
- A Song mode pass is one undo step, like an audio pass (Spec 1).

## Not in Phase 2

Step input (press a key, the note goes on the cursor step), recording controller lanes, and recording into several rows by key range are later. Getting back notes played while not recording is the MIDI side of the capture buffer (Spec 19).

## Open questions

Numbers run on from Spec 15.

- [ ] **18. Pattern mode overdubs.** Default: every loop cycle adds notes; "Replace" is an option in the record menu.
- [ ] **19. One undo step per loop cycle.** Default: yes.
- [ ] **20. Input quantize.** Default: off; notes are kept exactly as played.
- [ ] **21. Pattern mode count-in.** Default: always 1 bar, even with the metronome off.
- [ ] **22. Long Song mode passes.** Default: split into consecutive 16-bar patterns.
- [ ] **23. Sustain pedal.** Default: becomes note lengths; no pedal data kept.
- [ ] **24. Bend and mod wheel.** Default: played live, not recorded, in Phase 2.
- [ ] **25. Step input.** Default: not in Phase 2.

## As built (14 Dec 2026)

- Phase 1 never connected a MIDI keyboard, so this adds live playing too. Campus opens every MIDI input it finds (and ones plugged in later, checked every 2 s). The keyboard plays the armed instrument track, else the step grid's track. Messages go straight from the MIDI driver's thread to the engine (`Engine::sendLiveInput`), not through the message thread.
- Instrument tracks have an R (arm) button. Ctrl+Space with an instrument track armed (or selected, when nothing is armed) records the keyboard.
- Picking a row name in the step grid picks where the keys go: a note row takes every key; a hit row (or nothing picked) leaves keys 36 to 99 on their Talent Show pads.
- The 1-bar count-in is in the engine (`TransportCommand::countIn`): the position holds still and only the click plays.
- The MIDI chip in the transport bar holds Overdub / Replace, Quantize as I play (to the piano roll's snap), and lists the keyboards Campus hears.
- Logic is headless in `app/src/patterns/MidiRecord.*`, tested in `app/tests/MidiRecordTests.cpp`; the count-in in `engine/tests/EngineLibTests.cpp`.
