# LKA Campus Spec 9: Arrangement and the Smart Cursor

Status: draft for owner review, 10 Dec 2026. Phase 1 spec; no code until approved.

## Goal

The timeline is where a beat becomes a song, and editing it needs no tool switching. The cursor changes by where it points on a clip: trim at the edges, fade at the top corners, select in the upper half, move in the lower half. This spec covers the timeline layout, the smart cursor, the edit commands and snap. Takes and comping have their own gestures in Spec 8.

## Timeline layout

The timeline is the centre of the one window (design plan, main surfaces): a ruler and transport position on top, track headers on the left, lanes on the right.

| Part | What it shows |
| --- | --- |
| Ruler | Bars and beats; loop range (top half of the ruler) and punch markers (bottom half); markers by name |
| Track header | Name, colour, arm, mute, solo, monitor, input picker (arm, monitor and input together, per the design plan's interaction rules), instrument or insert summary |
| Lanes | Clips, and for vocal tracks the comp and take lanes (Spec 8). Automation lanes arrive in Phase 2 |
| Playhead | Follows playback; clicking the ruler moves it |
| Sound browser | A panel on the left edge, open at launch (owner, 11 Dec 2026), foldable with its edge button. Phase 1 lists the starter kit, this song's audio files and the plug-ins; drag from it onto the grid or the timeline. Search by tag and sound-alike come with the full browser in Phase 2 |

- **Track types** (Spec 1): Audio, Vocal, Instrument, Bus, Master. Bus and Master tracks have no lanes at Phase 1 and show in the mixer only.
- **Adding tracks.** The "+" under the last track offers Instrument (Talent Show or a VST3 instrument), Audio, Vocal (same as "Add vocal booth", Spec 8) and Bus.
- **Zoom.** Ctrl + scroll zooms around the mouse; scroll moves up and down; Shift + scroll moves left and right. A "zoom to song" key (Z) fits everything.
- **Markers.** M drops a marker at the playhead, named "Verse", "Hook" and so on from a short list or typed.

## The smart cursor

One cursor does the common edits. Its shape always shows what a drag will do before the user presses, and the part of the clip it will change is highlighted.

```
          fade-in corner                 fade-out corner
            v                                  v
           +--+--------------------------+--+
   trim -> |  |   upper half: SELECT     |  | <- trim
   left    |  |   (range, I-beam)        |  |    right
           |  +--------------------------+  |
           |      lower half: MOVE (hand)   |
           +--------------------------------+
```

| Where the mouse is | Cursor | Drag does | Notes |
| --- | --- | --- | --- |
| Left or right edge (within 6 px) | Trim | Moves that edge; the audio or pattern inside stays put | Audio can be revealed up to the file's ends, including recorded handles (Spec 4) |
| Top corner (within 10 px) | Fade | Sets a fade-in or fade-out length | Fade curve picked by right-clicking the fade |
| Upper half | I-beam | Selects a time range across one or more tracks | The range is what selection record, split, delete and loop use |
| Lower half | Hand | Moves the clip | Ctrl-drag copies; the pattern link toggle decides what a pattern copy points at (Spec 1) |
| Empty lane | I-beam | Selects a time range | Double-click on an Instrument lane makes an empty pattern clip |
| Take lane (vocal) | Swipe | Swipes that range into the comp | Spec 8 |

- **Small clips.** When a clip is narrower than 40 px on screen, the edge and corner zones shrink so the move zone stays usable; zooming in brings them back.
- **Double-click** a pattern clip to open it in the grid (Spec 6); double-click an audio clip to select the whole clip.
- **Modifiers.** Alt while dragging turns snap off for that drag. Shift adds to the selection. Ctrl-drag copies.

## Edit commands

Every command below is one undo step (Spec 1) and works on the selected clips or the selected range.

| Command | Key | Result |
| --- | --- | --- |
| Split | S | Cuts clips at the playhead, or at both ends of a range |
| Delete | Delete | Removes clips, or the selected range from clips. Never ripples |
| Duplicate | Ctrl+D | Copies the selection to right after itself (pattern copies follow the link toggle) |
| Copy, cut, paste | Ctrl+C, Ctrl+X, Ctrl+V | Pastes at the playhead on the selected track |
| Loop selection | L | Sets the loop range to the selection and turns loop on |
| Mute clip | Shift+M | Mutes clips without deleting them; muted clips are greyed |
| Insert time | Ctrl+Shift+I | Pushes everything after the playhead later by the selected length (the only ripple edit, and only when asked for) |
| Delete time | Ctrl+Shift+Delete | Removes the selected range from every track and closes the gap (asked for, never a mode) |

- **Overlaps.** When an audio clip is moved over another on the same lane, the clip on top plays and the one underneath is trimmed back where they meet. Undo restores both.
- **No automatic edge fades.** A clip plays exactly as cut; a fade happens only when the user draws one with the fade corners (owner, 10 Dec 2026). Comp boundaries inside a vocal still get their crossfades (Spec 8).
- **Vocal tracks** follow the same commands on the comp lane: splitting the comp makes a segment boundary, and deleting a range makes it silent. The take files are never touched (Spec 2).

## Snap

Snap is one toggle in the transport bar, on by default. When on, moves, trims, splits and selections land on the grid, and the grid follows zoom: bars when zoomed out, down to 1/16 notes when zoomed in. Beat-locked clips snap in beats; time-locked clips snap by their start in the same beat grid, then keep their exact sample position (Spec 1).

## Open questions

Each has a default the build uses unless the owner changes it.

- [ ] **Smart cursor zones.** Default: trim at the edges (6 px), fades at the top corners (10 px), select in the upper half, move in the lower half.
- [ ] **Copy modifier.** Default: Ctrl-drag copies (the Windows convention); Alt-drag turns snap off.
- [ ] **Overlapping audio clips.** Default: the clip on top plays and trims the one underneath, no automatic crossfade.
- [x] **Edge fades.** None added automatically (owner, 10 Dec 2026).
- [ ] **Snap on by default.** Default: yes, with the grid following zoom.
- [ ] **Ripple edits.** Default: only Insert time and Delete time ripple, and only when used. No ripple mode.
