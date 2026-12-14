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
| Drag the curve dot in the middle of a segment up or down | Bends it into a curve. The same dot as on fades (Spec 9) and the clip gain line (Spec 17); owner adopted, 11 Dec 2026, behavior study A2 |
| Alt-drag with the Draw tool (Spec 9) | Draws freehand, one point per snap step |
| Select a range (upper half of the lane) then drag inside it | Moves the whole range up or down, adding points at the edges |
| Right-click a range | Clear, make an automation clip, set Repeat as LFO, or draw a shape across it: ramp up, ramp down, hold, stairs, pulse, sine, square, at the snap value |
| Right-click a segment | Its shape: Linear, Smooth, Hold, Stairs, Pulse, Sine |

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

## Automation clips

A move made once can be reused, as with FL Studio's automation clips (owner adopted, 11 Dec 2026, behavior study A1).

- **Making one.** Select a range on a lane and pick "Make clip" from its right-click menu. The points in the range become an automation clip: a coloured block in the lane with the shape drawn inside it.
- **Using it.** Clips move with the timeline tools (Spec 9), copy with Ctrl+D or Shift-drag, and follow the pattern link toggle (Spec 1): copies are independent by default and share one shape when the toggle is on, with the link mark. "Make unique" splits a linked copy off.
- **Where clips and points meet.** Inside a clip, the clip's shape drives the parameter. Outside clips, the lane's points do, exactly as above.
- **Writing never goes into a clip.** Touch, Latch and Write passes write lane points; over a clip they write nothing and the clip's edge flashes. So a vocal ride and a reusable sweep never fight.
- **Repeat as LFO.** A clip or range can be set to repeat as an LFO: rate in note values (1/1 to 1/32, triplets and dotted), shape (sine, triangle, square, saw, random steps), depth and phase. The drawn shape stays underneath and returns when LFO is turned off.

## Keep last move

While playing in Read, Campus remembers the last move made on each control even though nothing is written. If it sounded right, **Keep last move** (right-click the control, or Ctrl+Alt+K) writes that move into the lane as one undo step (owner adopted Ableton Live 13's Capture Automation idea, 11 Dec 2026, behavior study A3). Only the latest move per control is kept, and it is forgotten when the song closes. It is the automation side of Spec 19's capture buffer.

## Automation follows edits

The Edit menu has "Automation follows edits", on by default: moving, copying, duplicating, deleting, Insert time or Delete time on clips (Spec 9) does the same to the automation under them on that track. Turned off, automation stays put while clips move.

## In the engine

- Each graph snapshot (Spec 3) carries every lane as a read-only array of points, so the audio thread reads it without locks; an edit swaps in a new snapshot as any model change does.
- Built-in parameters are updated every 32 samples, smoothed in between, so a fader ride never zips.
- VST3 parameters get their changes with sample offsets in the block, as VST3 allows.
- A parameter moved by automation does not mark the song unsaved and does not add undo steps.

## What is saved

Each track gains an `automation` array: one entry per lane with the parameter id, the insert id when it belongs to an insert, the mode, and points as `[tick, value]` pairs with an optional curve amount (Spec 2's whole-number positions; values rounded as Spec 2 rounds levels). Each lane also has a `clips` array: start and length in ticks, the shape's points, LFO settings when on, and a `link` id shared by linked copies. The "Automation follows edits" switch and the Suspend switch are saved with the song.

## Open questions

Numbers run on from Spec 17.

- [ ] **32. Pro Tools write modes.** Default: Off, Read, Touch, Latch, Write, with Read on every new lane, and Write dropping to Latch after a pass.
- [ ] **33. Touch glide back.** Default: 250 ms.
- [ ] **34. Show lanes.** Default: the "A" button on the track header; Ctrl+Alt+A shows the last touched control's lane.
- [ ] **35. Automation follows edits.** Default: on.
- [ ] **36. Bus and Master rows.** Default: shown at the bottom of the timeline, folded, so they can hold automation.
- [ ] **37. Thinning.** Default: within 0.5 dB, or 1 % of the parameter's range.
- [ ] **38. No automation inside patterns.** Default: automation lives on tracks only in Phase 2, not per pattern.
- [x] **Automation clips, curve dot, shapes and LFO, Keep last move.** Adopted from the behavior study (owner, 11 Dec 2026).
- [ ] **Keep last move key.** Default: Ctrl+Alt+K. To check it is free in the owner's Pro Tools layout.

## As built (PR for Spec 18, 14 Dec 2026)

- **Format 6** (5 -> 6 is a no-op): each track has `automation` (lanes: `param`, `insert`, `mode`, `points`, `clips`); clips have `start`, `length`, `link`, `points`, `lfo`. The song saves `automationFollowsEdits` and `automationSuspended`.
- **Model**: `model/src/Automation.*` (`campus::autom`) holds ranges, shapes, reading, editing, thinning and pass writing. A written pass steps in from the old line and back out to it, one tick each side. Editor commands are `addAutoLane` … `makeAutoClipUnique`. Removing an insert, an instrument or a send drops its lanes.
- **Engine**: lanes play only in Song mode and when not suspended. Built-in inserts and fader, pan and sends update every 32 samples. Mute and bypass switch at block start. VST3 parameters and Talent Show get one value per block. Overrides glide (Touch release).
- **App**:
  - `automation/AutomationWriter.*` handles Read, Touch, Latch and Write, plus Keep last move.
  - `timeline/AutomationEdits.*` makes automation follow edits.
  - `ui/LaneCanvasAuto.cpp` draws and edits lanes.
  - Track headers get the A button and lane headers. Bus and Master rows sit at the bottom.
  - The mixer strip has a mode chip and lane dots, and its controls write through the writer.
  - The top bar has an Auto (Suspend) chip.
- **Keys**: Ctrl+Alt+A (show the last touched control's lane) and Ctrl+Alt+K (Keep last move). The Edit menu has "Automation follows edits". Options has "Suspend automation".
- **Tests**:
  - Model `testAutomation`.
  - Engine `testAutomation`.
  - `app/tests/AutomationTests.cpp` covers the writing modes, undo, Keep last move, Suspend and follows edits.
  - Screenshot scenes 20 (lanes) and 21 (mixer).
- **Not done**:
  - The parameter picker is a menu with no search box.
  - Automation is not delay-compensated.
  - VST3 changes have no sample offsets inside a block, because JUCE's hosting gives none.
