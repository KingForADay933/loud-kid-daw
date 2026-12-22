# LKA Campus Spec 9: Arrangement, Timeline Tools and Navigation

Status: draft for owner review, 10 Dec 2026; revised 11 Dec 2026 after the owner's behavior study picks (T1 to T5, X1, X2, O1, O2, O4, O5). Phase 1 spec; no code until approved.

## Goal

The timeline is where a beat becomes a song, and it should feel as fast and smooth as FL Studio's playlist. Each FL tool is one letter away (Draw, Paint, Slice, Slip, Mute, Delete, Select, Playback), and the Pro Tools-style smart cursor is one more tool for users who want the mouse to decide by position. Navigation follows FL; Ctrl and Alt combinations and recording follow Pro Tools (owner, 11 Dec 2026). This spec covers the timeline layout, the tools, the edit commands, navigation, fades, snap and the keymap. Takes and comping have their own gestures in Spec 8.

## Timeline layout

The timeline is the centre of the one window (design plan, main surfaces): a toolbar and ruler on top, track headers on the left, lanes on the right, and a song overview strip along the bottom.

| Part | What it shows |
| --- | --- |
| Toolbar | The tool picker (below), snap value, follow mode |
| Ruler | Bars and beats; loop range (top half of the ruler) and punch markers (bottom half); numbered markers by name |
| Track header | Name, colour, arm, mute, solo, monitor, input picker (arm, monitor and input together, per the design plan's interaction rules), send knobs for FX buses (Spec 10), instrument or insert summary |
| Lanes | Clips, and for vocal tracks the comp and take lanes (Spec 8). Automation lanes arrive in Phase 2 |
| Playhead | Follows playback; clicking the ruler moves it |
| Overview strip | The horizontal scrollbar, drawn as a miniature of the whole song with every clip in its colour. Dragging its ends zooms; dragging its middle scrolls |
| Help strip | One line at the very bottom naming the control under the mouse, what it does, and its key ("Punch in or out. Ctrl+Space"). On by default; View menu turns it off (owner adopted Ableton's Info View idea, 11 Dec 2026, O4) |
| Sound browser | A panel on the left edge, open at launch (owner, 11 Dec 2026), foldable with its edge button. Phase 1 lists the starter kit, this song's audio files and the plug-ins; drag from it onto the grid or the timeline. Search by tag and sound-alike come with the full browser in Phase 2 |

- **Track types** (Spec 1): Audio, Vocal, Instrument, Bus, Group, Master. Bus and Master tracks have no lanes at Phase 1 and show in the mixer only.
- **Adding tracks.** The "+" under the last track offers Instrument (Talent Show or a VST3 instrument), Audio, Vocal (same as "Add vocal booth", Spec 8), Bus and FX bus (Spec 10).
- **Group tracks.** Select tracks and press Ctrl+G: they fold under a new Group track whose strip is their bus, routed to the mix bus, as one undo step (owner adopted Ableton's group tracks, 11 Dec 2026, S3). The group header's arrow folds and unfolds them. Ungroup is in its right-click menu. Pro Tools' Ctrl+G (a linked-fader group) is not in Phase 1; Ctrl+Shift+G is kept free for it.
- **Reordering.** Drag a track header up or down; a yellow line shows where it lands. Several selected tracks move together, and a group takes its tracks along. Dropping a track between a group's tracks puts it in the group (the line is indented); dragging it out takes it out. Buses reorder among themselves at the bottom; the mix bus and master stay put. The mixer shows the same order.
- **Track heights.** Drag the divider under a track; Ctrl+drag resizes every track. Right-click > Track size picks a preset: Mini (34 px), Small (52), Medium (70, the default), Large (120), Extra large (200) or Jumbo (300); with several tracks selected, all of them take it. Take lanes use the same list (Spec 8).

## Tools

The toolbar has nine tools, each with FL Studio's letter (owner adopted FL's tool modes, 11 Dec 2026, T4). **Draw is the default.** Holding a tool's letter switches to it only while held (hold C, cut, let go); tapping it switches for good.

| Tool | Key | Click or drag on a clip or lane |
| --- | --- | --- |
| Draw (default) | P | Click an empty spot to place the current clip or pattern (the last one placed, picked or opened); drag a clip to move it; right-click deletes; Shift-drag on empty space paints, as Paint does |
| Paint | B | Drag along a lane to lay copies of the current clip back to back; right-click and right-drag delete |
| Slice | C | Drag down across one or more tracks to cut every clip under the line; Shift+click cuts one clip at the mouse without dragging |
| Slip | S | Drag inside a clip to slide its audio or notes while its edges stay put |
| Mute | T | Click or drag across clips to mute or unmute them; muted clips are greyed |
| Delete | D | Click or drag across clips to delete them |
| Select | E | Drag a box to select clips; Shift adds or removes |
| Playback | Y | Click a clip to hear it from that point; let go to stop |
| Smart | W | The smart cursor below: trim, fade, select or move by where the mouse is (Pro Tools' Smart Tool) |

The same letters pick the same tools in the piano roll (Spec 13) where the tool makes sense there.

### Rules that hold in every tool

These rules keep recording and editing the same whatever tool is on, so no tool can trap a user.

- **Edges trim.** The left and right 6 px of a clip trim it in every tool. Audio can be revealed up to the file's ends, including recorded handles (Spec 4). Trimming a pattern clip's left edge starts it partway into the pattern (Spec 6).
- **Top corners fade** on audio clips in every tool, and a fade already drawn is grabbed by the square at the top of its line, wherever that is on the clip (see Fades).
- **Ctrl-drag selects a time range** in every tool, across one or more tracks. That range is what selection record (Ctrl+Space, Spec 8), split, delete and loop use.
- **Shift-drag a clip** copies it, in every tool (as in FL Studio).
- **Alt** turns snap off for the drag.
- **Vocal take lanes** always swipe into the comp (Spec 8), whatever the tool. On the comp lane, Slice cuts a segment boundary and Delete makes the range silent; take files are never touched (Spec 2).
- **Shift+right-click** opens a clip's menu (rename, colour, lock mode, fade shapes), since right-click deletes in Draw, Paint and Mute.
- **Double-click** a pattern clip to open it in the grid (Spec 6); double-click an audio clip to select the whole clip.

### The Smart tool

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

| Where the mouse is | Cursor | Drag does |
| --- | --- | --- |
| Left or right edge (within 6 px) | Trim | Moves that edge, as in every tool |
| Top corner (within 10 px) | Fade | Sets a fade length, as in every tool |
| Upper half | I-beam | Selects a time range across one or more tracks |
| Lower half | Hand | Moves the clip |
| Empty lane | I-beam | Selects a time range |
| Take lane (vocal) | Swipe | Swipes that range into the comp (Spec 8) |

When a clip is narrower than 40 px on screen, the edge and corner zones shrink so the move zone stays usable; zooming in brings them back. Copying a pattern clip follows the pattern link toggle (Spec 1) in every tool.

## Edit commands and keys

Every command is one undo step (Spec 1) and works on the selected clips or the selected range. Single letters belong to the tools and FL navigation; Ctrl and Alt combinations, the number pad and recording follow Pro Tools on Windows (owner, 11 Dec 2026, T2). Pro Tools' A-Z single-key mode is not offered. A keymap page in Settings lists every key with the DAW it came from.

| Command | Key | Result |
| --- | --- | --- |
| Split | Ctrl+E (or the Slice tool) | Cuts clips at the playhead, or at both ends of a range |
| Heal | Ctrl+H | Joins two pieces of a split clip back together when they still line up |
| Delete | Delete | Removes clips, or the selected range from clips. Never ripples |
| Duplicate | Ctrl+D (Ctrl+B also works, as in FL) | Copies the selection to right after itself (pattern copies follow the link toggle) |
| Copy, cut, paste | Ctrl+C, Ctrl+X, Ctrl+V | Pastes at the playhead on the selected track |
| Mute clip | Ctrl+M (or the Mute tool) | Mutes clips without deleting them. Shift+M mutes the selected track |
| Nudge | Comma, period | Moves the selected clips left or right by the snap value |
| Loop selection | L | Sets the loop range to the selection and turns loop on |
| Fade editor | Ctrl+F | Opens the fade box for the selected fades (see Fades) |
| Crossfade | F | Makes a crossfade across the joint inside the selected range |
| Insert time | Ctrl+Shift+I | Pushes everything after the playhead later by the selected length (the only ripple edit, and only when asked for) |
| Delete time | Ctrl+Shift+Delete | Removes the selected range from every track and closes the gap (asked for, never a mode) |
| Add marker | M, or Enter on the number pad | Drops a numbered marker at the playhead |
| Go to marker | Period, number, period on the number pad | Jumps to that marker, as in Pro Tools |

- **Overlaps crossfade automatically**, as in FL Studio (owner, 11 Dec 2026, behavior study X2). When an audio clip is moved or trimmed over another on the same lane, the overlap becomes an equal-power crossfade as long as the overlap, so the level stays steady. Moving either clip updates it. Dragging any of its handles (see Fades) makes it a manual crossfade, which keeps its shape when the clips move again; "Reset fades" in the clip menu makes it automatic again. Clips that only touch, without overlapping, get no fade. Undo restores both clips as they were.
- **No automatic edge fades.** A clip's own start and end play exactly as cut, with no de-click fade; a fade happens there only when the user draws one (owner, 10 Dec 2026). The two automatic crossfades are overlaps (above) and comp boundaries (Spec 8).
- **No edit modes.** There is no Shuffle, Spot or Grid mode as in Pro Tools; snap is one toggle and ripple happens only through Insert time and Delete time (owner, 11 Dec 2026, O5).
- **Tab to transient** (Phase 2, once Spec 14's offline analysis exists): Tab moves the playhead to the next drum hit or word start in the selected audio, or the next note or clip edge elsewhere; Shift+Tab extends the selection to it (owner adopted, 11 Dec 2026, O1).

## Markers

M or Enter on the number pad drops a marker at the playhead, named "Verse", "Hook" and so on from a short list or typed. Markers are numbered in the order they are made and show their number in the ruler (owner adopted Pro Tools' memory locations, 11 Dec 2026, O2). Period, number, period on the number pad jumps to a marker; Ctrl-clicking a marker selects from it to the next one, so "record the hook again" is two keys.

## Navigation

Navigation follows FL Studio (owner, 11 Dec 2026, T5), with Pro Tools' two zoom keys alongside.

| Move | Result |
| --- | --- |
| Ctrl + scroll | Zooms in or out around the mouse |
| Alt + scroll | Makes every track and take lane taller or shorter, keeping what is under the mouse in place (owner, 21 Dec 2026). Locked take lanes and the bus rows keep their size |
| Page Up, Page Down | Zooms in or out around the playhead |
| Shift+1, Shift+2, Shift+3 | Three quick zoom levels (about 1 bar, 4 bars and 16 bars across the window) |
| Shift+4, or Alt+A | Zooms to the whole song |
| Shift+5, or Alt+F | Zooms to the selected range |
| Ctrl + right-drag | Zooms to the area drawn; Ctrl + right-click goes back to the previous zoom |
| Middle-mouse drag | Scrolls in both directions at once |
| Scroll, Shift + scroll | Moves up and down, left and right |
| Overview strip | Drag its ends to zoom, its middle to scroll |
| Home | Moves the playhead to the start of the song |

## Playback and following

- **Stopping.** Space stops and returns the playhead to where playback started, so the same part plays again on the next Space (FL and Pro Tools default; owner adopted, 11 Dec 2026, T3). N toggles "stay where stopped", shown lit in the transport bar.
- **Follow playhead** has two settings in the toolbar: **Page** (default; the view turns a page when the playhead reaches the edge) and **Smooth** (the playhead stays in the middle and the song scrolls under it). Moving the view by hand pauses following until the next play.

## Fades

Every fade has three handles, so it is shaped on the clip by ear rather than in a dialog (owner adopted FL's fade handles, 11 Dec 2026, X1).

| Handle | Where | Drag does |
| --- | --- | --- |
| Length | The square at the top of the fade line; the top corner when there is no fade yet | Sets how long the fade is, moving from where it was. It wins over whatever is under it: a take clip's name bar, the gain line, the Smart tool's halves |
| Curve | A dot in the middle of the fade line | Up or down bends it from linear towards slow or fast. Shift+right-click a fade for presets: Linear, Smooth (S-curve), Fast, Slow |
| Crossover | Where two fades cross, on a crossfade | Left or right moves where the clips swap; up or down moves between equal power (no dip, for vocals and music) and equal gain (for identical audio). Shown whenever the mouse is over a crossfade |

- Ctrl-drag any handle on a crossfade to shape its two sides separately.
- Alt-click a handle resets it.
- Double-click a fade, or press Ctrl+F with fades selected, for a small box with the length in ms, both curves and the crossover.
- The same curve dot is used on automation segments and the clip gain line (Specs 17 and 18), so there is one gesture to learn.
- Crossfades come from overlapping two clips (see Edit commands). "Crossfade" in the clip menu, or F with a range across a joint, makes one where two clips only touch, by extending each into the other's handles.

## Feel

The timeline must stay smooth on the owner's PC, because the owner chose Campus's timeline to feel like FL's (owner, 11 Dec 2026, T1).

- Scrolling, zooming and the moving playhead draw at the display's full frame rate (60 frames a second or more) in a song with 50 tracks.
- Waveforms and pattern-clip note miniatures are drawn from caches at several zoom levels, built by the background workers (Spec 3), never from the audio file while drawing.
- Pattern clips show a miniature of their notes; linked clips share a colour (Spec 1).

## Snap

Snap is one toggle in the transport bar, on by default. When on, moves, trims, splits and selections land on the grid, and the grid follows zoom: bars when zoomed out, down to 1/16 notes when zoomed in. The toolbar's snap value can fix it to one size instead. Beat-locked clips snap in beats; time-locked clips snap by their start in the same beat grid, then keep their exact sample position (Spec 1).

## Open questions

Each has a default the build uses unless the owner changes it.

- [x] **Tools.** FL's tools on FL's letters, Draw as the default, with the smart cursor as the Smart tool (W) (owner, 11 Dec 2026).
- [ ] **Smart tool zones.** Default: trim at the edges (6 px), fades at the top corners (10 px), select in the upper half, move in the lower half.
- [ ] **Smart tool key.** Default: W, which FL does not use. Hold-to-borrow works for every tool.
- [x] **Keymap.** FL letters for tools and navigation; Pro Tools Ctrl, Alt, number-pad and recording keys; no Pro Tools A-Z mode (owner, 11 Dec 2026). To check against the owner's own Pro Tools and FL installs.
- [ ] **Quick zoom levels.** Default: Shift+1 to Shift+3 show about 1, 4 and 16 bars.
- [x] **Overlapping audio clips.** They crossfade automatically, equal power, as long as the overlap (owner, 11 Dec 2026). Touching clips get no fade.
- [x] **Edge fades.** None added automatically (owner, 10 Dec 2026).
- [x] **Fade handles.** Length, curve and crossover on every fade (owner, 11 Dec 2026).
- [ ] **Snap on by default.** Default: yes, with the grid following zoom.
- [x] **Ripple edits.** Only Insert time and Delete time ripple, and only when used; no edit modes (owner, 11 Dec 2026).
- [x] **Stop returns to start.** Yes, with N to stay where stopped (owner, 11 Dec 2026). No double-press shortcut (owner scrapped it).
- [ ] **Follow playhead.** Default: Page, with Smooth as the other setting.
- [ ] **Help strip.** Default: on for new installs.
