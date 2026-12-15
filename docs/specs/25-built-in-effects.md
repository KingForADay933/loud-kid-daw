# LKA Campus Spec 25: Built-in Effects

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

Every song can be mixed with Campus alone. Campus 1.0 ships the 22 built-in effects in the "Campus stock effects plan" (14 Dec 2026), as one family that looks and works the same way, so a user who learns one knows them all. 18 of the 22 wrap LoudKidCore modules or finished LKA plug-ins that already exist; four are small new DSP. Reverb and Delay come first, because they let new songs start with FX buses (Spec 10).

## The 1.0 set

| # | Effect | Built from | Build |
| --- | --- | --- | --- |
| 1 | Reverb | ReverbModule | Wrap |
| 2 | Delay | DelayModule (tape, digital, ping-pong, lo-fi) | Wrap |
| 3 | EQ | EqModule with Learn | Wrap |
| 4 | Compressor | CompressorModule (clean, punchy, smooth styles) | Wrap |
| 5 | Gate | GateModule (gate, expander, breath) | Wrap |
| 6 | De-esser | DeEsserModule | Wrap |
| 7 | Limiter | LimiterModule (true peak) | Wrap |
| 8 | Clipper | Honor Roll clipper stage | Wrap |
| 9 | Saturation | SaturationModule (tube, tape, console) | Wrap |
| 10 | Filter | New on LoudKidCore biquads: LP/HP/BP, LFO, envelope, tempo sync | New DSP |
| 11 | Utility | New: gain, pan, width, mono below, phase, mid/side | New DSP |
| 12 | Chorus / Double | DoublerModule + VScream chorus | Wrap |
| 13 | Duck | Campus Ducker (exists) | Exists |
| 14 | VPitch (live) | VPitch plug-in as an insert (exists, Spec 14) | Exists |
| 15 | VScream | VScream plug-in | Exists |
| 16 | Hall Monitor | Hall Monitor plug-in | Exists |
| 17 | Pocket Protector | Pocket Protector plug-in (meter) | Exists |
| 18 | Meter | Honor Roll loudness + new spectrum view | Wrap |
| 19 | Multiband | Honor Roll multiband stage | Wrap |
| 20 | Lo-fi | New: bit and rate reduction, noise, wobble | New DSP |
| 21 | Phaser / Flanger | VScream Mod pedal code | Wrap |
| 22 | Transient | New: attack and sustain shaper | New DSP |

1 to 14 are the plan's must-haves and gate 1.0; 15 to 22 ship in 1.0 if ready and otherwise in the first 1.x builds (question 79). VScream, Hall Monitor and Pocket Protector ship free inside Campus and stay on sale as standalone plug-ins (owner, 14 Dec 2026).

## One family

- **Shell.** Every built-in effect uses one LkaLook frame: name and preset bar on top (preset menu, Save, A/B, Compare), a **Simple / Advanced** switch, bypass, and an output meter. Simple shows three to five big controls; Advanced shows everything the module has.
- **Plain names** for utilities (Reverb, EQ), brand names only for signature tools (stock effects plan rule).
- **Presets.** Each effect ships factory presets made by LKA (no rival's names or values, clean-room rule). User presets save as readable `.lkapreset` JSON in `Documents/Loud Kid Audio/Campus/Presets/<Effect>/`, shared with Spec 27's chain presets and the sound browser (Spec 20 indexes them).
- **Same insert path** as VStrip, Assembly and Honor Roll today: compiled in as internal processors, saved as readable parameter maps (Spec 2), automatable by name (Spec 18), with latency reported for delay compensation (Spec 3).
- **Modules first.** A new effect starts as a LoudKidCore module in the plug-in repo, so it can also feed VStrip, racks (Spec 27) and the paid single-module line.

## Picking an effect

The insert slot's picker (Spec 11) lists built-ins first, grouped (Vocal, Dynamics, EQ and Filter, Space, Character, Utility, Meters), then VST3 and CLAP plug-ins. Typing filters. Favourites and Recent sit at the top, as the REA list proposed (row 8). Dragging an effect from the sound browser's Effects folder onto a strip works too.

## FX buses in new songs

Once Reverb and Delay exist, Spec 10's rule changes: new songs start with two FX buses, **A Reverb** (Reverb, "Vocal Plate" preset) and **B Delay** (Delay, "Quarter Throw" preset, tempo synced), with send knobs on every strip at -inf dB. "Add vocal booth" sets the new vocal's sends to -18 dB on A and -inf on B.

## Work needed in the plug-in repo first

In `loud-kid-audio`: source lists for each module so Campus can build single-module wrappers (the same pattern as `VPITCH_DSP_SOURCES`); the four new DSP modules; factory presets as generated source. One PR per batch of effects, Reverb and Delay first.

## Open questions

- [ ] **78. The 22-effect list.** Default: as in the stock effects plan (owner has not yet approved the list itself).
- [ ] **79. What gates 1.0.** Default: effects 1 to 14 gate 1.0; 15 to 22 ship when ready.
- [ ] **80. FX buses in new songs.** Default: A Reverb and B Delay, sends at -inf; new vocals get -18 dB to A.
- [ ] **81. Simple / Advanced.** Default: every built-in opens in Simple.
- [ ] **82. Preset files.** Default: readable `.lkapreset` JSON in Documents/Loud Kid Audio/Campus/Presets.
