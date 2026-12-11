# LKA Campus Spec 19: Capture Buffer and Pass Colours

Status: draft for owner review, 11 Dec 2026. Phase 2 spec; no code until approved.

## Goal

The best take is often the one sung or played when nobody pressed record. With the capture buffer, an armed track is always listening, and one key turns what just happened into a take or a pattern. Pass colours make takes recorded together on several tracks easy to match. Both build on Phase 0 groundwork: Spec 4's capture ring and Spec 1's pass id.

## Audio capture

Spec 4 keeps the last 10 seconds of every armed input in memory, for pre-roll. Phase 2 extends this to minutes, on disk.

- **What is kept.** While a track is armed, its raw input (before any insert, as Spec 4 captures it) is also written to a rolling file in the song's `Cache/Capture/` folder, holding the last **5 minutes** per armed input. This uses the same take writer thread as recording (Spec 3), at the same format (32-bit float WAV, Spec 2). It runs whether the transport is playing or stopped.
- **Capture.** Press **Capture** in the transport bar (Ctrl+Shift+C). What happens depends on what the transport was doing:

| Before Capture | Result |
| --- | --- |
| Playing (not recording) | Everything from the last time play started, up to 5 minutes, becomes a new take on each armed track, placed exactly where it was heard (Spec 4's placement shift). It wins its range in the comp, like any new pass (Spec 1) |
| Stopped | The last continuous stretch of sound (silence over 2 s ends it), up to 5 minutes, goes into the browser's **Captures** list (Spec 20) as an audio file, ready to drag anywhere |
| Recording | Nothing: the pass is already being recorded |

- A captured take gets a pass id, a colour and a lane like a recorded one, and is one undo step. Its audio file is copied into `Audio/` (named `<Track> C<n>.wav`) at the moment of capture; the rolling file itself is never part of the song.
- **Disk use.** About 11 MB per minute per mono input at 48 kHz: 55 MB per armed mono input for 5 minutes. The rolling files are deleted when the song closes.
- **Privacy.** The input is written to disk only while a track is armed, and the transport bar shows a small "Capture on" light then. Preferences has "Keep a capture buffer while armed" (default on) and the length (1, 5 or 15 minutes).

## MIDI capture

Spec 16 records a keyboard into patterns when record is pressed. MIDI capture gets back what was played without it.

- While an Instrument track is armed, Campus keeps every note played on it in memory for the last 5 minutes, with its time.
- **Capture** with the transport playing turns everything played since play started into notes, exactly as a Spec 16 pass would have recorded them: into the current pattern in Pattern mode, or into a new pattern clip in Song mode.
- **Capture while stopped** makes a new pattern from the last phrase (ended by 2 s with no notes), at the song's tempo, starting the first note on beat 1 and sized to whole bars (up to 8). Campus does not guess the tempo from the playing in Phase 2.

## Pass colours

Spec 8 colours each take lane in order (yellow, pink, violet, tangerine, owner's defaults). Phase 2 makes the colour follow the **pass**, not the lane, across tracks.

- Every take recorded in the same press of record shares a pass id (Spec 1). All takes of one pass get the same colour and the same pass number ("P4") on every track, so the lead and its double from pass 4 are both pink and both read P4.
- On a single track nothing visibly changes: each new pass still takes the next colour in the owner's order.
- **Recolouring** a lane (Spec 8: swatch or right-click) recolours that pass on every track that has it. Holding Alt while picking recolours this lane only.
- Old songs get pass colours on opening, because Spec 1 stored pass ids from Phase 1 on.
- **Captured takes** (above) count as a pass of their own.

Comping several tracks together (one swipe choosing the same pass on the lead and its double) is not in Phase 2.

## What is saved

Nothing new for captures: a captured take is a normal take and audio file. A take's `colour` key (Spec 2) moves to the pass: the song gains a `passes` list of `{ id, number, colour }`, and a take keeps its own `colour` only when it was recoloured with Alt. The capture preferences are per-user, not song data. `formatVersion` goes up by one.

## Automation

Control moves made while playing in Read are kept the same way, one per control, and written with Keep last move (Spec 18).

## Open questions

Numbers run on from Spec 18.

- [ ] **39. Capture buffer length.** Default: 5 minutes per armed input, on disk in `Cache/Capture/`, deleted when the song closes.
- [ ] **40. Capture key.** Default: Ctrl+Shift+C, plus a Capture button in the transport bar.
- [ ] **41. Capture while playing.** Default: captures from the last play start and lands as a take where it was heard, winning its comp range.
- [ ] **42. Capture while stopped.** Default: the last phrase (ended by 2 s of silence) goes to the browser's Captures list, not the timeline.
- [ ] **43. Capture on by default.** Default: on whenever a track is armed, with a "Capture on" light and a preference to turn it off.
- [ ] **44. MIDI capture.** Default: same key; while stopped it makes a pattern at the song tempo, first note on beat 1, no tempo guessing.
- [ ] **45. Colour follows the pass.** Default: one colour and number per pass across all tracks; recolouring changes every track, Alt changes one lane.
- [ ] **46. No group comping.** Default: comping several tracks with one swipe waits until after Phase 2.
