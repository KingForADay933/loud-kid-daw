# LKA Campus Spec 22: Sketch Pad

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

Jam first, arrange second. A producer throws loops, patterns and vocal ideas into slots, plays them against each other in any order, and when a combination works, commits it to the timeline in one visible step. This is the design plan's principle "Sketch, then commit visibly": the sketch pad never plays over the timeline behind the user's back, and nothing in it changes the arrangement until the user says so.

The owner is asked to pick the shape of the sketch pad (a Scenes tab, a full second view, or none in 1.0). This spec writes up the recommended shape, a **Scenes** tab in the bottom panel; question 61 records the choice.

## The Scenes tab

Scenes is a tab in the bottom panel beside the step grid, piano roll, Pitch and mixer tabs, with the same Maximise button.

```
 Scenes   [Quantize: 1 bar v]   [Commit scene]  [Record to timeline]        Mode: Pattern | Song | Sketch
 -----------------------------------------------------------------------------------------------------------
            Drums          808            Keys           Hook Vox        Ad-libs
 Intro   >  [Beat 1    ]   [          ]   [Chords A  ]   [          ]   [          ]
 Verse   >  [Beat 2    ]   [808 Verse ]   [Chords A  ]   [          ]   [          ]
 Hook    >  [Beat 2    ]   [808 Hook  ]   [Chords B  ]   [Hook T3   ]   [Ad-lib 1  ]
 Bridge  >  [Beat 1 hat]   [          ]   [Pad       ]   [          ]   [          ]
            [ stop ]       [ stop ]       [ stop ]       [ stop ]       [ stop ]
```

- **Columns are the song's tracks**, in timeline order, with the same names and colours. Bus, Master and cue tracks have no column.
- **Rows are scenes.** A new song has four empty scenes named Intro, Verse, Hook and Bridge; scenes can be added, renamed (NameBox rules), reordered and deleted.
- **Slots** hold one clip each: a pattern clip on an instrument track (the track owns its patterns, behavior study M2), an audio clip, or a vocal comp range. A slot plays as a loop of its own length.
- Fill a slot by dragging a pattern from the pattern picker, a clip from the timeline (copies it, never moves it), or a file from the sound browser (imported as Spec 2 describes, and warped to the song tempo as Spec 23 describes). Double-click an empty slot on an instrument track to make a new pattern for it.

## Sketch mode

Spec 6's Pattern / Song switch gains a third position, **Sketch**. The switch still never flips by itself (Spec 6).

| Mode | What plays |
| --- | --- |
| Pattern | The open pattern, looped (Spec 6) |
| Song | The timeline |
| Sketch | Whatever slots are launched in the Scenes tab, and nothing from the timeline |

So the timeline can never be "silently overridden": in Song mode the sketch pad is silent, and in Sketch mode the timeline is silent. The timeline shows a thin "Sketch" banner while in Sketch mode so the user knows why the playhead isn't moving.

- Click a slot to launch it; it starts at the next **launch quantize** boundary (default 1 bar; choices None, 1/4, 1/2, 1, 2, 4 bars). Click a playing slot or the column's stop button to stop it at the next boundary.
- Click a scene's play arrow to launch every slot in that row at once; empty slots in that row stop their column.
- One slot per column plays at a time.
- Launching works from the computer keyboard: Up/Down picks a scene, Enter launches it, and the numbers 1 to 9 launch the slots of the selected scene's columns. Keys follow the two-layer keymap (behavior study T2) and only apply while the Scenes tab has the keys.
- Mixer, inserts, sends and automation-free parameters behave as in Song mode. Automation lanes do not play in Sketch mode.

## Committing to the timeline

Two ways, both visible and both one undo step (Spec 1):

1. **Commit scene.** Writes the selected scene's slots onto their tracks starting at the timeline playhead (or the start of the Ctrl-drag range), for the scene's length (its longest slot, rounded up to whole bars). Pattern clips go in as pattern clips that share the slot's pattern (so later edits show in both, as the linked pattern did in Spec 6) unless the Link toggle is off, in which case they are independent copies, matching the owner's 10 Dec rule that copies are independent by default. Existing clips under that range are replaced on those tracks only, the same as dropping a clip in Spec 9.
2. **Record to timeline.** Arms the timeline. Everything the user launches from then on is written onto the timeline at the bars it played, as the user plays it, until they stop. This is how a live jam becomes an arrangement. Takes recorded while in Sketch mode go to the slot's track as normal takes (Spec 8).

After a commit the timeline scrolls to show the new clips with a brief highlight, then the mode switch stays where it was.

## Recording into a slot

Arm a track and press record (Ctrl+Space) while a slot is selected in Sketch mode: a pattern track records MIDI into the slot's pattern (Spec 16's Pattern-mode overdub, one undo step per cycle); an audio or vocal track records a loop-length take into a new slot, one take per cycle (Spec 4's loop record), comped inside the slot like a timeline comp. The capture buffer (Spec 19) works here too.

## What is saved

The song gains a `scenes` array: each scene has an id, name, colour and an ordered list of `{ trackId, clip }` slots, where `clip` uses the same clip object the timeline uses (Spec 1), so nothing new is needed to play, save or migrate a slot. `formatVersion` goes up by one with a migration that adds the four empty scenes.

## Open questions

Numbers run on from Spec 21 (the Phase 2 list ended at 60).

- [ ] **61. Shape of the sketch pad.** Default: the Scenes tab in the bottom panel (owner asked on a decision card, 15 Dec 2026).
- [ ] **62. Third mode position.** Default: Pattern / Song / Sketch on one switch, never flipping by itself.
- [ ] **63. Launch quantize.** Default: 1 bar.
- [ ] **64. New songs' scenes.** Default: four empty scenes, Intro, Verse, Hook, Bridge.
- [ ] **65. Committed pattern clips.** Default: independent copies unless the Link toggle is on (owner's 10 Dec rule).
- [ ] **66. No follow actions.** Default: no automatic "play next scene after N bars" in 1.0; Record to timeline covers the use.
