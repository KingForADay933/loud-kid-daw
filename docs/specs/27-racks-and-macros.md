# LKA Campus Spec 27: Racks, Macros and Track Templates

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

A good chain should be one thing to load, one thing to save, and three or four knobs to tweak. A **rack** folds any insert chain into a single insert slot with up to 8 macro knobs (the design plan's example: Tune, Grit, Air). Saved racks and **track templates** turn a user's best vocal chain into a one-click start for every song. The stock effects plan asks for racks before most of its wave 2.0, because racks multiply every effect.

## Making a rack

- Select two or more inserts on a strip (Ctrl-click) and press **Ctrl+G** in the mixer, or right-click > Group into rack. The inserts become one slot named "Rack", which opens to show the chain inside. Ungroup puts them back. One undo step each.
- An empty rack can be added from the insert picker (Built-in > Rack).
- A rack can hold built-ins, VST3 and CLAP plug-ins, and other racks (two levels deep).

## Inside a rack

```
 Rack: Vox Air                                        [Macros v]  [Chains v]  [Save rack]
 ----------------------------------------------------------------------------------------
  Macros:   ( Tune )  ( Grit )  ( Air )  ( Space )
 ----------------------------------------------------------------------------------------
  Chain 1  Main     VPitch -> VStrip -> EQ                      Mix 100 %   [M][S]
  Chain 2  Parallel Saturation -> Compressor                    Mix  35 %   [M][S]
```

- **Chains.** A rack starts as one serial chain. "Add chain" makes a parallel chain fed from the same input; chains are summed with their own Mix level, mute and solo. Up to 4 chains.
- **Dry/wet** for the whole rack.
- **Latency.** The rack reports the longest chain's latency and pads shorter chains, so parallel chains stay aligned (Spec 3's delay compensation).

## Macros

- Up to 8 macro knobs per rack, each 0 to 100 %. Right-click any parameter of any insert inside the rack > **Map to macro**, or drag a macro onto a control.
- One macro can drive many parameters; each mapping has its own min, max and curve (the curve dot from Spec 18), and can be reversed.
- Macros are what the rack shows when folded, in the mixer strip and in the track header's hover panel, so a mapped Grit is one knob away from the timeline.
- Macros are automatable like any parameter (Spec 18) and can be mapped to MIDI controllers with **MIDI Learn** (right-click > Learn, move a knob).
- **Randomize** (Ctrl+R in the rack) moves every macro to a random value, one undo step, for happy accidents.

## Saving and loading

- **Save rack** writes a `.lkarack` file (readable JSON: the chain, every built-in's parameter map, macro mappings; VST3 and CLAP state as base64 blobs) into `Documents/Loud Kid Audio/Campus/Racks/`. The sound browser (Spec 20) lists racks with their tags; drag one onto a strip.
- A rack that holds a missing third-party plug-in still loads; the missing slot passes audio dry, as in Spec 2.
- **Factory racks** made by LKA from built-ins only, for example "Trap Vox Air", "Boom-bap Drum Bus", "808 Weight".

## Track templates

- Right-click a track header > **Save as track template**: saves the track type, its inserts (racks included), sends, colour, input, VStrip preset and, for instrument tracks, the instrument and its pattern rows (without notes).
- Add track menus list templates under "From template". The vocal booth panel (Spec 8) offers templates in its preset list.
- **Song templates.** File > Save as song template saves the whole song without audio or notes (tracks, buses, mixer, tempo, key). File > New offers "Empty", "Starter kit" (today's default) and the user's templates, and one can be set as the default for new songs. FL's default template (seen in the REA pass) is the model for this.

## What is saved

New insert kind `rack` with `chains: [{ name, mix, mute, solo, inserts: [...] }]`, `macros: [{ name, value, mappings: [{ insertId, paramId, min, max, curve }] }]`. Track templates are `.lkatrack`, song templates are ordinary `.campus` folders in `Templates/`. `formatVersion` goes up by one.

## Open questions

- [ ] **88. Group key.** Default: Ctrl+G in the mixer with inserts selected (on the timeline Ctrl+G stays the group bus, behavior study S3).
- [ ] **89. Macro count.** Default: up to 8 per rack.
- [ ] **90. Parallel chains.** Default: up to 4 chains, summed, latency aligned.
- [ ] **91. Nesting.** Default: racks inside racks, two levels.
- [ ] **92. Song templates.** Default: New offers Empty, Starter kit and saved templates; the user can set the default.
