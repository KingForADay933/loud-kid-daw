# LKA Campus Spec 2: Session File Format

Status: draft for owner review, 10 Dec 2026. Phase 0 spec; no code until approved.

## Song folder

A saved song is one folder: a readable text session file plus plain audio files beside it. Copying or zipping the folder moves the whole song, and any text editor or Git can read the session file. This builds on Spec 1, which defines every object saved here.

| Path in the song folder | What it holds | Safe to delete? |
| --- | --- | --- |
| `<Song name>.campus` | The session file (JSON, UTF-8) | No |
| `Audio/` | Every recorded take and every imported file, as WAV | No |
| `Plugins/` | State files for third-party plug-ins, one per insert | No |
| `Backups/` | The last 10 autosaves, as session files only | Yes |
| `Cache/` | Waveform overviews and other rebuildable data | Yes |
| `Unused/` | Audio moved out by "Clean up unused audio" | Yes, after checking |

The `.campus` extension depends on the trademark check; if the name changes, only the extension does. Songs live in `Documents/Loud Kid Audio/Campus/Songs/` by default, following the plug-ins' `Documents/Loud Kid Audio/<Product>/` convention.

## The session file

The session file is JSON, written the same way every time so that two saves of the same song are byte-identical and a Git diff shows only what changed.

