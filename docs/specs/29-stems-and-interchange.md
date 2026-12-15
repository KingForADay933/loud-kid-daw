# LKA Campus Spec 29: Stems and Session Interchange

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

A song made in Campus can leave Campus: as stems for a mix engineer, a collaborator or a sync library, and as an arrangement file another DAW can open with its clips, notes and automation in place. Spec 12 exports the stereo mix only and names stems and interchange as Phase 3 (design plan: "Export: stereo mix, stems, and an open session interchange format").

The owner is asked which arrangement formats to support. This spec writes up the recommended answer, **stems plus DAWproject**; question 98 records the choice. AAF, for Pro Tools sessions, is described at the end as an option.

## Stems

The export panel (Spec 12) gains a **What** switch: Mix (today), Stems, or Mix and stems.

| Setting | Choices | Default |
| --- | --- | --- |
| Stems of | Every track; every bus (groups and FX buses); selected tracks | Every track |
| Include FX returns | Each stem carries its own reverb and delay sends (so stems sum to the mix) / dry stems plus separate FX stems | Separate FX stems |
| Through the mix bus and master | Off (stems are pre-Assembly, pre-Honor Roll) / On | Off |
| Format | WAV 24-bit or 32-bit float, at the song's rate; optional MP3 320 for previews | WAV 24-bit |
| Range | Whole song, loop range, Ctrl-drag range | Whole song |
| Start | Every stem starts at bar 1 beat 1 (or the range start), same length, so they line up in any DAW | Always |

- Muted tracks are skipped; tracks with nothing in range are skipped with a note in the report.
- Files go to `Exports/<Song> stems <date>/`, named `<nn> <Track>.wav` in track order, plus a `README.txt` with tempo, key, sample rate and the tempo map if it changes.
- **Sum check.** When stems are dry and Through the mix bus is off, Campus sums the stems and compares them with a mix export of the same range; the report shows the difference (it should be below -90 dB). This catches sends or sidechains that leak across stems.
- Stems are rendered by the same offline worker as export and Render in place (Specs 12 and 21), all in one pass.

## DAWproject

[DAWproject](https://github.com/bitwig/dawproject) is an open, MIT-licensed exchange format (a zip with XML and audio) read and written by Bitwig Studio, Studio One, Cubase and others. It fits Campus's open, readable session file.

**File > Export > DAWproject** writes `Exports/<Song>.dawproject` with:

| Campus | Written as |
| --- | --- |
| Tracks, buses, FX buses, master | Tracks and channels, with volume, pan, mute, sends |
| Pattern clips | MIDI clips with their notes (each pattern clip written out as notes, since other DAWs have no shared pattern pool) |
| Audio clips, takes, comps | Audio clips; a comp is written as the clips it plays, with fades. Take lanes are written as muted lanes where the format allows |
| Clip gain, fades, crossfades | Clip gain points, fades |
| Warped clips (Spec 23) | Warp markers |
| Tempo and time-signature maps | Tempo and signature automation |
| Automation (Spec 18) | Automation on volume, pan, sends and plug-in parameters |
| VST3 and CLAP plug-ins | Plug-in state, embedded |
| Built-in effects | EQ, Compressor, Gate and Limiter map to the format's generic devices where the settings fit; everything else (VStrip, Honor Roll, VPitch...) is **printed**: the track's audio is rendered with its built-ins so the sound survives, and the unprinted audio rides along as a muted lane |
| VPitch edits | Printed into the audio (other DAWs can't play them) |
| Scenes (Spec 22) | Clip launcher clips and scenes |

**File > Import > DAWproject** reads the same things back: tracks, clips, notes, audio, tempo, automation and third-party plug-ins. Other DAWs' own devices come in as missing inserts (audio passes dry, as Spec 2's missing-plug-in rule), named so the user can replace them.

A round-trip test (Campus > DAWproject > Campus) on the demo songs is part of the build: clip positions, notes and automation must match exactly.

## Option: AAF for Pro Tools

Pro Tools does not read DAWproject. If the owner wants arrangements to open in Pro Tools, **File > Export > AAF** writes audio clips (every track printed to audio, MIDI rendered), clip positions, fades and clip gain, with audio as separate WAVs. AAF carries no plug-ins, automation beyond volume, or MIDI. It is a larger build than DAWproject and has no open reference library in C++ that fits AGPL cleanly, so the recommended default is to leave it for 1.x and rely on stems for Pro Tools.

## Open questions

- [ ] **98. Arrangement formats.** Default: stems plus DAWproject; AAF after 1.0 (owner asked on a decision card, 15 Dec 2026).
- [ ] **99. FX in stems.** Default: dry stems plus separate FX-bus stems.
- [ ] **100. Mix bus and master on stems.** Default: off.
- [ ] **101. Built-ins in DAWproject.** Default: print tracks whose built-ins don't map, with the dry audio kept as a muted lane.
- [ ] **102. Stem format.** Default: 24-bit WAV, every stem from bar 1, same length.
