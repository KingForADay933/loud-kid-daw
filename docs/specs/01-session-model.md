# LKA Campus Spec 1: Session Model

Status: draft for owner review, 10 Dec 2026. Phase 0 spec; no code until approved.

## Scope and rules

The session model is the one in-memory copy of a song: tracks, clips, takes, patterns, mixer, automation, tempo and key. The interface edits it, the file format (Spec 2) saves it, and the engine (Spec 3) plays a compiled copy of it. It is a Phase 0 spec, so nothing here is built until the owner approves it.

Three rules hold everywhere:

1. **Only the message thread touches the model.** The audio thread never reads it; it plays a playback graph built from a snapshot. Workers get read-only snapshots.
2. **Every change is a command.** No view or worker writes a field directly. That is what makes undo cover comps, pitch edits and mixer moves alike.
3. **Objects are found by id, never by position.** References between objects (a clip to its pattern, a comp to its takes) are stable ids that survive save, load and undo.

**Built on JUCE's ValueTree.** Each object is a ValueTree node wrapped in a typed C++ class (`Track`, `Clip`, `Take`...), so code never handles raw property strings. ValueTree gives undo, change listeners and serialisation for free, and the typed wrappers plus schema tests keep it from turning into loose string keys. This is a JUCE class, so it adds no new dependency.

## Objects

A song has fifteen object types. Pools at song level (patterns, audio files) hold shared things once; tracks point into them by id.

| Object | Parent | Holds | First phase |
| --- | --- | --- | --- |
| Song | none (root) | Name, sample rate, tempo map, time-signature map, song key and scale, loop range, markers, pools, tracks | 1 |
| Tempo map | Song | Ordered tempo points (bar position, BPM). One point at MVP | 1 |
| Song key | Song | Root note and scale. Read by the step grid, piano roll and VPitch | 1 |
| Audio file | Song's audio pool | File name in the song folder, content hash, sample rate, channels, length in samples | 1 |
| Pattern | Song's pattern pool | Name, owner track id, length in bars, notes per row, colour. Its clips stay on its owner track (Spec 6) | 1 |
| Track | Song | Type (Audio, Vocal, Instrument, Bus, Group, Master), name, colour, parent group id, input, output, arm, monitor, mute, solo, lanes, mixer strip | 1 |
| Lane | Track | Clips in time order. Vocal tracks have one comp lane plus one take lane per pass | 1 |
| Clip | Lane | Kind (audio or pattern), start, length, source reference, offset into source, gain, fades (length, curve, crossover), lock mode | 1 |
| Take | Vocal track | One recorded pass: audio-file id, pass id, rating 1 to 5, colour, created time | 1 |
| Comp | Vocal track's comp lane | Ordered segments, each a time range pointing at one take | 1 |
| Mixer strip | Track | Fader, pan, insert slots, sends, meter taps | 1 |
| Insert slot | Mixer strip | Processor type (LKA built-in or VST3), its state, bypass, enabled | 1 |
| Send | Mixer strip | Target bus id, level, pre or post fader, sidechain-only flag. Every strip gets one send per FX bus automatically (Spec 10); the cue bus is an FX bus that defaults to pre-fader | 1 |
| Automation lane | Track | Parameter id (LoudKidCore prefixed id or VST3 parameter), points, curve shapes, automation clips | 2 |
| Automation clip | Automation lane | Start, length, a shape (points with curves), optional LFO settings, link id when linked (Spec 18) | 2 |

A Group track is a folder and a bus at once: tracks inside it fold under its header and their output runs through its strip (owner adopted Ableton-style groups, 11 Dec 2026, behavior study S3). The master track always exists and cannot be deleted. A new song also has one mix bus with Assembly and a master with Honor Roll, per the "finished by default" principle. Pitch and timing maps for inline VPitch hang off the clip in Phase 2 and are left out here on purpose.

## Time and identity

Every clip is either beat-locked or time-locked, and that choice decides how its position is stored. Beats need musical positions that follow tempo; recorded vocals need sample-exact positions that never drift.

| Lock mode | Position stored as | Used by default for | On a tempo change |
| --- | --- | --- | --- |
| Beat-locked | Ticks, 960 per quarter note, 64-bit integer | Pattern clips, notes, imported loops, automation points | Moves with the beat |
| Time-locked | Samples at the song's sample rate, 64-bit integer | Recorded takes, comps, imported one-shots | Stays at the same moment in time |

