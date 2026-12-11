# LKA Campus Spec 7: Talent Show as the Built-in Instrument

Status: draft for owner review, 10 Dec 2026. Phase 1 spec; no code until approved.

## Goal

Talent Show, the Loud Kid chopping sampler, is Campus's built-in instrument: it plays the starter kit, any sample dropped on the step grid, and chops of a song. It is compiled into Campus as an internal processor, like VStrip, Assembly and Honor Roll (Spec 10), not loaded as a VST3. This spec says what Talent Show must gain for that job, how Campus drives it, and what the starter kit is.

## What Talent Show can do today, and the gap

Talent Show v0.2.0 (in `loud-kid-audio`, `plugins/TalentShow`) loads one song, cuts it into chops, and plays chop *n* from pad *n* (64 pads, 32 voices, choke groups, 8 group outputs, pitch that keeps length). That is the right engine, but a drum kit is many separate files, and an 808 line needs one sound played at many notes. Two additions close the gap:

| Addition | What it means | Why Campus needs it |
| --- | --- | --- |
| **Pad sources** | Any pad can play its own file instead of a chop of the song. A kit is 64 pads, each with its own sample | Starter kit, dropped samples, user kits |
| **Chromatic pads** | A pad can be played across the keyboard: an incoming note pitches its sample relative to the pad's root note | 808 lines and keys on Spec 6's note rows; slide between notes |

Both are useful in the plug-in too (the "kits/presets" milestone in its README), so they are built in `loud-kid-audio` first, released in a Talent Show version with its usual tests and clips, and Campus picks them up with a pin bump (Spec 5). Existing Talent Show sessions in FL Studio must load and sound the same (AGENTS.md rule 5): a pad with no source of its own keeps playing its chop, exactly as now.

## Pad sources

- A pad's source is either **Chop** (today's behaviour) or **File** (its own sample).
- File pads keep every pad setting Talent Show already has: gain, pan, pitch, attack, release, mode (One-shot, Gate, Loop), reverse, output, choke group.
- Short files (under 10 seconds, so every kit sound) are loaded whole into memory, matching Spec 3's rule for one-shots. Longer ones are allowed and stream like a chop of the song.
- A kit with no song loaded is valid: the waveform area shows the selected pad's file instead.
- In Campus, every file a pad uses is copied into the song's `Audio/` folder (Spec 2), including starter kit sounds, so a song folder always opens complete on the other PC.

## Chromatic pads

A chromatic pad answers every note in a range instead of only its own pad note. Its sample has a root note (C by default; the starter 808 and keys are tuned to their root).

| Setting | Values | Default |
| --- | --- | --- |
| Chromatic | Off / On | Off (On for the starter 808 and Keys pads) |
| Root note | Any note | C (the starter kit sets each sound's real root) |
| Pitch method | Turntable (pitch and speed together) or Keep length | Turntable |
| Voices | Mono (one note at a time, with slide) or Poly | Mono for 808, Poly for Keys |
| Slide time | 10 to 500 ms | 60 ms |

- **Turntable by default for chromatic pads.** Keep length renders each pitch offline (Talent Show v0.2), which suits a chop moved once, not a melody that changes every step. Varispeed is how 808s are usually pitched, and it is free on the audio thread. Keep length stays available for pads where the length matters.
- **Mono with slide** is what makes 808 glides from Spec 6's "slide to next note" step flag: the held voice bends to the new note over the slide time instead of retriggering.
- Pads played through the step grid send MIDI notes. In the plug-in, a chromatic pad listens to a MIDI channel of its own (pads still answer notes 36 to 99 on channel 1 as now), so FL Studio users get chromatic play without breaking old projects. The exact channel scheme is settled in Talent Show's own spec update.

## How Campus drives Talent Show

Campus talks to Talent Show the same way a DAW does: audio out and MIDI in. Nothing in the sampler engine knows it is inside Campus.

```mermaid
flowchart LR
    GRID["Step grid rows<br/>(Spec 6)"] -- "MIDI notes<br/>(pad note or chromatic note)" --> TS["Talent Show<br/>(internal processor)"]
    KEYS["MIDI keyboard<br/>(armed track)"] -- "live notes" --> TS
    TS -- "Main out" --> STRIP["Kit track strip"]
    TS -- "Group outs 1-8" --> SUB["Optional per-group strips"]
    STRIP --> BUS["Mix bus (Assembly)"]
    SUB --> BUS
```

- **One Talent Show per Instrument track.** The starter "Kit" track has one. Adding another Instrument track with Talent Show starts an empty kit.
- **Grid rows to pads.** A hit row sends its pad's note; a note row on a chromatic pad sends the step's note on that pad's channel (Spec 6).
- **Outputs.** Everything plays on Main by default, so a kit is one mixer strip. "Split kit to strips" in the track menu turns on Talent Show's group outputs and gives each group its own strip (Spec 10), so the 808 can have its own fader and inserts.
- **Editor.** Talent Show's own window opens docked over the bottom panel (double-click a grid row name or the track's instrument slot). Campus does not redraw it.
- **Latency and threading.** Talent Show reports zero latency and already follows Spec 3's audio-thread rules (no allocation or locks; the song arrives through a hazard pointer). Keep length renders keep running on Talent Show's own background thread.

