# Guessed defaults: master list

Every default that a Campus pull request guessed (because no spec or owner
decision covered it) and that the owner accepted by merging the PR. This is a
reference, not a review: all of these are approved. It covers PRs 15 to 44
(Phase 1, Phase 2, and the fixes since), as of 2026-12-15.

- Each line ends with the PR and, where the PR numbered its guesses, the
  number: `(#22.3)` is guess 3 in PR 22. `(#17)` means the PR listed it without
  a number.
- **Later changed** marks a guess that a later PR replaced. The later one wins.
- PRs 41 to 44 were still open when this list was written. Their guesses are
  marked *(open)* and are accepted only once those PRs merge.
- PRs 16, 20, 27 and 40 had no guessed defaults.

To change one, say the PR and number (for example "22.3: change").

## Session model and song file

- Shortening or lengthening a pattern resizes clips that were exactly one pattern long; other clips keep their length. (#15.1)
- Dragging an insert onto a used slot swaps the two. (#15.2)
- Deleting an instrument track also deletes the patterns it owns; undo brings them back. (#15.3)
- Duplicating a track copies its patterns ("Beat 2", "Beat 3"...) and names the copy "<name> copy". (#15.4)
- Recording on an Audio track (not Vocal) makes a plain clip with no take lanes. (#15.5)
- New LKA inserts save `stateVersion: 0` with empty params ("plug-in defaults") until the plug-in reports its state. (#15.6)
- Undoing "Clean up unused audio" brings back the pool entry, but the file stays in `Unused/` until "Find missing audio" finds it. (#15.7)
- Row root notes: 808 = MIDI 36, Keys = MIDI 60, drum rows = 60. (#15.8)
- The session file takes the song folder's name. (#15.9)
- Inputs are named `in1` / `in1+2` in the model, outputs `out1+2`. (#17)
- Older Campus reads an unknown scale id as major; scale ids are lowercase words (`harmonic minor`, `major pentatonic`). (#31.1)
- A render track remembers its source in an optional `renderedFrom` object, with no format bump. (#37.11)
- The undo journal is written on every save and autosave (Undo/save.journal, Undo/autosave.journal) and read back only for the exact file it was written with. *(open)* (#51.6)
- After reopening, undo comes back but redo starts empty; a journal that doesn't match the song is dropped without a message. *(open)* (#51.7)
- If the journal ever loses track of the undo history, it stops writing until the history is cleared, rather than guess. *(open)* (#51.8)
- Note "muted" is format 10 (no-op migration). *(open)* (#51.5)

## Audio engine and recording

- Discard keeps the file in the song's pool (so it can be undone) but makes no takes. (#17)
- Play with a track armed starts a QuickPunch pass. (#17)
- No count-in and no resampling when a file's rate differs from the interface. **Later changed**: PR 26 converts files to the song rate and PR 32 added a count-in for MIDI recording. (#17)
- Sidechain audio goes to every insert on the strip that asks for it. (#17, #22.4)
- Loopback correction starts at 0 (the spike measured -3 samples on the 2i2). (#17)
- WAV files over 4 GB are not handled yet. (#17)
- Off-rate pool files are converted on open to `<name> 48k.wav` (or `44.1k` etc.). (#26)
- The song is saved right after that conversion, without asking. (#26)
- The interface rate switches to the song's rate automatically, even if another rate was picked in Audio settings. (#26)

## Arrangement timeline

- Tool hold vs tap: a press is a hold if the mouse moved while it was down, or it lasted over 350 ms. (#18.1)
- Draw on an empty instrument lane with no pattern makes a new pattern there. (#18.2)
- Placing a clip snaps to the grid line at or before the click (FL), not the nearest. (#18.3)
- Insert time with no range inserts one bar at the playhead. (#18.4)
- A click without a drag in Smart's upper half, or a Ctrl-click, moves the playhead (Pro Tools). (#18.5)
- Imported audio lands on the selected audio or vocal track at the playhead, or on a new audio track named after the file. (#18.6)
- A drawn fade's length handle is grabbed within 8 px either side and 12 px down (half the clip on low lanes), and wins over a take clip's name bar and the gain line. *(open)* (#62.1)

- Dragging a group moves its tracks with it, in the playlist and the mixer. *(open)* (#53.1)
- Dropping a track between a group's tracks puts it in the group and routes it there; dragging it out routes it to what the group fed. *(open)* (#53.2)
- Dragging a mixer strip only changes the order, never groups or routing. *(open)* (#53.3)
- Waveform height keys follow Pro Tools (Ctrl+Alt+] taller, Ctrl+Alt+[ shorter) but change one track, not all; Ctrl+Alt+\ puts it back. *(open)* (#63.1)
- Waveform height goes from 0.25x to 32x, and each key press is 1.4x (two presses double it). *(open)* (#63.2)
- Waveform height covers a vocal track's comp and all its take lanes, and is remembered with the song folder like track sizes (not an undo step). *(open)* (#63.3)
- The mix bus and master never move; in the playlist, buses reorder among themselves at the bottom. *(open)* (#53.4)
- A split kit's own channels follow the kit while they still sit right after it. *(open)* (#53.5)

## Starter kit and Talent Show

- Starter kit pads start at -12 dB. **Later changed** to -6 dB in PR 22. (#19.1)
- Starter kit pad default is -6 dB, leaving Assembly headroom on the mix bus. (#22.2)
- Keys play on MIDI channel 3, so they don't answer the 808's notes on channel 2. (#19.2)
- The demo song's guitar and vocal are about 4 dB quieter so it plays without clipping. (#19.4)
- The demo song's voice sings slightly off, so the Pitch tab has something to show. (#30.10)

## Step grid and piano roll

- Shift+Up/Down changes the note of the step under the cursor; plain Up/Down move between rows. (#21.1)
- Enter on a step toggles it; Enter on the row name opens that note row in the piano roll. (#21.2)
- F6 = step grid, F7 = piano roll, F11 = maximise. (#21.3)
- Left-click on a step that is already on does nothing. (#21.4)
- Space with the grid or piano roll focused and an empty timeline switches to Pattern mode and says so. (#21.5)
- The bottom panel opens 400 px tall; the height isn't remembered yet. (#21.6)
- Each scroll notch changes velocity by 8. (#21.7)

- Alt+click in the piano roll plays the edited row's notes only (not ghosts, not muted notes), at their own velocity, held until the button is let go; it works with Hear notes off. *(open)* (#72.1)
- Alt+right-click does the same, as in FL (it used to delete). *(open)* (#72.2)
- Dragging without snap in the piano roll now means pressing Alt after the drag starts; Alt first means listen. *(open)* (#72.3)

### Chords, scales and ghosts (Spec 15)

- Pressing C again turns the Chord tool off; any other tool letter or button also leaves it. (#31.2)
- 3, 7 and I work whenever the piano roll has focus, even with the Chord tool off. Numpad 3 / 7 keep record / metronome. (#31.3)
- Auto on an out-of-key root (Keep in key off) uses the next in-key chord shape up; the readout adds "out of key". (#31.4)
- Triad and 7th keep separate qualities; a 3rd inversion becomes 2nd when switching to triads. (#31.5)
- Harmonic minor's III chord is named "+maj7"; Auto can draw it but it is not in the Quality menu. (#31.6)
- Chord names use flats in flat keys (C minor says "Fm / Ab"); key column and note labels stay sharp. (#31.7)
- A chord is recognised from 3 or 4 pitch classes on the same tick; bass tried as root first; C-E-G-A reads Am7 / C. (#31.8)
- Vocal ghosts come from the selected clip of the pattern, else its first clip, first pass only; pitch is after tuning; every vocal track's comp counts. (#31.9)
- Ghosts use the owning track's colour, the take's colour for vocal ghosts. (#31.10)
- Choose rows... reopens after each tick; the list is remembered per row for the session, not saved. (#31.11)
- Fold Used on a row with no notes and no ghosts shows every row. (#31.12)
- With Fold on, the key column labels every row, not only the Cs. (#31.13)

### Hi-hat rolls

- Roll rates: 1/16, 1/16 T, 1/32, 1/32 T, 1/64, 1/64 T; a rate at or above the note's length plays one hit. (#38.9)
- Velocity ramp presets: Flat 0, Fade out -40, deep -75, Fade in +40, deep +75. Brush starts Flat, no pitch ramp; Alt+click's first roll is 1/32 Flat. (#38.10)
- Pitch ramps apply on note rows only; presets are ±2, ±5 and ±12 st. (#38.11)
- Rolls are set in the step grid only; the piano roll shows them but can't edit them yet. (#38.12)
- Keys: Alt+click, Alt+scroll and R (grid focused); R uses only rates that split the note evenly. (#38.13)
- Swing moves a rolled note's hits together and never swings hits inside a roll. (#38.14)
- Inner roll hits never slide; only the last hit glides into the next note when the note has Slide. (#38.15)
- Mute tool (T) in the piano roll: click a note to mute or unmute it; a click on a selected note does the whole selection, all one way. Dragging across notes does each one the same way as the first (owner asked for drag-across), as one undo step. *(open)* (#51.5)
- Stopped, the piano roll always shows the playhead. In Song mode, when the song's playhead is not on a clip of the pattern, the line is faint and rests at the nearest clip edge. *(open)* (#70.1)
- In Song mode, clicking the piano roll's ruler moves the song to where a clip plays that spot: the repeat under the playhead first, else the nearest. *(open)* (#70.2)
- Muted notes are drawn grey in the piano roll, step grid and clip thumbnails, and still count for chord names and ghost notes. *(open)* (#51.5)

## 808 generator

- Knob defaults: Level -6 dB, Length 1500 ms, Glide 60 ms, Punch +12 st, Punch time 35 ms, Drive 20 %, Tone 4 kHz, Velocity 50 %. (#38.1)
- The 808 rings its full Length whatever the note length; *Cut at note end* is off, with a 30 ms fade when on. (#38.2)
- Slides glide linearly in semitones over the Glide time; no portamento mode. (#38.3)
- A note glides only if another key is still held; a new hit after a release restarts Punch with a 2 ms fade. (#38.4)
- *Add 808* makes one note row "808" at C2 (MIDI 36) and no pattern until you paint one. (#38.5)
- The starter kit's Talent Show "808" row stays; the new 808 is an extra. (#38.6)
- The 808 DSP lives in Campus (`app/src/audio`), not LoudKidCore. (#38.7)
- The 808 panel writes knob moves straight to params, not into automation lanes in Touch/Latch. (#38.8)

## MIDI input and recording

- Campus opens every MIDI input automatically; no device picker. (#32.1)
- With no instrument track armed, the keyboard plays the step grid's current track. (#32.2)
- Ctrl+Space with nothing armed and an instrument track selected arms it. (#32.3)
- Clicking a row name in the step grid sets the keyboard's target row. (#32.4)
- Count-in pickups: a note in the last beat of the count-in lands on the downbeat; earlier ones are dropped. (#32.5)
- A cycle is committed 1/32 note after the loop point. (#32.6)
- Replace clears only rows the cycle played on; a cycle with no notes leaves the pattern alone. (#32.7)
- "Quantize as I play" uses the piano roll's snap and keeps note lengths; a note quantized onto the loop point wraps to the downbeat. (#32.8)
- Song mode: the new pattern spans from the first note or record start to the stop or last note, rounded to bars; notes crossing a 16-bar split are cut. (#32.9)
- Song-mode patterns go on the track's first lane; the last one becomes the current pattern. (#32.10)
- A key outside the pads (below 36 or above 99) with no note row picked goes to the first note row, or is dropped. (#32.11)
- A VST3 track with no note row gets a new note row called "Keys". (#32.12)
- New pad rows are named after the pad's sound, else "Pad A5". (#32.13)
- With no pattern in Pattern mode a new one is made first, as its own undo step. (#32.14)
- Notes go to a VST3 instrument on channel 1, with no per-track channel setting. *(open)* (#44.1)

## Mixer

- Duck defaults: threshold -24 dB, ratio 4:1, attack 2 ms, release 120 ms, depth at most -24 dB. (#22.1)
- F9 opens the mixer; default panel height 520 px. (#22.3)
- Loudness resets each time you press play (or click to reset). (#22.5)
- "Route to this channel only" keeps FX and cue sends and sidechains; it removes only normal sends to other buses. *(open)* (#55.1)
- Removing a sidechain also removes Duck when nothing else feeds it and its settings are untouched; a Duck with changed settings or automation stays. *(open)* (#55.2)
- A channel can have no output (heard only through its sends); the mix bus, cue bus and master always have one. *(open)* (#55.3)
- Toggling a bottom panel off (F6, F7, F9, Ctrl+Shift+T) shrinks the bottom panel to 400 px, or 45% of the space it shares with the playlist if that is less; a panel already smaller keeps its height. *(open)* (#59.1)
- F6 / F7 on the tab already showing: shrinks an enlarged panel or one with the keyboard; a small panel without the keyboard gets the keyboard first. The step grid or piano roll stays visible, small. *(open)* (#59.2)
- Collapse the bottom panel to its 30 px tab strip: Shift+F11, the Collapse button, View menu, or dragging the top edge down past 90 px. Picking a tab or its key opens it; toggling that tab off returns to the strip. Not remembered between runs. *(open)* (#59.3)
- A live-monitored track with no output is still heard by the singer on the main outs. *(open)* (#55.4)
- A plain click on an arrow still makes a send at 0 dB; only the right-click became a menu. *(open)* (#55.5)
- The mixer strip's automation mode chip sets every lane on the track; it reads "Mix" when lanes differ. (#34.18)
- Kit sounds on their own channels: the kit's fader, pan, inserts and sends don't affect them; kit mute and solo do. *(open)* (#42.1)
- Split to channels is for Talent Show kits only; VST3 instruments and the 808 keep one channel. *(open)* (#42.2)
- Split skips rows that already have a channel; "New mixer channel" always makes a fresh one. *(open)* (#42.3)
- "Send every sound back" leaves the buses in the mixer. *(open)* (#42.4)
- No hat choke between pads on different channels. *(open)* (#42.5)
- Render in place of a split kit renders every sound through the kit's strip. *(open)* (#42.6)
- Kit instrument automation doesn't drive split-off sounds yet. *(open)* (#42.7)
- The master strip can't be renamed. *(open)* (#43)

## Reverb and Delay (Spec 25)

- VStrip keeps its four Reverb and four Delay modes. A longer list would shift old mode automation in other DAWs. *(open)* (#60.1)
- On an FX bus the effect starts with Wet only on, so the sends set the level; on any other strip it starts off. Wet only is not part of a preset. *(open)* (#60.2)
- "Quarter Throw" is Tape, a quarter note, Throw at 60 %. *(open)* (#60.3)
- A new vocal from Add vocal booth sends -18 dB to A Reverb on top of VStrip's own reverb (Mix 20 %). *(open)* (#60.4)
- "+ FX bus" and "Add FX bus" bring Reverb, then Delay, whichever the song lacks, then empty buses. *(open)* (#60.5)
- New tracks go in front of A Reverb and B Delay, so the effects stay at the end of the mixer. *(open)* (#60.11)
- Turning off the LKA chain for new songs also leaves out the two FX buses. *(open)* (#60.6)
- Simple shows Decay, Size, Pre-delay, Duck, Mix for Reverb and Sync, Time, Feedback, Throw, Mix for Delay. *(open)* (#60.7)
- Mode sounds and the 29 preset values are starting points set by measurement, to tune by ear. *(open)* (#60.8)
- Simple or Advanced and the A/B slots last while the song is open; only the sound itself is saved in the song. *(open)* (#60.9)
- Saving a preset under a name you already used asks before replacing it. *(open)* (#60.10)

## Vocal booth, take lanes and comping

- VStrip preset "Off" keeps VStrip in place, bypassed, rather than removing it. (#23.1)
- Pre/post-roll lengths and loop record are window settings, not saved in the song; punch markers are saved. (#23.2)
- With nothing selected, pre-roll plays before the playhead and the take starts at the playhead; there is no post-roll, because nothing says where the take ends. *(open)* (#58.1)
- Pre-roll that does not fit before bar 1 becomes a count-in of clicks, even with the metronome off. *(open)* (#58.2)
- A selection or punch pass ignores a loop that ends inside it, for that pass only. *(open)* (#58.3)
- With Loop rec on and a selection that is exactly the loop, the loop is recorded in cycles. *(open)* (#58.4)
- MIDI from the playhead: notes played along with the pre-roll are dropped; a pickup in its last beat lands on the first beat. *(open)* (#58.5)
- The Show filter always shows a take the comp is playing, even if rated below the filter. (#23.3)
- A click on a take lane over silence fills that gap up to the take's own edges. (#23.4)
- Up / Down only offer takes that cover the whole segment. (#23.5)
- Punch markers: Shift-drag in the ruler's lower half sets them; Ctrl+Shift+P toggles. (#23.6)
- Each side of a moved comp boundary keeps at least 5 ms. (#23.7)
- Creating an armed booth disarms other armed tracks on the same input. (#23.8)
- Take clips move by their name bar; dragging across the body still swipes the comp. (#29.1)
- What you heard follows a moved clip; the place it left goes silent. (#29.2)
- New arrivals on a take lane win their range and play at once. (#29.3)
- Audio placed on a Vocal track's own row makes a new take lane; older songs' clips there stay. (#29.4)
- Take lane clips are always time-locked; beat-locked clips are converted, "Lock to beats" is refused. (#29.5)
- Empty take lanes stay when their last clip moves out. (#29.6)
- Trimming a heard edge outwards extends the comp; trimming inwards leaves it alone. (#29.7)
- A slice line or Ctrl+E across a vocal row splits every take lane. (#29.8)
- Several clips moved onto a vocal row together share one new take lane. (#29.9)
- Size presets for tracks and take lanes: Mini 34, Small 52, Medium 70, Large 120, Extra large 200, Jumbo 300 px. *(open)* (#61.1)
- Take lanes start at Small (52 px; they were fixed at 38). *(open)* (#61.2)
- Locked lanes refuse a drag; unlocking brings each lane's own size back. *(open)* (#61.3)
- Track and take lane sizes are remembered with the song folder, but are not undo steps and don't mark the song unsaved. *(open)* (#61.4)
- Alt+scroll resizes take lanes along with the tracks; locked lanes and bus rows keep their size. *(open)* (#61.5)

## VPitch (Spec 14)

- Ctrl+Shift+T opens and closes the Pitch tab (Ctrl+Shift+P is punch markers). (#30.1)
- The analysis cache is a binary `.pitch` file, not JSON. (#30.2)
- Transition is 30 ms by default, with a cosine ease into each note. (#30.3)
- Gaps under 100 ms glide between notes; longer gaps return to the sung pitch. (#30.4)
- A new note starts when pitch moves over 0.75 semitone; blips under 25 ms join the neighbouring note. (#30.5)
- A note's sung pitch is the median of its body, without the first and last 30 ms. (#30.6)
- Split keeps both parts at least 20 ms; J joins notes less than 100 ms apart. (#30.7)
- The VPitch insert goes in slot 1 on a new booth, before VStrip (slot 2). Owner decision, 21 Dec 2026; was after VStrip. (#30.8)
- Export waits up to 2 minutes for analysis still running. (#30.9)

## Clip gain and clip FX (Spec 17)

- Gain line points are stored by file sample, so the line moves with the audio. (#33.1)
- Gain line height: 0 dB at 3/4 of clip height, +36 dB at the top, -144 dB at the bottom (cubic below 0). (#33.2)
- The first point on a clip also adds 0 dB points at both clip ends. (#33.3)
- The readout shows when the gain view is on or the clip's gain isn't 0 dB; drag is 0.2 dB/pixel (Shift 0.05). (#33.4)
- Range gain adds 10 ms ramps at the range edges. (#33.5)
- No Start+Shift+Up/Down (Windows owns it); Ctrl+Shift+Up/Down only. (#33.6)
- Clip FX on Vocal tracks live on comp ranges only. (#33.7)
- Comp FX ranges never overlap; asking for one over an existing range opens it. (#33.8)
- "Clip FX on this comp segment" uses the segment under the mouse, or the Ctrl-drag range; an empty range opened and closed is undone. (#33.9)
- Duck is left out of the clip FX picker. (#33.10)
- A tail stops after 50 ms below -90 dB; a locate or loop wrap cuts it. (#33.11)
- Comp FX ranges move only when every take clip moves together, and with Insert / Delete time. (#33.12)
- Range gain on a Vocal track changes every take clip in the range. (#33.13)

## Automation (Spec 18)

- Lanes are 48 px tall; bus and master rows 30 px. (#34.1)
- Pulse and Sine shapes cycle once per beat; Stairs has 4 steps. (#34.2)
- VST3 parameters get one value per block (JUCE gives no sample offsets). (#34.3)
- Talent Show parameters update once per block; built-in inserts every 32 samples. (#34.4)
- Duck's settings can't be automated. (#34.5)
- An LFO clip swings around the average of its own shape. (#34.6)
- Range shapes run between the range's low and high; on a flat line, ±25 % around it. (#34.7)
- Folded lanes keep their data. (#34.8)
- Automation follows edits only within its track; deleting a clip makes the lane run straight across. Insert/Delete time applies to every track. (#34.9)
- Holding a control in Read while stopped plays your value and writes nothing. (#34.10)
- Write starts from the lane's current value. (#34.11)
- Touch on a toggle (mute, bypass) switches back at once. (#34.12)
- Automation is not delay-compensated yet. (#34.13)
- "Repeat as LFO" makes an LFO clip at the grid's rate and 50 % depth. (#34.14)
- A written pass steps in one tick before and out one tick after. (#34.15)
- Picking a parameter in an untouched lane replaces it; otherwise a new lane is added. (#34.16)
- A new lane starts flat at the control's current value, in Read. (#34.17)

## Capture (Spec 19)

- Rolling files are raw 32-bit float, one per input channel; extracts are 32-bit float WAVs. (#35.1)
- An unsaved song keeps its capture buffer in the temp folder; capture while playing needs a saved song. (#35.2)
- Capture while playing includes up to 2 s of handle before play started. (#35.3)
- If the playhead looped or jumped, capture works like loop record; the last full stretch wins. (#35.4)
- "Recording" means punched in; armed but not punched in still captures. (#35.5)
- Silence for a stopped phrase is below -50 dBFS; 50 ms lead-in, 250 ms tail. (#35.6)
- Stopped captures go to `Documents/Loud Kid Audio/Campus/Captures/` as `<Track> capture <date time>.wav`. (#35.7)
- Dragging a capture onto the timeline copies it into the song; the step grid doesn't take captures yet. (#35.8)
- A MIDI phrase ends after 2 s with no key or sustain held. (#35.9)
- A stopped MIDI capture becomes the track's current pattern; no clip in Song mode. (#35.10)
- Pass numbers count only passes that made takes. (#35.11)
- Recolouring a whole pass clears Alt-recoloured lanes in it. (#35.12)
- Migration: old passes take their first take's colour and are numbered by earliest take. (#35.13)
- The capture light also comes on for an armed Instrument track. (#35.14)

## Sound browser (Spec 20 and fixes)

- Kicks, Snares and 808s groups are open at launch. (#21.8, superseded by the Spec 20 browser)
- The browser is 272 px wide. (#36.1)
- At first launch it shows Everywhere; This song, Patterns and Plug-ins are places you click. (#36.2)
- Type, key and BPM from a file name win over measured ones. (#36.3)
- Sound type rules were tuned on the starter kit only. (#36.4)
- Similar lists the 60 nearest; a grid swap walks the 40 nearest of the row's type. (#36.5)
- Alt+Up on the starting sound does nothing; a row's swap list restarts when its sound changes another way. (#36.6)
- A library sound on a pad is copied into the song's `Audio/`; nothing cleans unused copies yet. Unsaved songs point at the library file. (#36.7)
- During a swap the new sound plays on the preview bus at once; the pad reloads a moment later. (#36.8)
- BPM filter offers fixed ranges (any, under 90, 90-110, 110-130, 130-150, 150 and up). (#36.9)
- Ctrl+F focuses search; Enter jumps to and plays the first sound; Esc clears. (#36.10)
- Previews last up to 60 s; a new preview fades the last out over 64 samples. (#36.11)
- A one-shot's key is its note; "fits the song key" means the note is in the scale, or a loop's tonic triad is. (#36.12)
- Deleted files with favourites or tags stay hidden in the index and come back with their data. (#36.13)
- Starter kit and Captures are fixed places; kit sounds keep their `starter:` name on pads. (#36.14)
- Each launch rescans every place, measuring only changed files. (#36.15)
- Browser filters, chosen place and Auto-play are saved per user in the library database. (#36.16)
- Empty folders (no audio) don't show in the tree; filters hide folders with no matches. (#39)
- Every save (not just the first) copies pads that still play a library file into Audio/, named like imports, as one undo step "Copy library sounds into the song". *(open)* (#51.4)
- Auto-hide is off until you turn it on (Spec 9: open at launch), then it stays on for every song. *(open)* (#64.1)
- The hidden browser leaves a 10 px strip at the left edge; it opens after the mouse rests there 150 ms and closes 350 ms after it leaves. *(open)* (#64.2)
- It opens over the timeline instead of pushing it aside, also over a maximised bottom panel. *(open)* (#64.3)
- Dragging a sound off it hides it at once. F8, Ctrl+F or typing a search keeps it until a click elsewhere, F8 or Esc. *(open)* (#64.4)
- Auto-hide on / off is Shift+F8, View > Auto-hide sound browser, or the pin beside the search box. *(open)* (#64.5)

## Import

- Conversion runs on the message thread with a wait cursor (a 3-minute beat freezes about 2 s). (#25.1) **Later changed**: it runs on a worker thread with progress in the help strip. (#51.2)
- M4A/AAC isn't supported yet; the error says which types work. (#25.2)
- MP3 encoder delay (about 25 ms) is kept, not trimmed. (#25.3)
- One import at a time; files dropped while one converts get a "Still importing" message. *(open)* (#51.2)
- If another song is opened, or the song is saved somewhere else, while files convert, nothing is added; finished WAVs wait in the old Audio/ for "Clean up unused audio". *(open)* (#51.3)
- A new track for an import is made only once a file has converted, so a failed import leaves no empty track. *(open)* (#51.3)

## Plug-ins (VST3) and plug-in windows

- A song names a VST3 by JUCE's 32-bit hash of its class id (8 hex digits). (#24.2)
- Changes in a VST3's own window are saved but not undo steps; built-ins still undo per parameter. (#24.4)
- Bad output bypass is runtime only; plug-in window positions are remembered for the session. (#24.6)
- The slow-plug-in CPU hint is not built yet. (#24.7) **Later changed**: built in #51 (#51.1).
- Keys default to Campus, not the plug-in. (#28.1)
- In Campus mode, keys Campus doesn't use still reach the plug-in. (#28.2)
- One Keys setting for all plug-in windows, kept across runs. (#28.3)
- Click-away closes all plug-in windows, built-in editors included. (#28.4)
- Only clicks on the Campus main window close them. (#28.5)
- Pins last for this run of Campus, not saved in the song. (#28.6)
- Arrow keys count as Campus shortcuts in Campus mode. (#28.7)
- A new VST3 instrument track is named after the plug-in. *(open)* (#44.2)
- The instrument editor waits about 4 s for the plug-in to load, then says it didn't. *(open)* (#44.3)
- A plug-in's window opens when you choose it for a slot, not on song open, undo, copies or an automatic Duck. *(open)* (#57.1)
- Effects chosen for a clip open their window too. *(open)* (#57.2)
- Slow plug-in hint: checked 4 times a second; late blocks are blamed on the VST3 with the slowest block since the last check; more than 10 in 2 s names it in the help strip, at most once per plug-in every 30 s. Built-in effects are never named. *(open)* (#51.1)
- Plug-in scan: a file that passes 30 s gets a second try with a 5-minute limit after the others; Skip during that try blocks it. *(open)* (#54.1)
- A file with more than 8 plug-ins, or named WaveShell, is listed without starting its plug-ins. *(open)* (#54.2)
- A plug-in that crashes Campus while loading is blocked at the next launch without asking; Try again is in Options > Plug-ins. *(open)* (#54.3)

## Export and render in place

- Export shortcut Ctrl+Alt+B. **Later changed**: Export moved to Ctrl+Alt+Shift+B and Ctrl+Alt+B is Render in place. (#24.1, #37.1)
- The Auto tail keeps its final quiet second. (#24.3)
- "Real time" export renders at play speed but isn't heard. (#24.5)
- The render panel is a small menu, not a dialog. (#37.2)
- Vocal Clip only renders leave comp FX ranges live (deviates from the spec text). (#37.3)
- On a Vocal track, any Clip only render renders what the comp plays over that span. (#37.4)
- Clip only on several audio clips renders each separately, each its own undo step. (#37.5)
- A clip FX tail rings until the next clip on its lane, never past it. (#37.6)
- Clip only on pattern clips: the new track copies the source's inserts. (#37.7)
- With inserts on a range: clips crossing the edges are split, only the inside parts muted. (#37.8)
- With inserts on a Vocal range: the source comp goes silent there; Unrender restores it. (#37.9)
- "Folded" means the muted source drops to the smallest track height. (#37.10)
- Unrender deletes the whole render track. (#37.12)
- Mono detection: L and R within 1e-6 writes mono, adding back the -3 dB mono pan law. (#37.13)
- Tracks feeding a Duck on the source render silent so the ducking is baked in. (#37.14)
- Consolidate files use `R<n>` names; a consolidated vocal take is "T<n> cons". (#37.15)
- Selected muted clips render as unmuted; muted clips inside a range stay silent. (#37.16)
- A render that finishes after its source was deleted changes nothing; its file waits for "Clean up unused audio". (#37.17)

## Keys and naming

- Metronome = numpad 7 (Pro Tools). (#19.3)
- Export file name boxes also open focused with text selected. *(open)* (#43)
- Other key choices are listed in their area above: F6/F7/F9/F11 (#21.3, #22.3), Shift+F11 (#59.3), Ctrl+Shift+P (#23.6), Ctrl+Shift+T (#30.1), Ctrl+F (#36.10), Ctrl+Alt+B / Ctrl+Alt+Shift+B (#37.1), R and Alt for rolls (#38.13).
