# LKA Campus Spec 24: Vocal Timing in the Pitch Editor

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

Fix a late word or a rushed syllable in the same place the pitch gets fixed, without a second editor. Spec 14 tunes pitch only and says timing edits wait for Phase 3's stretching; Spec 23 brings the stretcher. This spec adds timing to the Pitch tab, still on the take (Spec 14's rule: fixes follow the take), and still never destroying audio.

## Gestures added to the Pitch tab

The Pitch tab gets a **Time** toggle beside Select and Split (key: **G**, while the Pitch tab has the keys). In Time mode, notes move sideways instead of up and down. Every gesture is one undo step.

| Gesture | Result |
| --- | --- |
| Drag a note left or right | Moves it in time. The notes either side stretch to fill the gap, so nothing is cut or overlapped. Snaps to the song grid (Spec 9 snap); Alt for no snap |
| Drag a note's left or right edge | Stretches or squeezes that note; its neighbour gives or takes the time |
| Q with notes selected | Quantizes their starts to the snap value at the toolbar's **Strength** (default 50 %) |
| Ctrl+Q | Quantizes to a guide track (below) |
| Delete in Time mode | Resets the selected notes' timing only; pitch edits stay |

Pitch and timing edits stack: a note can be moved in time and tuned, in any order, and each has its own reset.

## Limits that keep it sounding natural

- A note can stretch from 50 % to 200 % of its sung length; beyond that the handle stops and the readout turns amber.
- Breaths and silences between phrases are **anchors**: they absorb timing changes first, so phrases do not drag each other.
- Consonant bursts that VPitch's analysis already finds (Spec 14 "bursts") are never stretched, only moved, so S and T sounds keep their bite.
- The stretcher runs in Spec 23's Voice mode, formant-preserving.

## Align to a guide

**Align** lines a double or a harmony up with the lead. Select the clip to fix, pick a guide track or clip in the toolbar, and press Ctrl+Q: Campus matches each note's start (and optionally end) to the nearest note in the guide within 120 ms, at the Strength amount. This is the "tighten the doubles" job vocal producers do by hand today.

## How it plays

Timing edits become a time map on the take: a list of `[sourceSample, takeSample]` pairs. The clip player reads the take through the time map and the stretcher, then through the pitch shifter (Spec 14), with read-ahead, so it adds no latency. Takes with no timing edits skip the stretcher and play bit-exact, as now. Comp segments (Spec 8) use the take's edited timeline, so swiping between takes still lines up.

## What is saved

The take's pitch-edit object (Spec 14, format 4) gains a `timeMap` array and a `timeAnchors` list. `formatVersion` goes up by one; takes with no timing edits save nothing new.

## Open questions

- [ ] **73. Timing lives on the take.** Default: yes, like pitch edits; comps follow.
- [ ] **74. Time mode key.** Default: G, only while the Pitch tab has the keys.
- [ ] **75. Stretch limit.** Default: 50 % to 200 % of the sung length.
- [ ] **76. Quantize strength.** Default: 50 %.
- [ ] **77. Align window.** Default: notes within 120 ms of a guide note snap to it.
