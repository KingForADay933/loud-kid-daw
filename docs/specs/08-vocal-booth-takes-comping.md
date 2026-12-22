# LKA Campus Spec 8: Vocal Booth, Take Lanes and Comping

Status: draft for owner review, 10 Dec 2026. Phase 1 spec; no code until approved.

## Goal

A singer goes from "I want to record" to a finished comp without touching routing. One button sets up the booth; every pass lands in its own lane under the track; the user rates takes and swipes the best parts into a comp. This spec is the user side of Spec 4 (the recording engine) and Spec 1 (takes and comps); it changes nothing in either.

## "Add vocal booth"

"Add vocal booth" is a button in the transport bar and in the track menu. It opens one small panel, and pressing **Create** makes everything in one undo step (Spec 1).

| Field | Choices | Default |
| --- | --- | --- |
| Mic input | The interface's inputs, mono or a stereo pair | Input 1, mono |
| Headphones | Shown only when the interface has a second output pair: which pair feeds the singer | The second pair |
| Direct monitor | "My interface's direct monitor is on" tick box | Unticked |
| VStrip preset | VStrip presets, plus "Off" (owner chose this label, 11 Dec 2026) | VStrip's default chain |
| Buffer size | The driver's buffer sizes (64, 128, 256...). Changes the audio device setting for the whole app, not only this track (owner: lives in the panel, 11 Dec 2026) | The current setting |
| Track name | Text | "Vocal 1", then "Vocal 2"... |
| Arm now | Tick box | Ticked |

What **Create** makes:

1. A Vocal track with its take lanes and comp lane (Spec 1), named and coloured.
2. VStrip on the first insert, on the chosen preset (Spec 10). With the VPitch box ticked (Spec 14), VPitch takes the first insert and VStrip the second.
3. The mic input picked, the track armed, monitor set to Auto (Spec 4).
4. **On interfaces with a second output pair:** a cue bus feeding that pair, and a pre-fader cue send to it from every track (and from every track added later). The cue bus is an FX bus (Spec 10) whose sends default to pre-fader, so it works like any other FX bus, so the singer hears the whole beat and the engineer can ride faders freely (Spec 4).
5. **On 2-output interfaces** such as the owner's Scarlett 2i2 4th Gen: no cue bus or cue send. The headphone jack plays the main outputs, so a cue mix would land in the same place. The panel says "Headphones play the main mix on this interface" instead of offering the field.
6. **If direct monitor is ticked:** monitor is set to Off instead of Auto, so the singer does not hear their voice twice (once from the interface, once late from Campus). The panel explains this in one line.

**Second booth.** Pressing the button again with a booth already set up offers "Add another vocal track on this booth" (for doubles and ad-libs). It reuses the input, headphones and chain, and names the track "Vocal 2". It does not make a second cue bus.

**Latency readout.** The panel shows the round-trip latency the singer will hear (driver in and out plus the monitor path, Spec 3). It updates as Buffer size changes. Above 12 ms it suggests a smaller buffer, pointing at the Buffer size field.

## Recording controls

The transport bar holds everything a vocal session uses, in one row: record, play, stop, loop, pre-roll and post-roll lengths, punch markers on/off, metronome, and the latency readout.

