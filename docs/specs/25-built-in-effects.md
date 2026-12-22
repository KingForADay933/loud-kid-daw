# LKA Campus Spec 25: Built-in Effects

Status: approved 15 Dec 2026 (PR 46). Character modes added 21 Dec 2026 at the owner's request; that section is a draft for owner review.

## Goal

Every song can be mixed with Campus alone. Campus 1.0 ships the 22 built-in effects in the "Campus stock effects plan" (14 Dec 2026), as one family that looks and works the same way, so a user who learns one knows them all. 18 of the 22 wrap LoudKidCore modules or finished LKA plug-ins that already exist; four are small new DSP. Reverb and Delay come first, because they let new songs start with FX buses (Spec 10).

## The 1.0 set

| # | Effect | Built from | Build |
| --- | --- | --- | --- |
| 1 | Reverb | ReverbModule | Wrap |
| 2 | Delay | DelayModule | Wrap |
| 3 | EQ | EqModule with Learn | Wrap |
| 4 | Compressor | CompressorModule | Wrap |
| 5 | Gate | GateModule | Wrap |
| 6 | De-esser | DeEsserModule | Wrap |
| 7 | Limiter | LimiterModule (true peak) | Wrap |
| 8 | Clipper | Honor Roll clipper stage | Wrap |
| 9 | Saturation | SaturationModule | Wrap |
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

## Character modes

Most effects have a **Mode** switch, so one effect covers the sounds users would otherwise buy several plug-ins for: a fast FET-style compressor for aggressive vocals, a slow opto-style one for smooth leveling, a warm tube-style one for colour (owner, 21 Dec 2026). 16 of the 22 effects get modes, 68 in all. 36 already exist in LoudKidCore or LKA plug-ins; 32 are new.

| # | Effect | Modes (new in italics) | What the modes are for |
| --- | --- | --- | --- |
| 1 | Reverb | Plate, Hall, Room, Spring, *Chamber*, *Ambience*, *Vintage Digital* | Plate for vocals, Hall for pads, Room and Ambience for drums and dry-sounding space, Chamber in between, Spring for character, Vintage Digital for a grainy, lo-res tail |
| 2 | Delay | Tape, Digital, Ping-Pong, Lo-fi, *Analog*, *Dub*, *Reverse* | Analog: darker repeats that soften as they fade, with gentle wobble. Dub: feedback through a sweepable filter that can build without running away. Reverse: each repeat plays backward, for vocal swells |
| 3 | EQ | Clean, *Console*, *Passive*, *Linear Phase* | Clean: exact, no colour. Console: bandwidth narrows as gain rises, with light saturation. Passive: broad, gentle shelves where boost and cut on the same band interact, with a warm output stage. Linear Phase: no phase shift, for mastering (adds latency) |
| 4 | Compressor | Clean, FET, Opto, Smooth, Glue, Crush, *Tube* | Clean (VCA): neutral. FET: fast, aggressive, bright, for rap vocals and drums. Opto: slow, program-dependent leveling with a warm output stage. Smooth: two-stage auto release. Glue: gentle bus compression whose detector listens to its own output (from Honor Roll). Crush: extreme squash for parallel use (from VStrip). Tube: ratio rises with level, thick and warm |
| 5 | Gate | Gate, Expander, Breath | As in VStrip; no new modes |
| 6 | De-esser | Split, Wide, *Band* | Band: a narrow dynamic cut at the ess frequency only, for bright singers where Split dulls the top |
| 7 | Limiter | Clean, Soft Clip, Master, *Punchy* | Master: Honor Roll's limiter with auto release. Punchy: fast release that keeps drum hits |
| 8 | Clipper | Hard, Soft, *Warm* | Warm: an uneven curve that adds even harmonics, for 808s and drum buses |
| 9 | Saturation | Tube, Tape, Console, *Transformer*, *Transistor* | Transformer: adds weight to the low end and leaves the top clean. Transistor: crisp odd harmonics that help an 808 come through on phones |
| 10 | Filter | *Clean*, *Ladder*, *Vowel* | Clean: transparent sweeps. Ladder: 24 dB per octave, resonant, warm, can self-oscillate. Vowel: talking "ah-ee-oo" sweeps |
| 12 | Chorus / Double | Double, Quad, Wide, Chorus, *Ensemble*, *Vibrato* | Ensemble: many-voice lush chorus for pads. Vibrato: pitch wobble only, no dry signal |
| 13 | Duck | Sidechain, *Pump* | Pump: a tempo-synced ducking shape with no sidechain needed |
| 19 | Multiband | Down, *Up*, *Both* | Up: lifts quiet detail per band. Both: up and down together for dense, loud textures |
| 20 | Lo-fi | *Bitcrush*, *Sampler*, *Tape*, *Vinyl*, *Phone* | Bitcrush: harsh bit and rate reduction. Sampler: the soft grit of early 12-bit samplers. Tape: hiss and wobble. Vinyl: crackle and slow warble. Phone: band-limited and boxy |
| 21 | Phaser / Flanger | Phaser, Flanger, *Jet* | Jet: through-zero flanging, for sweeps that fully cancel |
| 22 | Transient | *Full*, *Low*, *High* | Low works only below about 150 Hz (808 and kick thump). High works only above about 2 kHz (snare snap and hat click) |