## Saving

Talent Show's state is saved as a readable `extra` object on its insert (Spec 2), never as its binary plug-in state: pad source and file (an audio-pool id), root note, chromatic settings, and the per-pad settings, keyed by pad name (`A1` to `D16`). Its two automatable parameters (`master_gain`, `velocity`) go in `params`. When Talent Show adds a setting, the `stateVersion` goes up and old songs migrate, as Spec 2 requires.

## The starter kit

The starter kit is a small set of Loud Kid's own sounds that ships inside Campus and loads in every new song. It must be clean-room and free to use in released music, because a beat made in a free app has to be releasable.

| Pad | Sound | Row type | Variations shipped |
| --- | --- | --- | --- |
| A1 | Kick | Hit | 4 |
| A2 | Snare | Hit | 4 |
| A3 | Clap | Hit | 3 |
| A4 | Closed hat (chokes open hat) | Hit | 3 |
| A5 | Open hat | Hit | 2 |
| A6 | Perc (rim, shaker, tom) | Hit | 4 |
| A7 | 808 (chromatic, mono, slide) | Note | 3 (short, long, distorted) |
| A8 | Keys (chromatic, poly) | Note | 3 (electric piano, pluck, pad) |

- The first variation of each loads on the pad. Right-click a grid row and pick "Change sound" to swap to another variation or any file.
- **How the sounds are made.** Drums, 808s and keys are synthesised by our own scripts in the repo (oscillators, noise, envelopes, our own saturation) and rendered to WAV, so every sound can be rebuilt and nobody else's samples are involved (AGENTS.md rule 8). Recorded one-shots by the owner can join the kit later.
- **Format and size.** 48 kHz, 24-bit WAV, mono except the keys pad, about 26 files and under 10 MB.
- **Licence.** The kit files are released under CC0 (no rights reserved), separately from the app's AGPLv3, so beats made with them can be sold and released with no credit or fee. The README in the kit folder says so in one paragraph.

## Open questions

Each has a default the build uses unless the owner changes it.

- [ ] **Where the new Talent Show features are built.** Default: in `loud-kid-audio` as a Talent Show release (pad sources, chromatic pads), then pinned into Campus. Old FL Studio sessions stay identical.
- [ ] **Chromatic pitch method.** Default: Turntable (pitch and speed together), with Keep length as an option per pad.
- [ ] **808 slide time.** Default: 60 ms, mono voice.
- [ ] **Starter kit contents.** Default: the eight pads above, 26 sounds in all.
- [ ] **Starter kit made by our own synthesis scripts.** Default: yes, so the kit is clean-room and rebuildable. Owner-recorded sounds can be added later.
- [ ] **Starter kit licence.** Default: CC0, so users can release beats made with it freely.
- [ ] **Kit on one strip by default.** Default: yes; "Split kit to strips" gives each group output its own strip.
