# LKA Campus Spec 14: Inline VPitch

Status: approved 11 Dec 2026 (PR #11). Built 13 Dec 2026; see "As built" at the end for where the code differs from the text.

## Goal

A singer tunes their own vocal inside Campus, note by note, without opening another app or loading a plug-in. This is the feature the Phase 2 gate is built on: "testers tune vocals without another app" (design plan). It reuses VPitch's own DSP from the plug-in repo, so a vocal tuned inline sounds the same as one run through the VPitch plug-in.

Inline VPitch is for **correcting** a recorded performance after the fact. The live, hard-tune sound while tracking stays the VPitch insert, which Phase 2 adds to the built-ins (see "VPitch as an insert" below). The two can be used together.

## How it works, in one picture

```mermaid
flowchart LR
    TAKE["Take WAV<br/>(never changed, Spec 2)"] --> AN["Analysis worker<br/>pitch curve + notes"]
    AN --> CACHE["Cache/pitch/&lt;hash&gt;-&lt;range&gt;.pitch<br/>(rebuildable)"]
    CACHE --> ED["Pitch editor<br/>(bottom panel)"]
    ED -- "edits = commands (Spec 1)" --> SONG["Session file<br/>pitch edits on the take"]
    TAKE --> PLAY["Clip player<br/>VPitch PSOLA, read ahead"]
    SONG --> PLAY
    CACHE --> PLAY
    PLAY --> TRACK["Track inserts<br/>(VStrip...)"]
```

1. **Analysis.** Every take is analysed once, in the background, into a pitch curve and a list of notes. The result is saved in `Cache/` (Spec 2: rebuildable, safe to delete) under the audio file's content hash, so a copied take or a reopened song is never analysed twice.
2. **Editing.** The editor shows the notes; every change is a command (Spec 1) and is saved in the session file, never in the WAV.
3. **Playback.** The clip player shifts the pitch while it plays, using VPitch's PSOLA shifter and formant code, reading the file ahead by the shifter's latency so the tuned voice lands exactly where the take was recorded. There is no added track latency and no render wait after an edit.

## Analysis

| Step | What it does | From VPitch |
| --- | --- | --- |
| Pitch | YIN pitch detection every 1 ms over the whole take | `YinDetector` |
| Clean-up | Octave-jump repair and gap bridging, run forwards **and** backwards, since the whole file is known (the plug-in can only look back) | `PitchTracker`, extended |
| Pitch marks | The waveform peaks PSOLA places its grains on, found once and stored, so playback never has to guess them | `PsolaShifter`'s mark finder |
| Notes | The curve is cut into notes where the voice stops (unvoiced gap over 30 ms) or the pitch moves to a new note and stays there for 40 ms | New |
| Consonants | Burst positions from VPitch's transient guard, stored so playback never repeats a "t" or "k" | `PsolaShifter` transient guard |

- **When it runs.** Automatically when a pass finishes recording on a Vocal track, at low priority, so it never slows recording. Audio clips on other tracks are analysed when the pitch editor first opens them.
- **Speed target.** At least 30 times faster than real time on the owner's PC, so a 3-minute take is ready in about 6 seconds. Notes appear in the editor as they are found.
- **Voice range** comes from VPitch: Low, Mid (default) and High. Changing it re-analyses the clip.
- **Versions.** The cache file records the analysis version. When a later Campus improves the analysis, old caches are rebuilt; the user's edits stay, because they are stored by sample position, not by note number (see "What is saved").

## Where edits live

Pitch edits fix the **recording**, so on a Vocal track they belong to the **take**, not to the comp. Swiping a different take into the comp brings that take's own edits with it, and swiping back restores the first one's. Every comp segment simply plays its take as edited. On Audio tracks, the edits belong to the clip.

This is the same rule Spec 17 uses for clip gain, and the opposite of clip FX, which are creative and belong to the timeline.

## The pitch editor

A "Pitch" tab in the bottom panel, beside Step grid, Piano roll and Mixer, with the same Maximise and Restore (Spec 13). It shows the selected vocal or audio clip. Opening it: the **Tune** button on a Vocal track's header, double-click on a comp segment with Alt held, or Ctrl+Shift+T (Ctrl+Shift+P was already Punch).

```
 [Select|Split]  Key: C minor [Keep in key: on]  Voice [Mid v]   Correct [ 80% ]  Drift [  0% ]  [Tune selected]  [Reset]
 ---------------------------------------------------------------------------------------------------------------------
 Lead Vox  T3       | keys |  9.1          9.3          10.1
                    |  G4  |        ___~~~___                     <- note blob, thin line = sung pitch
 Selected note      |  F4  |                    ~__ __                 faint line = original pitch
   Note  G4 (-23 c) |  Eb4 |  ~~__ ____                            <- rows tinted like the piano roll
   Correct  80 %    |  C4  |
   Drift     0 %    |      |
   Formant  0 st    | wave |  waveform of the clip, for timing
```

| Part | What it shows |
| --- | --- |
| Rows | One per semitone, tinted by the song key exactly as in the piano roll (Spec 13): in-key rows lighter, C rows tinted |
| Note blobs | One per detected note, drawn at its average pitch, with the sung pitch curve inside it as a thin line. Width = duration |
| Original | After an edit, the original curve stays as a faint line, so the change is always visible |
| Readout | Hovering a note shows its name and how far off it is in cents |
| Comp view | On a Vocal track the editor shows the comp: each segment's notes, in its take's colour (Spec 8). Takes can be shown one at a time from the lane header |

### Gestures

Every gesture is one undo step (Spec 1).

| Gesture | Result |
| --- | --- |
| Drag a note up or down | Moves its pitch. With Keep in key on it lands on in-key notes; off, on any semitone. Alt drags freely in cents |
| Double-click a note | Pulls its centre exactly onto the nearest note (Correct 100 % for that note) |
| Split tool, or Alt-click a note | Splits it at the click, so each part can go to a different note |
| Select two touching notes, then J | Joins them into one note |
| Up / Down | Moves selected notes one scale step (Keep in key on) or one semitone |
| Ctrl + Up / Down | Moves selected notes 10 cents |
| Box-drag on empty space | Selects notes |
| Ctrl+A | Selects every note in the clip |
| Delete | Resets the selected notes to the original pitch (nothing is ever removed from the audio) |

### Per-note controls

| Control | What it does | Range | Default |
| --- | --- | --- | --- |
| Correct | How far the note's centre is pulled onto its target note. 100 % = dead on; 0 % = as sung | 0 to 100 % | 0 % until the user tunes it |
| Drift | Flattens slow wandering inside the note while keeping vibrato. 100 % = a straight line | 0 to 100 % | 0 % |
| Formant | Moves the vowel colour without moving the pitch, per note, using VPitch's formant code | -6 to +6 st | 0 |
| Transition | How fast the voice glides into this note from the one before, so a hard jump still sounds sung | 0 to 120 ms | Kept from the recording |

**Tune selected** (or Ctrl+T with notes selected) applies the toolbar's Correct and Drift amounts to the selected notes, or to every note when none is selected. This is the one-click "make it in tune" a new user reaches for first; its default of Correct 80 %, Drift 0 % keeps a natural sound. **Reset** puts the selected notes, or the whole clip, back to as sung.

Timing edits (moving or stretching a note in time) need time-stretching, which arrives with Phase 3's tempo-following audio. Phase 2 tunes pitch only.

## Playback and CPU

- Each clip with pitch edits runs one PSOLA shifter while it plays: about 1 to 2 % of one core at 48 kHz (VPitch's own measurement for one voice), plus 2 % per note with formant moved.
- Clips with no edits skip the shifter and play the file directly, bit-exact.
- Because the player reads the file ahead by the shifter's latency, tuning adds no latency to the track and needs no delay compensation (Spec 3).
- A clip can be baked to a new take with Render in place (Spec 21) when CPU runs short or the user wants to send the stem.
- Export (Spec 12) uses the same player, so the export matches playback exactly.

## VPitch as an insert

Phase 2 adds VPitch to the built-in inserts (Spec 10), compiled in like VStrip, for the live hard-tune sound and harmonies while tracking. It is not added to the default vocal chain; "Add vocal booth" (Spec 8) gets a "VPitch" tick box, unticked. Inline edits and a VPitch insert together are allowed: the insert sees the already-tuned clip.

## What is saved

Each take (or audio clip) gains a `pitch` object in the session file (Spec 2). Analysis data is not saved there; it stays in `Cache/`.

```json
"pitch": {
  "voiceRange": "mid",
  "notes": [
    { "start": 192000, "length": 21600, "targetNote": 67, "correct": 0.8, "drift": 0.0, "formant": 0.0 },
    { "start": 213600, "length": 9600, "split": true, "targetNote": 65, "correct": 1.0, "drift": 0.3 }
  ]
}
```

- Only edited notes are written. A note's `start` and `length` are in samples in the take file, so a re-analysis matches edits to notes by overlap, and a split the user made is kept as a cut point.
- `formatVersion` goes up by one and old songs migrate with no `pitch` object (Spec 2's stepwise migration).

## Work needed in the plug-in repo first

Done as a `loud-kid-audio` pull request, then a pin bump here (Spec 5), as with PR #73:

1. A `VPITCH_DSP_SOURCES` list (the plain C++17 `Source/Dsp/` files, no JUCE), so Campus can build VPitch's engine without its editor.
2. An offline analysis entry point that runs the detector and tracker over a whole buffer and returns the curve, marks and bursts.
3. A "driven" mode for `PsolaShifter` that takes pitch marks and target ratios from that analysis instead of its own live detector. VPitch's renders must stay byte-identical, as PR #73's were.

## Gate test

The Phase 2 gate is passed when at least 4 of 5 testers each tune a 3-minute lead vocal of their own in Campus to a result they would release, without opening any other tuner or app, and no tester hears a click or doubled consonant that the untuned take did not have.

## Open questions

Each has a default the build uses unless the owner changes it. Numbers run on across the Phase 2 specs, so a reply can say "3: change to ...".

- [ ] **1. Real-time pitch shifting.** Default: the clip player shifts pitch live while playing (no render wait). The alternative renders each edit to a cache file in the background.
- [ ] **2. Edits belong to the take.** Default: on Vocal tracks, pitch edits stay with the take and follow it in and out of the comp.
- [ ] **3. Analyse automatically.** Default: every vocal take is analysed in the background as soon as its pass ends; other audio only when opened in the editor.
- [ ] **4. Tune selected amounts.** Default: Correct 80 %, Drift 0 %.
- [ ] **5. Opening the editor.** Default: Tune button on the vocal track header, Ctrl+Shift+T (built; Ctrl+Shift+P is Punch), or Alt + double-click a comp segment (plain double-click still selects the clip, Spec 9).
- [ ] **6. Note splitting.** Default: a new note starts after an unvoiced gap over 30 ms, or when the pitch moves to a new note and holds it for 40 ms.
- [ ] **7. No timing edits in Phase 2.** Default: pitch only; moving notes in time waits for Phase 3 stretching.
- [ ] **8. VPitch insert.** Default: VPitch becomes a built-in insert in Phase 2, with an unticked "VPitch" box in "Add vocal booth".
- [ ] **9. Gate test.** Default: 4 of 5 testers tune a 3-minute vocal to a releasable result in Campus alone, with no new clicks or doubled consonants.

## As built (13 Dec 2026)

What the code does where it differs from, or adds to, the text above. Each is a guess the owner can change.

- **Edits are saved on the take's clip.** Since free take lanes (format 3), a take is a lane of clips, so the edits sit on the audio clip (session format 4, an optional `pitch` object: `voiceRange` and `notes`). A clip moved to another take lane, or swiped into the comp, carries its edits. Positions are in file samples, so trims and moves never shift them.
- **Shortcut is Ctrl+Shift+T**, because Ctrl+Shift+P was already Punch markers. Pressing it again closes the tab.
- **The analysis cache is a small binary file** (`Cache/pitch/<hash>-<range>.pitch`) instead of JSON: a 3-minute take is a few MB as JSON. It is rebuilt when missing or when VPitch's analysis version changes.
- **Tuning runs in the disk reader**, which already renders about 2 s ahead of the playhead, so the tuned clip adds no latency and nothing new runs on the audio thread. Export uses the same player and waits for any analysis still running.
- **Transition** defaults to 30 ms (cosine ease into each note). Gaps under 100 ms glide between notes; longer gaps return to the sung pitch.
- **Note finding:** a new note starts when the pitch moves more than 0.75 semitone and holds 40 ms; blips under 25 ms join their neighbour. A note's sung pitch is the median of its body, leaving out its first and last 30 ms (scoops and fall-offs), so a held note tunes to its centre.
- **Split** keeps both parts at least 20 ms long; **J** joins notes less than 100 ms apart.
- **VPitch insert** goes in slot 1 on a new booth, before VStrip (which moves to slot 2), when its box is ticked (owner, 21 Dec 2026).

