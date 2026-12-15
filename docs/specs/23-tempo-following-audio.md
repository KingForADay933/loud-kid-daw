# LKA Campus Spec 23: Tempo Changes and Tempo-Following Audio

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

Drop in a 92 BPM loop, a sample pack phrase or an MP3 beat, and it plays at the song's tempo and stays in time when the tempo changes. Recorded vocals do the opposite: they never stretch unless the user asks, because a stretched vocal sounds worse than a vocal that was simply sung at the right tempo. The design plan row is "Tempo-following audio, with recorded vocals unwarped by default".

This spec also lets a song change tempo and time signature partway through, which Spec 1 kept to one point at MVP, and gives the stretch engine that Spec 24 (vocal timing) and the sound browser's in-tempo preview (Spec 20) are waiting on.

## Tempo and time-signature maps

- The tempo map (Spec 1) can hold many points. A point is a bar position and a BPM, and each segment is either a **jump** (default) or a **ramp** to the next point.
- The time-signature map can hold many points, each on a bar line.
- They are edited in a **Tempo** row at the top of the timeline, folded by default, with the same drawing rules as automation (Spec 18): click to add, drag to move, Alt-click to delete, the curve dot bends a ramp. The BPM box in the transport edits the point under the playhead.
- Beat-locked clips, patterns, markers and automation stay on their bars when the map changes. Time-locked clips (vocals, Spec 1) stay at their sample positions, so a vocal sung at 140 is not moved when bar 9 becomes 70 BPM; Campus shows a small "off grid" tag on time-locked clips whose bars no longer match.

## The third lock mode: warped

Spec 1 has beat-locked and time-locked clips. This adds **warped**: an audio clip whose content is stretched so its own beats land on the song's beats.

| Clip | Default lock mode in Phase 3 |
| --- | --- |
| Recorded vocal or audio take | Time-locked (as now) |
| Imported loop or phrase with a known tempo (file tag, file name like "loop 92bpm", or detected) | Warped |
| Imported one-shot (under 2 s, or no tempo found) | Beat-locked, not stretched |
| Imported full beat (MP3/WAV over 30 s) | Asked once on import: "Set song tempo to 92" (default), "Stretch to song tempo", or "Leave as is" |
| Render in place results (Spec 21) | Beat-locked, already at song tempo |

The clip's right-click menu and the clip strip switch lock mode at any time; the change is one undo step and keeps the clip's start bar.

## Warp markers

- On analysis, Campus finds the clip's tempo and a beat grid (onset detection plus a tempo estimate, on a background worker, cached in `Cache/warp/<hash>`, the same pattern as VPitch's cache in Spec 14).
- A warped clip shows **warp markers** on its waveform where its beats are pinned. Double-click the waveform to add one, drag a marker to move that beat, Alt-click to remove, drag a marker with Shift to slide the audio under it instead. Markers are stored on the clip, in beats of the source file, so they survive moves, copies and tempo changes.
- **Tab to transient** (behavior study O1) jumps between transients on warped clips too.
- A wrong tempo guess is fixed in the clip strip: x2, /2, or type the source BPM.

## Stretch quality modes

| Mode | For | Default for |
| --- | --- | --- |
| Beats | Drums and percussive loops: keeps transients sharp, slices between them | Loops detected as percussive |
| Tonal | Keys, pads, full mixes | Everything else |
| Voice | Vocal phrases and acapellas; keeps formants | Clips on Vocal tracks |
| Repitch | Speed and pitch change together, like a turntable | Never by default |

Warped clips also get **Transpose** (-24 to +24 semitones) and **Fine** (cents), formant-preserving in Voice mode.

## The engine side

- Stretching runs in the clip player on the audio thread with read-ahead (as VPitch playback does, Spec 14), so it adds no latency and needs no rebuild of the graph (Spec 3).
- Library choice: **Signalsmith Stretch** (MIT licence, C++ header-only) as the core for Tonal and Voice, plus Campus's own transient slicer for Beats. It fits the AGPL app and LoudKidCore's licence rules, and Rubber Band stays a fallback if listening tests prefer it (GPL, also compatible). The choice is checked by an A/B listening test on the starter kit and two owner beats before code starts.
- Export and Render in place use the same stretcher in offline mode, at its highest quality setting.
- CPU: a warped clip that is not being edited can be **rendered to cache** in the background so playback reads plain audio; edits re-render only the changed region.

## Sound browser preview

Spec 20's loop preview now plays at the song's tempo, starting on the next bar, using the same stretcher. A "Raw" toggle in the browser plays the file as it is.

## What is saved

Clips gain `lock: "warped"`, `warp: { sourceBpm, mode, transpose, fine, markers: [[sourceBeat, songBeat], ...] }`. The tempo map gains multiple points with a `curve` (`jump` or `ramp`); the time-signature map gains multiple points. `formatVersion` goes up by one; old songs keep their single points.

## Open questions

- [ ] **67. Imported loops are warped.** Default: warped when a tempo is found, beat-locked one-shots otherwise.
- [ ] **68. Full beats ask once.** Default: the import asks, with "Set song tempo to the beat's tempo" pre-selected.
- [ ] **69. Vocals never stretch by default.** Default: recorded takes stay time-locked.
- [ ] **70. Stretch library.** Default: Signalsmith Stretch, after a listening test against Rubber Band.
- [ ] **71. Tempo row folded.** Default: folded at the top of the timeline; the BPM box edits the point under the playhead.
- [ ] **72. Jump vs ramp.** Default: new tempo points jump; ramps on request.