Utility, Meter, VPitch, VScream, Hall Monitor and Pocket Protector keep their own controls and have no Mode switch.

**Rules for modes**

- **Where the switch is.** Mode sits at the top of the shell, beside the preset bar, in both Simple and Advanced, so it is the first choice a user sees.
- **Switching keeps settings.** Controls that mean the same thing in both modes keep their values. The change goes through the module's short dip (`EffectBlock::addSwitch`), so it never clicks. Undo covers a mode change.
- **Mode-only controls.** Advanced shows only the controls the current mode uses. Compressor also gets a **Color** control in every mode (output-stage harmonics, 0 to 100 %); its default is 0 in Clean, about 30 in Opto and Tube, and in between for the rest. Defaults are guesses, to be tuned by ear.
- **Presets per mode.** Each mode ships at least two factory presets, named after what they do ("Rap Lead FET", "Smooth Opto Leveler"). A preset stores its mode.
- **Clean-room names.** Mode names describe a circuit type or what the mode does (FET, Opto, Tube, Tape, Ladder). They never name a product, model number, brand or artist, in the UI, presets, docs or code. Settings come from LKA's own listening, never from matching a product.
- **Modules first.** New modes go into the LoudKidCore module (for example Tube in `ProfileCompressor`), so VStrip, racks and the single-module line can get them too. (22 Dec 2026: VStrip still shows its first four Reverb and Delay modes, because other DAWs save an automated mode as a fraction of the list and a longer list would shift it.) Old VStrip sessions must load unchanged: new modes append to the end of each mode list.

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

In `loud-kid-audio`: source lists for each module so Campus can build single-module wrappers (the same pattern as `VPITCH_DSP_SOURCES`); the four new DSP modules; the 32 new character modes, added to their modules; factory presets as generated source. One PR per batch of effects, Reverb and Delay first.

## Open questions

- [ ] **78. The 22-effect list.** Default: as in the stock effects plan (owner has not yet approved the list itself).
- [ ] **79. What gates 1.0.** Default: effects 1 to 14 gate 1.0; 15 to 22 ship when ready.
- [ ] **80. FX buses in new songs.** Default: A Reverb and B Delay, sends at -inf; new vocals get -18 dB to A.
- [ ] **81. Simple / Advanced.** Default: every built-in opens in Simple.
- [ ] **82. Preset files.** Default: readable `.lkapreset` JSON in Documents/Loud Kid Audio/Campus/Presets.
- [ ] **121. Modes ship with their effect.** Default: every mode in the table ships with its effect, so a must-have effect is not done until its modes are; existing modes are wired first.
- [ ] **122. Compressor Color control.** Default: on every mode, 0 % in Clean, about 30 % in Opto and Tube.
- [ ] **123. Mode list.** Default: the 68 modes in the Character modes table.
