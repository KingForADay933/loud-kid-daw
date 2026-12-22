# LKA Campus Spec 13: Basic Piano Roll

Status: draft for owner review, 10 Dec 2026. Phase 1 spec; no code until approved.

## Goal

Melodies, chords and 808 lines get a proper editor in the alpha, not only the step grid's note rows. On 10 Dec 2026 the owner moved a **basic** piano roll from Phase 2 into Phase 1: drawing, moving, stretching, velocity and keep-in-key. The extras shown in the mockup (chord stamp, ghost notes, fold to scale) stay in Phase 2.

Clickable mockup: [LKA Campus mockups, screen 2](https://claude.ai/artifact/BBweE6TumKiRqwuY38oZUh) (it also shows the Phase 2 extras).

## What it edits

The piano roll edits the notes of **one note row in one pattern**. These are the same notes the step grid shows (Spec 6 stores every step as a note at a tick position, 960 per quarter note, Spec 1), so nothing is converted and both editors always show the same data.

- **Opening it.** Double-click a note row's name in the grid, or press Enter on a selected note row. Double-clicking a pattern clip on an Instrument track opens its pattern in the grid as before (Spec 6); from there the row opens the piano roll.
- **Where it shows.** A "Piano roll" tab in the bottom panel under the timeline, beside "Step grid" and "Mixer", so the arrangement stays in view while editing (owner, 11 Dec 2026). A Maximise button gives it the whole window below the transport bar and Restore puts it back (F11 inside the panel). The panel's height is dragged from its top edge and remembered.
- **Undocking** into its own window, for a second screen, is planned for later (not Phase 1 or 2). The panel is built so its contents can move into a window without changes.
- **Hit rows** (drums) stay grid-only in Phase 1. Opening a hit row offers "Make this a note row" (Spec 6 already allows the change).

### Notes the grid cannot show

The piano roll allows two things a grid step cannot hold, so the grid shows a marker for them and does not edit them itself:

| In the piano roll | In the step grid |
| --- | --- |
| A note that starts between steps (snap off, or a finer snap than the grid's step size) | A small notch on the step it falls in. Clicking that step opens the piano roll at the note |
| Several notes starting on the same step (a chord on one row) | The step shows its highest note and a "+2" badge. Note-picker changes apply to that top note only |

Turning a step off in the grid removes every note that starts in that step, as one undo step, and the hint says how many.

## Layout

Example song in C minor (new songs start in C major, Spec 6):

```
 [P B C S T D E Y]  Snap [1/16 v]  New note [1/4 v]  Key: C minor  [Keep in key: on]     [Undo] [Oct up] [Oct down]
 ------------------------------------------------------------------------------------------------------------
 Pattern: Chords A   | keys | 1           2           3           4
 Row: Keys           |  C5  | ...........................................
 Selected note       |      | [Eb4 ====]   [Eb4 ====]
   Note  Eb4         |  C4  | [C4  ====]   [C4  ====]            <- C rows tinted, in-key rows lighter
   Start 1.1.1       |      |
   Length 6 steps    |  C3  |
   Velocity 100      | Vel  | |  |   |  |    |   |                 <- velocity lane
   [Up in key] [Down in key] [Slide] [Delete]
```

| Part | What it does |
| --- | --- |
| Keyboard | One key per row. Clicking a key plays that note through the row's instrument. C keys are labelled with their octave (C3, C4...) |
| Ruler | Bars and beats of the pattern; the pattern's length (Spec 6: 1, 2, 4 or 8 bars) is the editable area |
| Note area | Rows in the song key are lighter; C rows are tinted; rows outside the key are darker. One vertical line per beat, a stronger one per bar |
| Velocity lane | One stem per note, height = velocity. Drag a stem to change it |
| Inspector | The pattern and row, and the selected note's pitch, start (bar.beat.step), length, velocity and slide. Up / Down in key and Delete buttons |
| Playhead | Shows inside the pattern in Pattern mode, and inside the clip being edited in Song mode |

The view starts scrolled so the row's notes are centred; an empty row starts around its root note (Spec 6). Ctrl + scroll zooms time, Shift + scroll zooms rows, scroll moves up and down, as on the timeline (Spec 9).

## Gestures

Draw is the default tool. The piano roll uses the timeline's FL-style tools and letters (Spec 9; owner, 11 Dec 2026, behavior study T4): Draw (P), Paint (B, drag to lay a run of notes at the New note length), Slice (C, cut notes), Slip (S, slide notes inside the pattern without moving its edges), Mute (T, muted notes stay but do not play), Delete (D), Select (E) and Playback (Y, click to hear from there). Holding a letter borrows the tool while held, and Alt pressed during a drag turns snap off, as on the timeline. Every gesture is one undo step (Spec 1).

| Gesture | Result |
| --- | --- |
| Click an empty spot (Draw) | Adds a note with the "New note" length at the snapped position. Keep dragging right to set its length |
| Drag a note's body | Moves it in time (snapped) and pitch |
| Drag a note's right edge (last 6 px, as Spec 9's trim zone) | Changes its length |
| Right-click a note, or click it with Delete (D) | Deletes it |
| Ctrl-drag on an empty spot | Box-selects notes (Ctrl selects in every tool, Spec 9) |
| Shift-drag a note or selection | Copies it (as on the timeline, Spec 9) |
| Alt pressed during a drag | No snap, as on the timeline (Spec 9) |
| Alt+click (left or right button) | Plays every note of the row in line with the pointer, for as long as the button is held; drag to scrub. Works in every tool and changes nothing (owner, 22 Dec 2026) |
| Double-click a note | Toggles slide (Spec 6: glides into the next note, for 808s) |

**Keys.** Delete removes the selection. Up / Down move it one scale step in the song key (with Keep in key on) or one semitone (off); Shift + Up / Down moves an octave. Left / Right nudge by the snap value. Ctrl+D duplicates the selection right after itself. Ctrl+A selects every note in the row. Q quantizes the selection's starts to the snap value (the whole row when nothing is selected). Space plays and stops.

**Hearing notes.** Drawing a note, or moving one to a new pitch, plays it briefly through the row's instrument. A preference turns this off (default on).

## Keep in key

The song key lives in the transport bar (Spec 6). The piano roll uses it in one way at Phase 1:

- **Keep in key on** (default): a note drawn or moved onto an out-of-key row lands on the nearest in-key note above it, and Up / Down move by scale steps, so a chord stays a chord of the key when moved.
- **Keep in key off:** notes go exactly where they are put; Up / Down move by semitones.
- Existing out-of-key notes are never moved by the switch or by changing the song key. They show a small marker, and the inspector says "out of key".
- Scales at Phase 1 are the major and natural minor of each of the 12 roots, matching Spec 6's key picker.

## Snap and lengths

- **Snap** follows Campus's one snap toggle (design plan interaction rules); the value menu here is 1/32, 1/16 (default), 1/16 triplet, 1/8, 1/4 and 1 bar.
- **New note** length remembers the last length drawn or stretched, so drawing a run of 1/8 notes takes no menu trips. Default 1/4.
- Notes cannot start before the pattern or run past its end; a stretch stops at the pattern's end. Making the pattern shorter (Spec 6) keeps notes past the new end, hidden, until the pattern is made longer again.

## What waits for Phase 2

Shown in the mockup, not in the alpha:

- Chord stamp: one click draws a chord built from the song key's scale on the clicked note. The owner chose (11 Dec 2026) that it covers **triads and 7th chords**, each in **root position or any inversion** (1st and 2nd for triads, 1st to 3rd for 7ths). The toolbar shows the chord type and inversion, and the chord's name (for example Dm7b5, 1st inversion) appears as it is drawn
- Ghost notes from other rows or patterns
- Fold to scale (hide out-of-key rows)
- Humanize, strum, and scale changes beyond major and natural minor
- Recording from a MIDI keyboard into the pattern (already Phase 2 in Spec 6)
- Automation and other MIDI controllers in the lower lane
- Editing several rows at once

## What is saved

Nothing new in the song's data: notes stay in the pattern pool exactly as Spec 6 saves them, with `tick`, `lengthTicks`, `velocity`, `note` and `slide`, so off-step notes and chords need no new keys. The piano roll's view (zoom, scroll, snap value, Keep in key) is a per-user preference, not song data, so opening a friend's song never changes their view.

## Open questions

Each has a default the build uses unless the owner changes it.

- [x] **Keep in key on by default.** On for every song (owner, 11 Dec 2026).
- [x] **Where it opens.** A tab in the bottom panel with a Maximise button; undocking later (owner, 11 Dec 2026).
- [ ] **Chords in the grid.** Default: a grid step with several notes shows the top note and a "+N" badge, and the note picker edits only that top note.
- [ ] **Default new-note length.** Default: 1/4, then whatever was last drawn.
- [ ] **Audition while drawing.** Default: on, with a preference to turn it off.
- [ ] **Double-click toggles slide.** Default: yes, because Phase 1 has no other per-note action on double-click.
