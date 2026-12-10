# LKA Campus Spec 12: WAV Export

Status: draft for owner review, 10 Dec 2026. Phase 1 spec; no code until approved.

## Goal

One click turns the song into a mastered stereo WAV that matches what the user heard, with its loudness and true peak shown at the end. Phase 1 exports the stereo mix only; stems and the interchange format are Phase 3 (design plan). This is the last step of Phase 1's gate: one full song made in the app alone.

## The export panel

File > Export (Ctrl+E) opens one panel. Pressing **Export** with nothing changed gives the right file for most users.

| Field | Choices | Default |
| --- | --- | --- |
| Range | Whole song / Loop range / Selection | Whole song |
| What | Master (after Honor Roll) / Mix only (before the master's inserts) | Master |
| Format | WAV 16-bit / 24-bit / 32-bit float | 24-bit |
| Sample rate | The song's rate (44.1 or 48 kHz) | The song's rate |
| Dither | On / Off, used only for 16- and 24-bit | On |
| Tail | Auto / Off / a fixed number of seconds | Auto |
| Speed | Faster than real time / Real time | Faster than real time |
| File | Name and folder | `Exports/<Song name> (Master).wav` in the song folder |
| After export | Show in folder (tick box) | Ticked |

- **Whole song** runs from bar 1 to the end of the last clip, plus the tail.
- **Mix only** is for sending to a mastering engineer: it renders everything feeding the master (so Assembly is included) but skips the master's own inserts and names the file `<Song name> (Mix).wav`.
- **Tail Auto** keeps rendering after the end until the output stays below -90 dBFS for 1 second, up to 10 seconds, so reverb and delay tails are not cut.
- **Dither** is TPDF dither applied once, at the very end, when going below 32-bit float.
- **No normalising.** The level is what Honor Roll makes it; export never changes it.
- **Names.** Characters Windows forbids are replaced; an existing file is never overwritten without asking.

## How a render works

Export uses the same playback graph as playback, built by the graph builder (Spec 3) and run on the render worker instead of the audio device, so the file matches what the user heard.

1. The graph builder makes an export copy of the current graph at the song's sample rate, with a block size of 512 samples.
2. Every plug-in, built-in or VST3, is told it is rendering offline (Spec 11).
3. **Pre-roll for state.** Rendering starts 2 seconds before the range start with output discarded, so compressors, Assembly's and Honor Roll's level detectors, and reverbs are already settled when the file starts. The end of that pre-roll is aligned to the range start.
4. **Delay compensation.** The total output latency (Honor Roll's 857 samples and the rest) is rendered past the end and trimmed from the start, so the first sample of the file is the first sample of the song.
5. The worker writes the file in chunks; a progress bar shows the time remaining, with Cancel. Cancel deletes the partial file.
6. Recording, monitoring, the metronome and the cue bus are never in an export. Muted and soloed tracks export as they are heard.

**Real time** plays the export through the live engine at normal speed, for the rare plug-in that only works in real time. Playback is heard while it renders.

## The loudness report

When the export finishes, a short report shows what was written, measured from the file itself with LoudKidCore's BS.1770 loudness and true-peak meters.

| Line | Example |
| --- | --- |
| File | `Exports/Late Night (Master).wav`, 24-bit, 48 kHz, 3:12 |
| Integrated loudness | -9.1 LUFS |
| True peak | -1.0 dBTP |
| Loudness range | 5.2 LU |
| Note | Shown only when needed: "True peak is above -1 dBTP; some streaming services may turn this down with distortion" |

The report does not judge loudness targets; Honor Roll's own meters and targets do that while mixing. A "Copy" button copies the report as text.

## What is saved

Export settings (range, what, format, dither, tail, folder) are saved with the song, so the next export of the same song is one click. `Exports/` is a new folder in the song folder; Spec 2's table gains one row: `Exports/` holds exported mixes and is safe to delete. It is never touched by "Clean up unused audio".

## Open questions

Each has a default the build uses unless the owner changes it.

- [ ] **Default format.** Default: 24-bit WAV at the song's sample rate, with dither on.
- [ ] **Where exports go.** Default: an `Exports/` folder inside the song folder (adds one row to Spec 2's folder table).
- [ ] **Tail.** Default: Auto, until -90 dBFS for 1 second, at most 10 seconds.
- [ ] **Pre-roll for state.** Default: 2 seconds rendered and thrown away before the range.
- [ ] **Mix-only export.** Default: offered, rendering everything feeding the master without the master's inserts.
- [ ] **MP3 export.** Default: not in Phase 1; WAV only.
