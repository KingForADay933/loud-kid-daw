# LKA Campus Spec 17: Clip Gain and Clip FX

Status: draft for owner review, 11 Dec 2026. Phase 2 spec; no code until approved.

## Goal

A loud word gets turned down, and one ad-lib gets a telephone filter, without new tracks or automation. Clip gain is the Pro Tools-style gain line the owner already works with; clip FX are a short insert chain on one clip or one stretch of a comp. Spec 1 already gives every clip a `gain`; this spec gives it a line and a chain.

## One rule: fixes follow the take, effects follow the timeline

On a Vocal track there are two places an edit can live (Spec 1): the take, or the comp lane's time range. Campus picks by what the edit is for.

| Edit | Lives on | Why | When a different take is swiped in |
| --- | --- | --- | --- |
| Pitch edits (Spec 14) | The take | It fixes that recording | The new take plays with its own edits |
| Clip gain | The take | A loud word is loud in that take only | The new take plays with its own gain line |
| Clip FX | The comp lane's range | A reverb throw on bar 12 is about bar 12, whichever take sings it | The FX stay and process the new take |

On Audio tracks there is no comp, so all three live on the clip.

## Clip gain

```
   +----------------------------------------------+
   | -2.0 dB                                      |   <- clip gain readout, top left
   |  ______        ___                           |
   | /      \______/   \__________                |   <- gain line with points
   |   waveform redrawn with the gain applied     |
   +----------------------------------------------+
```

- **The readout** in the clip's top-left corner shows the clip's overall gain; dragging it up or down changes it, double-click resets to 0 dB.
- **The gain line** shows across the clip when "Clip gain line" is on in the View menu (Ctrl+Shift+Minus). With it on, the upper half of a clip edits the line in the Draw and Smart tools (Spec 9) instead of their usual action: click adds a point, drag moves points, Alt-click deletes one, and the curve dot in the middle of each segment bends it, as on fades and automation (owner, 11 Dec 2026, behavior study A2). Selecting a range and dragging inside it moves that whole range up or down (the Pro Tools gesture), adding points at its edges.
- **Keys.** Ctrl+Shift+Up / Down nudges the selected clips, or the selected range, by 1 dB. Pro Tools on Windows uses Start+Shift+Up / Down for this; Campus accepts both, so the owner's habit works.
- **Range.** -144 dB (silent) to +36 dB, points rounded to 0.1 dB.
- **Waveforms** redraw with the gain applied, so a levelled vocal looks level.
- **Where it acts.** Before clip FX and before the track's inserts, so VStrip (Spec 10) sees the levelled vocal. Pitch edits run first (Spec 14), so the order is: take, pitch, gain, clip FX, track inserts.
- **On a Vocal track** the line is drawn on the comp lane and on each take lane; editing it on the comp lane edits the take under that segment.
- **"Clear clip gain"** in the right-click menu resets the selected clips or range to 0 dB, one undo step.

Normalising and "match loudness between clips" are not in Phase 2.

## Clip FX

- **Where.** Right-click an audio clip, or a range of a comp lane, and pick "Clip FX...". A small strip opens with **4 insert slots**, the same picker as a track insert (Spec 11): built-ins first, then VST3 effects. A clip with FX shows a small "FX" badge; on a comp lane the range shows as a bar along the lane's top edge.
- **Order.** Clip gain, then slot 1 to 4, then the track's inserts.
- **Tails.** A clip's reverb or delay keeps ringing after the clip ends, for up to 5 seconds or until it falls below -90 dB, mixed into the track before its inserts. The clip strip has a "Cut tail at clip end" switch, off by default.
- **Latency.** The clip player reads the file ahead by the chain's reported latency, so clip FX never shift the clip and add nothing to the track's delay compensation (Spec 3). A plug-in that changes its latency while playing is re-read from the next block, with a 10 ms fade.
- **CPU.** Clip FX run only while their clip, or its tail, plays. Instances stay loaded so starting playback never waits.
- **Moving.** On Audio tracks, clip FX move, copy and split with the clip (a split gives both halves a copy). On the comp lane they move with the range when the comp is moved (Spec 8: the whole vocal moves together).
- **Pattern clips** have no clip FX in Phase 2; their sound is the track's instrument and inserts.

## What is saved

