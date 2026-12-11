# LKA Campus Spec 6: Step Grid and Patterns

Status: draft for owner review, 10 Dec 2026. Phase 1 spec; no code until approved.

## Goal

A new song makes sound in ten seconds: the step grid is open on launch with the starter kit loaded, and pressing play loops the pattern while the user clicks steps. Patterns are reusable blocks that go on the timeline as clips. This spec covers the grid, the pattern pool and how pattern clips play. It builds on Spec 1 (patterns and the link toggle), Spec 2 (saving) and Spec 7 (Talent Show, which plays most grid rows).

## The grid

The grid lives in the bottom panel under the timeline (design plan, main surfaces), the same way the piano roll does (Spec 13), and shows one pattern at a time. It opens there on a new song, not full-window (owner, 11 Dec 2026); a Maximise button gives it the whole window below the transport bar and Restore puts it back. Each row is one sound; each column is one step.

```
 Pattern: [Beat 1 v]  [+ New] [Clone]  Length [1 bar v]  Steps [1/16 v]  Swing [ 0 %]  [Link: off]
 ------------------------------------------------------------------------------------------------
 M S  Kick      [x][ ][ ][ ] [x][ ][ ][ ] [x][ ][ ][ ] [x][ ][ ][ ]
 M S  Snare     [ ][ ][ ][ ] [x][ ][ ][ ] [ ][ ][ ][ ] [x][ ][ ][ ]
 M S  Hat       [x][ ][x][ ] [x][ ][x][ ] [x][ ][x][ ] [x][ ][x][ ]
 M S  808  (C)  [x][ ][ ][ ] [ ][ ][x][ ] [ ][ ][ ][ ] [ ][ ][ ][ ]   <- note row: note shown per step
 [+ Add row]   (or drop a sample from the browser or Windows Explorer)
```

| Part | What it does |
| --- | --- |
| Pattern picker | Shows the current pattern; lists every pattern in the pool with its colour |
| New / Clone | New makes an empty pattern with the same rows; Clone duplicates the current one (new id, Spec 1) |
| Length | 1, 2, 4 or 8 bars. Default 1 bar |
| Steps | Step size: 1/8, 1/16 (default), 1/32, or 1/16 triplets (12 per bar) |
| Swing | 0 to 100 %. Delays every second step; 100 % lands it on the triplet. Default 0 % |
| Link toggle | Spec 1's toggle, off by default. Saved with the song |
| Row: M / S | Mute and solo for that row inside the grid only. The mixer has its own mute and solo |
| Row name | Click to audition the sound; right-click for rename, colour, change sound, delete row |