- Lengths and offsets into audio files are always in samples, so a take never shifts by rounding.
- A user can switch a clip's lock mode; the position is converted once through the tempo map. Phase 3 tempo-following audio adds a third mode, "warped", on top of this.
- The song's sample rate is fixed when the song is made (44.1 or 48 kHz at MVP) and every recorded file uses it.

**Ids.** Every object gets a random 64-bit id when it is created, written as 16 hex characters with a type prefix (for example `trk_3f9a0c21b7e4d518`). Ids are never reused and never change, even across undo and redo. Duplicating an object gives the copy new ids for itself and everything inside it, except references to shared pool items, which stay the same.

## Patterns and linking

Copies of a pattern are independent by default, and linking is a toggle the user turns on, never always-on (owner decision, 10 Dec 2026). The model does this with one rule: a pattern clip points at a pattern in the pool, and the toggle decides whether a copy points at the same pattern or a fresh duplicate.

| Action | Link toggle off (default) | Link toggle on |
| --- | --- | --- |
| Copy or drag-duplicate a pattern clip | Duplicates the pattern in the pool (new id, name gets a number) and points the new clip at it | New clip points at the same pattern id |
| Edit steps or notes in one clip | Only that clip changes | Every clip pointing at that pattern changes |
| "Make unique" on a linked clip | Not shown | Duplicates the pattern for that clip only |

- The toggle lives in the pattern grid's header and is saved with the song, so it reopens as the user left it.
- Linked clips show a small link mark and share a colour, so a user can see what an edit will touch before making it.
- Patterns no clip uses stay in the pool (they show in the browser) until the user deletes them.

## Takes and comps

A vocal track keeps every pass as a take and plays only its comp. Takes are never edited or deleted by recording; the comp is a list of pointers into them, so building and rebuilding a comp costs nothing on disk.

- **Take.** One recorded pass. It points at one audio file (or a range of one, for loop recording; see Spec 4), sits in its own take lane under the track, and carries a rating from 1 to 5 (unrated by default).
- **Pass id.** Every take recorded in the same press of record shares a pass id across all tracks armed at that moment. Phase 2 uses it to colour and number matching takes across tracks; storing it from Phase 1 means old songs get those colours for free.
- **Comp.** An ordered list of segments with no gaps or overlaps. Each segment is a time range plus the id of the take it plays. A swipe across a take lane replaces the comp's segments in that range. Silence is a segment with no take.
- **New pass rule.** When a pass finishes, it wins its recorded range in the comp; the rest of the comp is untouched. The user can swipe back to any earlier take at any time.
- **Ratings filter.** Filtering to, say, 4 and 5 hides lower-rated take lanes from view only; it never changes the comp or deletes anything.
- **Deleting.** Deleting a take removes it from the lanes and from the comp (its ranges become silence) and is undoable. The audio file stays in the song folder until the user runs an explicit "Clean up unused audio" (Spec 2).

## Commands and undo

Every edit is a command with a do and an undo step, and one user gesture is one undo step. Commands run on the message thread through JUCE's UndoManager.

- **Gestures merge.** A fader drag, a knob turn or a swipe comp sends many small changes; they merge into one undo step when the mouse is released.
- **Compound actions are one step.** "Add vocal booth" makes a track, a cue send, a monitor setting and a VStrip insert, and undoes in one step. Recording a pass (new take, new lane, comp update) is also one step.
- **What undo covers.** Everything in the model: arrangement, takes, comps, ratings, patterns, mixer, inserts and their parameters, tempo and key. It does not cover audio-device settings, window layout or preferences, which are not part of the song.
- **What undo never does.** It never deletes an audio file. Undoing a recording hides the take; the file stays until "Clean up unused audio".
- **History size.** Kept in memory for the open song, capped at 1,000 steps. It is not saved to disk at MVP.
- **After each step.** The model marks the song unsaved, tells the views, and asks the engine side to rebuild the playback graph (Spec 3). Changes that only move a parameter skip the rebuild and go straight to the engine as a parameter update.

## Open questions

These are guesses to confirm. Each has a default the build will use if the owner does not change it.

- [ ] **One tempo at MVP?** Default: one tempo and one time signature per song in Phase 1; the tempo map holds one point and grows in a later phase.
- [ ] **Sample rates at MVP.** Default: 44.1 and 48 kHz only, picked when the song is made. Higher rates later.
- [ ] **Undo history size.** Default: 1,000 steps. (Dec 2026: the undo journal also writes them next to the song on every save and autosave, so undo survives closing Campus or a crash; see `model/src/UndoJournal.h`.)
- [ ] **New pass wins its range in the comp.** Default: yes. The alternative is keeping the old comp and making the user swipe the new take in.