Each take (Vocal) or clip (Audio) gains an optional `gainLine`: points as `[sample offset, dB]` pairs on top of the existing `gain`. Each audio clip, or comp lane, gains an optional `clipFx` array of insert slots, saved exactly as track inserts are (Spec 2: readable params for built-ins, side files in `Plugins/` for VST3). For a comp lane each entry also has a `start` and `length` in samples. `formatVersion` goes up by one.

## Open questions

Numbers run on from Spec 16.

- [ ] **26. Gain follows the take.** Default: on Vocal tracks, clip gain belongs to the take; clip FX belong to the comp lane's range.
- [ ] **27. Clip gain keys.** Default: Ctrl+Shift+Up / Down nudges 1 dB, and Start+Shift+Up / Down (Pro Tools on Windows) does the same. Ctrl+Shift+Minus shows the gain line. To check against the owner's own Pro Tools layout.
- [ ] **28. Gain line edits in the upper half.** Default: with the line shown, the upper half of a clip edits the line instead of selecting.
- [ ] **29. Clip FX slots.** Default: 4 per clip or comp range.
- [ ] **30. Clip FX tails.** Default: ring up to 5 s past the clip end; "Cut tail" off.
- [ ] **31. No clip FX on pattern clips.** Default: Phase 2 offers clip FX on audio clips and vocal comp ranges only.

## As built (PR for Spec 17, 14 Dec 2026)

- **Save format 5.** A clip's line is `gainLine`: `[file sample, dB]` or `[file sample, dB, curve]` points, one per line in the file. Positions are samples of the clip's audio file (like Spec 14's pitch edits), so the line follows the audio through trims, splits, copies and take lanes. Audio clips save clip FX as `clipFx` (insert objects, exactly as track inserts) and `cutTail` (only when on). A Vocal track saves comp FX ranges as `clipFx`: `{ id, start, length, cutTail, inserts }` in samples. Migration 4 -> 5 changes nothing. Fixture `model/tests/fixtures/format-v5`.
- **Model.** `GainLine.h` (points, curve shape, range raise). Every insert command (`setInsert`, `removeInsert`, `moveInsert`, bypass, params, VST3) takes an owner id: a track, an audio clip on an Audio track, or a comp FX range. New: `setClipGainLine`, `clearClipGain`, `setCutTail`, `addFxRange`, `setFxRangeBounds`, `removeFxRange`, `removeClipFx`. Comp FX ranges move when the whole vocal is moved, and with Insert / Delete time. A copied VST3 insert now gets its own state file.
- **Engine.** The disk reader applies the gain line per sample after pitch (`Region::gainLine`). Each clip FX owner becomes a chain: its own stream, read ahead by the chain's latency (no delay compensation), its inserts, mixed into the track before the track's inserts. Comp ranges cut regions with a play window, so fades and crossfades sound the same. Chains run only while their clip or tail plays; tails stop 5 s after the end, after 50 ms below -90 dB, or at the clip end with Cut tail. Export goes through the same graph.
- **Timeline.** View > Clip gain line (Ctrl+Shift+Minus). With it on, Draw and Smart edit the line in a clip's upper half (comp lane: the take clip playing there). The first point on a clip with no line puts 0 dB points at both ends, so only that stretch moves. Readout top-left of the body: drag (Shift = fine), double-click = 0 dB; it shows when the line is on or the gain is not 0 dB. Waveforms are drawn with gain and line applied. Ctrl+Shift+Up / Down: selected clips' gain by 1 dB, or with a range, the line inside it (10 ms ramps).
- **Clip FX.** Clip menu "Clip FX..." (Audio tracks) and the comp lane's right-click menu ("Clip FX on this comp segment / the selected range", "Remove these clip FX", "Clear clip gain..."). The strip: 4 slots with the mixer's picker (no Duck: it needs a strip's sidechain), the dot bypasses, "Cut tail at clip end", "Remove all clip FX". FX badge on clips; a light bar with an "FX" tag along the comp lane's top edge (click it to open the strip). A comp range opened and closed with nothing in it is taken back.
- **Not done.** Start+Shift+Up / Down (Windows keeps it). The 10 ms fade when a plug-in changes latency mid-play (the graph rebuilds as for track inserts). Dragging a comp FX range's edges (Delete and re-make it). Range gain on a Vocal track changes every take clip in the range, not only the one the comp plays.