**Mouse.** Left-click turns a step on, right-click turns it off, and dragging along a row paints or erases, so a hat line is one drag. Scrolling over a step changes its velocity (shown as the step's fill height). Double-clicking a row name opens that sound in Talent Show (Spec 7).

**Keyboard.** Space plays and stops. Arrow keys move a step cursor; Enter toggles the step under it. Ctrl+D clones the pattern, as Clone does, while the grid has focus (on the timeline it duplicates clips, Spec 9).

## Steps and note rows

Every row is either a hit row (drums: every step plays the same sound) or a note row (808s, keys: every step also has a note). Note rows let a user write an 808 line or a chord stab straight in the grid; the basic piano roll (Spec 13, moved into Phase 1 by the owner on 10 Dec 2026) edits the same notes in more detail.

| Per step | Hit row | Note row | Default |
| --- | --- | --- | --- |
| On / off | Yes | Yes | Off |
| Velocity | 1 to 127 | 1 to 127 | 100 |
| Note | No | Any MIDI note; the picker shows the song key's scale notes first (Spec 1, song key) | The row's root note |
| Length (in steps) | No | 1 to the end of the pattern; a long 808 is one step held | 1 step |
| Slide to next note | No | On / off: glides pitch into the next step's note | Off |

- A note row shows a thin strip under it with each step's note name; clicking a step's note opens a small scale-first note picker. Up and Down keys move the selected step's note through the scale.
- The song key lives in the transport bar. Changing it never moves existing notes; it only changes which notes the picker offers first.
- Chords are rows: three keys rows on the same sound make a triad. A row can also hold chords drawn in the piano roll (Spec 13); a chord tool that stamps them in one click is Phase 2.
- Internally each step becomes a note at a tick position (960 per quarter note, Spec 1), so the piano roll (Spec 13) opens the same notes with nothing converted.

## Rows and sounds

A row points at one target, and the target decides what plays. Most rows target a Talent Show pad; a row can also target any instrument track, including a third-party VST3 synth (Spec 11).

| Row target | What a step sends | Example |
| --- | --- | --- |
| Talent Show pad (hit row) | A note-on for that pad's MIDI note | Kick on pad A1 |
| Talent Show pad in chromatic mode (note row) | The step's note, which pitches the pad's sample (Spec 7) | 808 on pad A7 |
| Instrument track (note row) | The step's note, to that track's instrument | A VST3 piano |

- Dropping a sample on the grid (from the browser or Windows Explorer) adds a row, puts the sample on the next free pad of the kit's Talent Show, and copies the file into the song's `Audio/` folder (Spec 2's import rule).
- Rows are shared by every pattern in the song, as on a drum machine: a new pattern starts with the same rows, empty. A row with no steps in the current pattern is shown dimmed, never hidden, so the layout stays put.
- Deleting a row asks first if any pattern has steps on it, and is undoable.

## Patterns on the timeline

A pattern plays from the timeline as a pattern clip. The clip's position decides when the pattern plays; the pattern's rows decide which instruments play it.

1. **Drag** the pattern name from the grid header onto the timeline, or press **P** to drop the current pattern at the playhead on the selected track.
2. A pattern clip is beat-locked (Spec 1) and as long as its pattern. Dragging its right edge longer repeats the pattern; shorter cuts it off.
3. Copying a pattern clip follows the link toggle exactly as in Spec 1's table: off makes an independent copy with its own pattern, on shares the pattern and shows a link mark.
4. Double-clicking a pattern clip opens its pattern in the grid.
5. A pattern clip can sit on any lane of any Instrument or Audio track ("any clip on any lane", design plan). Vocal tracks take only takes and comps. By default a dropped clip lands on the track of the pattern's first row.

## Pattern mode and Song mode

The transport has one visible switch: **Pattern** plays the current pattern on a loop; **Song** plays the timeline. This is what lets a new user hear a beat without placing anything, and it never changes on its own.

| Situation | Mode it opens in |
| --- | --- |
| A new song | Pattern |
| Opening a saved song | The mode it was saved in |
| Pressing play with the grid focused and the timeline empty | Pattern, whatever the switch says, with the switch lit to show it |

The first time a clip lands on the timeline, a one-line hint points at the switch. It does not flip the switch.

## Starter content on launch

A new song opens with one Instrument track named "Kit" holding Talent Show loaded with the starter kit, and one empty 1-bar pattern named "Beat 1" with eight rows: Kick, Snare, Clap, Closed hat, Open hat, Perc, 808 (note row) and Keys (note row). Tempo 140 BPM, key C major (owner, 10 Dec 2026). The kit's sounds and their licence are in Spec 7.

## What is saved

Each pattern is saved in the song's pattern pool (Spec 2), with steps stored as notes so the file stays small and readable. A trimmed example:

```json
{
  "id": "pat_2b81f0c94d6e7a13",
  "name": "Beat 1",
  "color": "#FFD23F",
  "lengthTicks": 3840,
  "stepTicks": 240,
  "swing": 0.0,
  "notes": [
    { "row": "row_5c0e9a1f3b7d2468", "tick": 0, "lengthTicks": 240, "velocity": 100 },
    { "row": "row_e81d40c2a96f7b35", "tick": 0, "lengthTicks": 720, "velocity": 110, "note": 36, "slide": false }
  ]
}
```

One bar of 4/4 is 3,840 ticks and a 1/16 step is 240. The rows themselves (id, name, target, hit or note, root note, colour) are saved once at song level, since every pattern shares them.

## Open questions

Each has a default the build uses unless the owner changes it.

- [ ] **Steps per bar.** Default: 16 (1/16 notes), with 1/8, 1/32 and 1/16 triplets in the menu.
- [ ] **Starting rows.** Default: Kick, Snare, Clap, Closed hat, Open hat, Perc, 808 and Keys, all empty.
- [x] **New-song tempo and key.** 140 BPM, C major (owner chose C major, 10 Dec 2026).
- [ ] **Pattern lengths.** Default: 1, 2, 4 or 8 bars, one length for every row of a pattern (different row lengths wait for a later phase).
- [ ] **Swing range.** Default: 0 to 100 %, where 100 % is a full triplet feel, starting at 0 %.
- [ ] **Pattern mode for new songs.** Default: yes, with a visible Pattern / Song switch that never flips by itself.
- [ ] **Rows shared by all patterns.** Default: yes, like a drum machine. The alternative is each pattern having its own rows.
- [ ] **Live MIDI-keyboard recording into patterns.** Default: Phase 2. Phase 1 plays a MIDI keyboard live through the armed instrument but does not record it.
