# LKA Campus Spec 18: Automation Lanes

Status: draft for owner review, 11 Dec 2026. Phase 2 spec; no code until approved.

## Goal

Any knob or fader can change over the song: a vocal that rides up in the hook, a filter sweep into the drop, a reverb send on the last word. Automation is drawn with the mouse or recorded by moving a control, with the Pro Tools write modes the owner already knows. Spec 1 already lists the Automation lane object (first phase 2); this spec fills it in.

## What can be automated

| Parameter | Where it is |
| --- | --- |
| Fader, pan, mute | Every track's mixer strip (Spec 10) |
| Send levels, including cue sends | The strip's sends |
| Insert bypass | Each insert slot |
| Any built-in parameter | VStrip, Assembly, Honor Roll, VPitch, Talent Show's two (Spec 7), by their LoudKidCore ids |
| Any VST3 parameter the plug-in marks automatable | By the plug-in's parameter id (Spec 11) |

Clip gain (Spec 17) is not automation: it lives on the clip and moves with it.

## Showing lanes

- A track's automation lanes sit under its clip lanes (Spec 9's layout), folded by default. The track header gets an **"A"** button that shows or hides them.
- Each lane's header has a parameter picker (strip controls first, then each insert by name, then its parameters, with search) and the lane's write mode.
- **Show last touched.** Moving any control and then pressing Ctrl+Alt+A (or right-clicking it and picking "Show automation") opens a lane for it. A lane with data shows a small dot on the control it drives.
- Lanes with no points and no mode other than Read are hidden again when the track is folded.
- **Bus and Master tracks** gain a timeline row in Phase 2 (Spec 9 left them mixer-only), shown at the bottom of the timeline and folded, so the mix bus and master can hold automation.

## Drawing

| Gesture | Result |
| --- | --- |
| Click on the lane | Adds a point |
| Drag a point | Moves it, snapped in time (Spec 9 snap); Alt for no snap |
| Alt-click a point | Deletes it |
| Drag a line between two points up or down | Moves both points together |
| Alt-drag a line | Bends it into a curve |
| Select a range (upper half of the lane) then drag inside it | Moves the whole range up or down, adding points at the edges |
| Right-click a range | Clear, or draw a shape across it: ramp up, ramp down, hold, sine, square, at the snap value |

- A new lane starts flat at the parameter's current value.
- Points are beat-locked (Spec 1: ticks, 960 per quarter note), so automation follows tempo with the music.
- On/off parameters (mute, bypass) draw as steps, never as slopes.

## Writing modes

Pro Tools' modes, per lane, picked in the lane header or in the track's mixer strip.

| Mode | While playing | When the control is let go |
| --- | --- | --- |
| Off | Automation is ignored; the control stays where it is | - |
| Read (default) | The control follows the lane. Grabbing it moves it only while held | Snaps back to the lane |
| Touch | Writes while the control is held | Glides back to the lane over 250 ms |
| Latch | Writes from the first touch until playback stops | Keeps writing its last value until stop |
| Write | Writes the control's value the whole time the transport runs, touched or not | - |

- **After a pass** in Write mode, the lane drops to Latch so the next playback does not wipe it (Pro Tools offers the same switch as a preference).
- **Every write pass is one undo step** per lane (Spec 1's gesture merge).
- **Suspend.** An "Automation" switch in the transport bar turns all automation playback off for the song (Pro Tools' "Suspend"), without changing any lane.
- **Thinning.** A written pass is thinned to the fewest points within 0.5 dB (or 1 % of range) of what was played.

## Automation follows edits

The Edit menu has "Automation follows edits", on by default: moving, copying, duplicating, deleting, Insert time or Delete time on clips (Spec 9) does the same to the automation under them on that track. Turned off, automation stays put while clips move.

## In the engine

- Each graph snapshot (Spec 3) carries every lane as a read-only array of points, so the audio thread reads it without locks; an edit swaps in a new snapshot as any model change does.
- Built-in parameters are updated every 32 samples, smoothed in between, so a fader ride never zips.
- VST3 parameters get their changes with sample offsets in the block, as VST3 allows.
- A parameter moved by automation does not mark the song unsaved and does not add undo steps.

## What is saved

Each track gains an `automation` array: one entry per lane with the parameter id, the insert id when it belongs to an insert, the mode, and points as `[tick, value]` pairs with an optional curve amount (Spec 2's whole-number positions; values rounded as Spec 2 rounds levels). The "Automation follows edits" switch and the Suspend switch are saved with the song.

## Open questions

Numbers run on from Spec 17.

- [ ] **32. Pro Tools write modes.** Default: Off, Read, Touch, Latch, Write, with Read on every new lane, and Write dropping to Latch after a pass.
- [ ] **33. Touch glide back.** Default: 250 ms.
- [ ] **34. Show lanes.** Default: the "A" button on the track header; Ctrl+Alt+A shows the last touched control's lane.
- [ ] **35. Automation follows edits.** Default: on.
- [ ] **36. Bus and Master rows.** Default: shown at the bottom of the timeline, folded, so they can hold automation.
- [ ] **37. Thinning.** Default: within 0.5 dB, or 1 % of the parameter's range.
- [ ] **38. No automation inside patterns.** Default: automation lives on tracks only in Phase 2, not per pattern.