- UTF-8, no byte-order mark, 2-space indent, one key per line, keys in a fixed order (the order of Spec 1's object table), Unix line endings.
- Objects are listed in arrays in their model order and carry their id, so references read as `"take": "tak_..."`.
- Positions and lengths are whole numbers: ticks for beat-locked clips, samples for time-locked ones, with `"lock"` saying which (Spec 1). No floating-point times.
- Levels are stored in decibels and pans from -1 to 1, rounded to 0.01, so a human can read and edit them.
- File paths are relative to the song folder and use forward slashes, so a song moves between drives and later between Windows and macOS.

A trimmed example of a song with one vocal track:

```json
{
  "format": "campus-song",
  "formatVersion": 1,
  "savedBy": "Campus 0.1.0",
  "song": {
    "id": "sng_9c1e44a07b2f3d10",
    "name": "Late Night",
    "sampleRate": 48000,
    "tempo": [{ "bar": 1, "bpm": 140 }],
    "key": { "root": "F#", "scale": "minor" },
    "audioPool": [
      { "id": "aud_51d0e2b8c6a94f73", "file": "Audio/Lead Vox P001.wav", "channels": 1, "length": 1843200 }
    ],
    "tracks": [
      {
        "id": "trk_3f9a0c21b7e4d518",
        "type": "vocal",
        "name": "Lead Vox",
        "takes": [
          { "id": "tak_0a7731c9e2d84b65", "pass": "pas_77e0", "rating": 4,
            "clips": [{ "id": "clp_0a7731c9e2d84b65", "kind": "audio", "lock": "time", "start": 384000,
                        "length": 1459200, "source": "aud_51d0e2b8c6a94f73", "offset": 0 }] }
        ],
        "comp": [
          { "start": 384000, "length": 1459200, "take": "tak_0a7731c9e2d84b65" }
        ],
        "strip": {
          "fader": -3.0,
          "inserts": [{ "id": "ins_c41b", "type": "lka.vstrip", "stateVersion": 14, "params": { "deess_amount": 0.35 } }]
        }
      }
    ]
  }
}
```

The JSON is read and written with JUCE's own JSON classes plus a small writer that fixes the key order, so no new library is added.

## Audio files

Campus never overwrites or edits an audio file after it is finished. Recording, comping, trimming, clip gain and (in Phase 2) pitch edits all live in the session file; the WAVs on disk stay exactly as they were captured.

- **Recordings** are WAV, 32-bit float, at the song's sample rate, mono for a mono input and stereo for a stereo pair. Float means a clipped-looking take can still be turned down without damage.
- **Imports** (samples, beats, acapellas) are copied into `Audio/` by default, so the song folder is complete on its own. A preference can switch this to referencing files where they are. Files at a different sample rate are converted once on import, and the original is left alone.
- **Names** are `<Track> P<pass> <take>.wav`, for example `Lead Vox P012 T3.wav`, with characters Windows forbids replaced. If a name is taken, a number is added; an existing file is never replaced.
- **Missing files.** If a file is gone when the song opens, its clips show as missing (silent, outlined in the warning colour) and a "Find missing audio" dialog searches by name and content hash. The song still opens and plays everything else.
- **Clean up unused audio** is the only thing that removes audio. It lists files no take or clip uses, and moves the ones the user ticks into `Unused/`. Nothing is deleted from disk by the app.

## Plug-in state

LKA built-ins save readable parameters in the session file; third-party plug-ins save their own binary state to a side file. That keeps the main file readable without breaking any plug-in's own state rules.

| Insert kind | Saved as | Identity | Missing on load |
| --- | --- | --- | --- |
| LKA built-in (VStrip, Assembly, Honor Roll, Talent Show...) | A `params` map of LoudKidCore parameter id to value, plus `stateVersion` | `lka.<product>`, for example `lka.vstrip` | Cannot happen: built-ins are compiled in |
| Third-party VST3 | `Plugins/<insert id>.vst3state`, the plug-in's own state bytes, untouched | VST3 class id, plus vendor, name and version as readable hints | Slot kept, shown as missing, audio passes through dry; state is kept and saved back unchanged |

- Built-in parameter ids are the plug-ins' existing ids, which AGENTS.md rule 5 already makes permanent. A built-in's state is migrated with its own version hint exactly as the plug-in does inside other DAWs.
- Anything a built-in needs beyond plain parameters (a Learn curve, a Talent Show kit reference) goes in an `extra` object with readable keys, never a binary blob.
- A song opened on a machine without a third-party plug-in never loses that plug-in's settings: the side file is kept and written back.

## Versioning and migration

Every song Campus has ever saved must open in every later version, the same promise AGENTS.md rule 5 makes for plug-in sessions. `formatVersion` is one whole number that goes up by one whenever the saved shape changes.

1. On load, the file is checked for `"format": "campus-song"` and its `formatVersion` is read.
2. If it is older, it is upgraded one version at a time by small migration steps (1 to 2, 2 to 3...), each with its own test file kept in the repo forever.
   Format history: 2 added take names, comp crossfade lengths and punch markers (optional keys, nothing to change). 3 made each take a lane of ordinary clips: the take's `audio`, `start`, `offset` and `length` became one time-locked clip in the take's `clips`, with the id `clp_` plus the take id's hex, so the comp plays exactly the same samples.
3. Keys this version does not know are kept and written back on save, so a song touched by an older build loses nothing a newer build added.
4. If the file is newer than the app, it opens read-only with a message to update Campus. It is never silently down-converted.
5. The first save after a migration first copies the original file into `Backups/` with its old version number in the name.

A test suite of real saved songs (one per format version) runs on every build, so a change that breaks an old song fails the build.

## Saving, autosave and crash recovery

A save can never leave a half-written session file. Campus writes the new file next to the old one, flushes it to disk, then swaps it in with one rename; if power is lost mid-save, the previous file is still whole.

- **Autosave** runs every 2 minutes while there are unsaved changes, and never while recording. It writes to `Backups/<Song name> autosave <date-time>.campus` and keeps the newest 10.
- **Recording is saved as it happens.** Take files are written during recording (Spec 4), and when a pass ends the session is autosaved at once, so a crash right after a great take still keeps it.
- **Crash recovery.** On launch, if the last session did not close cleanly, Campus offers the newest autosave beside the last manual save, with their times, and lets the user pick. It also scans `Audio/` for take files newer than the session that no take points at, and offers to put them back as takes.
- **Save As** copies the whole folder (audio included) by default, so the new song never depends on the old one.

## Open questions

Each has a default the build uses unless the owner changes it.

- [ ] **Recording bit depth.** Default: 32-bit float. 24-bit files are a third smaller but can clip; a preference can offer 24-bit later.
- [ ] **Copy imports into the song folder.** Default: yes, so a song folder is always complete. It costs disk space for big sample libraries.
- [ ] **File extension.** Default: `.campus`, pending the trademark check.
- [ ] **Autosave interval and count.** Default: every 2 minutes, newest 10 kept.