- **Selection record** (Spec 4's default): select a range on the timeline and press record. Pre-roll and post-roll come from the transport bar (2 bars and 1 bar, confirmed by the owner); Ctrl+K turns them on and off. With nothing selected, pre-roll plays before the playhead and the take starts at the playhead. The selection stays after the pass, so pressing Ctrl+Space again re-records the same range as a new take (owner adopted, 11 Dec 2026, behavior study R3).
- **Punch markers** are a pair of flags in the ruler. Turning punch on uses them instead of a selection; dragging either flag moves it.
- **Loop record**: turn loop on over a range, press record; each cycle becomes a take (Spec 4). Alt+L turns loop record on and off, as in Pro Tools.
- **Record on the fly, with punches** (Pro Tools' QuickPunch without a mode; owner adopted, 11 Dec 2026, behavior study R2): press Ctrl+Space during playback with nothing selected to punch in, press it again to punch out while the beat keeps playing, and repeat for each fix. Space stops. Each punched range is a take on the pass's lane and wins that range of the comp; the pass file runs from playback start, so dragging a take's edge reveals what was sung before the punch (Spec 4).
- **Shortcuts** follow the layout the owner already uses in Pro Tools: Ctrl+Space, F12 or 3 on the number pad start recording (and, during playback, punch in and out), Space plays and stops, and Ctrl+Period during a pass stops it and discards that pass (it is kept as an unused take, never deleted, and the discard is undoable).
- **Nothing armed.** If no track is armed, Ctrl+Space arms the selected Vocal or Audio track and records on it. If there is no such track, it opens "Add vocal booth" instead of doing nothing (owner adopted, 11 Dec 2026, behavior study R1).

### Metronome

Recording needs a click, so Phase 1 ships one. It plays a built-in click (our own synthesised sound, accent on beat one) to the main outputs and, when there is one, the cue bus. It is one on/off switch in the transport bar (also 7 on the number pad): when it is on, it plays whenever the transport runs, in playback and in recording alike (owner, 10 Dec 2026).

| Setting | Choices | Default |
| --- | --- | --- |
| Metronome | On / Off | Off |
| Count-in | None / 1 bar / 2 bars (used when pre-roll is 0) | None |
| Level | -24 to +6 dB | -6 dB |

The click is never recorded and never exported.

## Take lanes

A vocal track shows its comp lane on top and one lane per take under it, open by default, so takes are never hidden in a mode. A small arrow on the track header folds the take lanes away.

```
 Vocal 1  [R][M][S][Mon: Auto] [In 1 v]           | bar 9          bar 13         bar 17
   Comp   ----------------------------------------| [T3      ][T1        ][T3     ]
   T3  ***..  [Listen]                             | [========================]
   T2  **...  [Listen]                             | [========================]
   T1  ****.  [Listen]                             | [========================]
   Show: [All v]
```

| Lane control | What it does |
| --- | --- |
| Take name | "T3" by default; double-click to rename |
| Rating | 1 to 5 stars in the lane header on the left (owner, 11 Dec 2026); click a star, or press 1 to 5 while the take is selected. Click the same star again to clear |
| Listen | Plays this take instead of the comp until clicked again, so a user can hear a whole pass |
| Right-click | Rename, colour, delete take (undoable; its ranges in the comp become silence, Spec 1), reveal the file |

- **Lane sizes** (owner, 21 Dec 2026). Drag a lane's bottom edge in the header to resize it; Ctrl+drag resizes all of the track's lanes. Right-click a lane > Lane size picks a preset (Spec 9). The padlock on the track header locks all of its lanes, and takes recorded later, to one preset; unlocking brings each lane's own size back. Sizes are kept in the song folder (`Cache/view-sizes.json`), are not undo steps and never mark the song unsaved.
- **Newest take on top.** Each new pass adds a lane directly under the comp lane.
- **Colour.** Each take gets the next colour from the Loud Kid Sunset accents, in the order yellow, pink, violet, tangerine (owner kept these defaults, 11 Dec 2026). Any lane's colour can be changed by clicking its colour swatch in the lane header or from the right-click menu, and comp segments show the colour of the take they play. Matching colours across tracks recorded together is Phase 2 (Spec 1 already stores the pass id).
- **Ratings filter.** "Show" at the bottom of the lanes picks All, 3 and up, 4 and up, or 5 only. It hides lanes from view; it never changes the comp or deletes anything (Spec 1).

## Swipe comping

Building a comp is dragging across the lanes. Every swipe is one undo step.

| Gesture | Result |
| --- | --- |
| Drag across a take lane | That range of the comp now plays this take |
| Click a take lane | The comp segment under the click switches to this take, keeping its edges |
| Up / Down arrow | The comp segment under the playhead (or the selected segment) moves to the take above or below, for quick auditioning |
| Drag a boundary on the comp lane | Moves the cut point between two segments |
| Alt-drag across the comp lane | Makes that range silent |

- **Crossfades.** Every boundary between comp segments gets an equal-power crossfade, 10 ms by default. Hovering a boundary shows the same three handles as any fade (length, curve, crossover; Spec 9), and the length goes up to 1 second (owner, 11 Dec 2026, behavior study X2).
- **Snap.** Swipes follow the one snap toggle (design plan interaction rules). With snap off, boundaries land exactly where the mouse lets go, and the crossfade prevents clicks.
- **New pass wins its range** (Spec 1, confirmed by the owner): a finished pass replaces the comp over its recorded range and leaves the rest alone. Loop record's last full cycle wins (Spec 4, confirmed).
- **Take lanes hold clips** (owner, 12 Dec 2026; session format 3). A take lane holds ordinary audio clips, so recorded vocals have the same freedom as any clip: move, trim, split, fade, mute, copy, delete, and drag to another take lane or another track. The comp says which take lane plays over each range of time, and plays whatever clips that lane has there.
  - A take clip's **name bar** moves it (Shift-drag copies). Its edges trim and its top corners fade, in every tool. Dragging across the **body** of a clip (Draw, Paint or Smart tool) still swipes the comp, and a click still swaps the segment under it. The other tools (Slice, Slip, Mute, Erase, Select, Playback) act on take clips as on any clip.
  - **What you heard stays heard.** Moving clips along a take lane or between a track's take lanes carries the parts the comp was playing with them. A clip that arrives on a take lane from anywhere else (another track, a paste, a duplicate, a drop) wins its range in the comp, like a new pass. Trimming a heard edge outwards plays the newly shown audio.
  - Audio dropped, pasted or placed on a Vocal track's own row goes on a new take lane. Clips on take lanes are always time-locked. A vocal clip dragged to an Audio track becomes a normal clip there and leaves the comp.
  - Insert time and delete time move the comp along with the clips; deleting a range silences the comp there; duplicating a range copies the comp that played it.

## Open questions

Each has a default the build uses unless the owner changes it.

- [ ] **Cue mix on 2-output interfaces.** Default: skip the cue bus and cue send when the interface has only one output pair, as on the Scarlett 2i2. (Carried over from Spec 4; still to confirm on the unit.)
- [ ] **Direct monitor tick box.** Default: unticked; when ticked, monitor is set to Off so the singer does not hear themselves twice.
- [ ] **Latency warning threshold.** Default: suggest a smaller buffer when round-trip latency is above 12 ms.
- [x] **Metronome.** One on/off switch; when on it plays during playback and recording alike (owner, 10 Dec 2026). Still a guess: it starts Off in a new song, at -6 dB, with no count-in.
- [ ] **Comp crossfade.** Default: 10 ms equal-power at every boundary, with Spec 9's fade handles, adjustable up to 1 second.
- [ ] **Newest take lane on top.** Default: yes, directly under the comp lane.
- [x] **Recording shortcuts.** Ctrl+Space records and, during playback, punches in and out; F12 and number-pad 3 also record; Ctrl+K toggles pre- and post-roll; Alt+L toggles loop record; Ctrl+Space with nothing armed arms the selected track or opens "Add vocal booth" (owner, 10 and 11 Dec 2026). Still a guess: Ctrl+Period discards the pass being recorded, keeping it as an unused take.
