# LKA Campus Spec 26: Built-in Instruments and Note Generators

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

A user can play pads, plucks, keys and drums without owning a single plug-in. The stock effects plan lists seven v1.0 generators. Three already exist: Talent Show (Spec 7), the gliding **808** (`lka.808`, PR 38) and **Rolls**, which the owner made a step-grid feature (14 Dec 2026, built in PR 38). This spec covers the other four: **Synth**, **Keys**, **Drum Synth** and **Arp**.

## Shared rules

- Each is a built-in instrument compiled in, picked from Add track > Instrument and from the mixer's instrument slot (PR 44), saved as a readable parameter map (Spec 2) and automatable by name (Spec 18).
- They use the same LkaLook shell, Simple / Advanced switch and `.lkapreset` presets as the built-in effects (Spec 25).
- Clean-room: sounds come from LKA's own listening, no rival's patches, wavetables or preset names. Factory presets are made by LKA.
- All four follow the song key where it matters (Arp, and the Synth and Keys preset browser's "in key" demo notes).
- Polyphony and voice stealing: 16 voices default per instance, oldest note stolen first; Keys allows 32.

## Synth

A subtractive poly synth for pads, plucks and leads.

| Section | Controls |
| --- | --- |
| Oscillators | 2 oscillators (saw, square with width, triangle, sine), each with octave, semitone, fine, level; a sub (one octave down, sine or square) and noise |
| Unison | 1 to 7 voices with detune and stereo spread |
| Filter | Low-pass 12 and 24 dB, high-pass, band-pass; cutoff, resonance, drive, key tracking |
| Envelopes | Amp and filter ADSR, filter envelope amount |
| LFO | One LFO (sine, triangle, square, sample-and-hold), tempo sync, routed to pitch, cutoff, width or level |
| Glide | Off, or 0 to 500 ms with a Legato switch, matching the 808's glide behaviour |
| Simple view | Tone, Space (built-in reverb send), Attack, Release, Width |

Factory presets: 24 (8 pads, 8 plucks, 8 leads), aimed at trap, R&B and boom-bap.

## Keys

A modelled electric piano and a simple piano (owner, 14 Dec 2026: modelled first, sampled piano later).

| Control | What it does |
| --- | --- |
| Model | Electric (tine), Electric (reed), Simple Piano |
| Tone, Hardness | Bell and bark of the hammer |
| Velocity curve | Soft, Normal, Hard |
| Tremolo | Rate (tempo sync option) and depth, stereo or mono |
| Sustain pedal | From the MIDI pedal (Spec 16) or a step-grid note length |

Factory presets: 12.

## Drum Synth

Kick, snare, clap and hat synthesis with knobs, so the sounds the starter-kit scripts make offline (Spec 7) are playable and tweakable. It plays as a Talent Show-style pad instrument: one step-grid row per voice, each with its own mixer channel when the kit is split (PR 42).

| Voice | Main controls |
| --- | --- |
| Kick | Pitch, pitch drop, punch, decay, click, drive |
| Snare | Tone pitch, tone/noise mix, snap, decay |
| Clap | Spread, layers, decay, tone |
| Hat (closed and open) | Tone, metal, decay; open hat is choked by closed hat |
| Perc | Pitch, tone, decay (rim, tom, bell) |

New songs keep the Talent Show starter kit; Drum Synth is offered as a kit in the sound browser and Add track menu.

## Arp

A note generator that sits before an instrument: Add > Arp in the instrument slot's menu, or right-click a note row > Arp.

| Control | Range | Default |
| --- | --- | --- |
| Pattern | Up, Down, Up-Down, Random, As played, Chord | Up |
| Rate | 1/4 to 1/32, triplets and dotted, tempo synced | 1/16 |
| Octaves | 1 to 4 | 1 |
| Gate | 10 % to 200 % | 80 % |
| Swing | 0 to 100 % (same meaning as the step grid) | Pattern's swing |
| Latch | Keeps playing after keys are released | Off |
| Follow key | Fills gaps from the song scale when Octaves > 1 | On |

The Arp runs on the step grid's and piano roll's notes as they play, and on live MIDI input. **Print to pattern** turns its output into plain notes in a pattern (one undo step), so the result can be edited.

## Work needed in the plug-in repo first

Synth, Keys and Drum Synth DSP as LoudKidCore modules (oscillators, filters and envelopes shared with the 808 where it makes sense). Arp is Campus-only model and engine code.

## Open questions

- [ ] **83. The four new generators.** Default: Synth, Keys, Drum Synth and Arp, as in the stock effects plan.
- [ ] **84. Voices.** Default: 16 per instance (Keys 32), oldest note stolen.
- [ ] **85. Factory presets.** Default: Synth 24, Keys 12, Drum Synth 6 kits.
- [ ] **86. New-song kit.** Default: the Talent Show starter kit stays; Drum Synth is optional.
- [ ] **87. Arp placement.** Default: a note effect before the instrument, with Print to pattern.
