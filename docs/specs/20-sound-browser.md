# LKA Campus Spec 20: Sound Browser

Status: draft for owner review, 11 Dec 2026. Phase 2 spec; no code until approved.

## Goal

A producer finds the right kick in seconds among thousands of samples, by typing "kick", by filtering to the song's key, or by pointing at a kick they like and asking for ones that sound like it. Phase 1's browser (Spec 9) lists the starter kit, the song's audio and the plug-ins; Phase 2 makes it a full browser over the user's own sample folders. Everything runs on the user's PC; nothing is uploaded.

## Layout

The browser stays the panel on the left edge, open at launch (owner, 11 Dec 2026, Spec 9). With auto-hide on (owner, 22 Dec 2026: View menu, Shift+F8 or the pin beside the search box) it starts tucked away and opens over the timeline when the mouse rests on the window's left edge.

```
 [ search: dark 808         ] [x]
 Type [808 v]  Key [Fits C minor v]  BPM [any]  [One-shots|Loops|All]
 -------------------------------------------------
 > Favourites
 > Starter kit
 > My folders
     Splice
     Drum kits 2025
 > This song
 > Captures            (Spec 19)
 > Patterns            (Spec 1 pool)
 > Plug-ins and presets
 -------------------------------------------------
 808 - Sub Dark.wav        808  F   1.4 s   [*]
 808 - Glide 2.wav         808  C#  2.1 s   [ ]
 ...
 [Play] [Similar] [Auto-play: on]
```

| Part | What it does |
| --- | --- |
| Search | Matches file name, folder names and tags, as you type. Several words must all match |
| Type | Kick, snare, clap, hat, open hat, 808, perc, cymbal, FX, vocal, keys, bass, loop, other |
| Key | Any / Fits the song key (the sample's key is in the song's scale) / a specific key |
| BPM | A range, for loops |
| Places | Favourites, starter kit, the user's own folders (added with "Add folder"), this song's audio, Captures (Spec 19), patterns, plug-ins and presets |
| Results | Name, type, key (tonal sounds), length; a star to favourite |

## Preview

- Clicking a sound plays it (Auto-play on by default); Up and Down move through results and play each, so a user can scroll through kicks by ear.
- Preview plays through a preview bus straight to the main outputs, skipping the master's Honor Roll, at -6 dB, so a preview is never limited and never jumps out louder than the mix.
- While the transport plays, a loop preview starts on the next bar. Loops play at their own tempo in Phase 2; following the song tempo comes with Phase 3's stretching.
- Tonal one-shots (808s, keys) preview at their own pitch, with "Preview at row note" offered when a note row is selected.

## Tags

Each sound gets tags from three places, all stored in the library index, never written into the sample file:

1. **Names.** Words in the file and folder names ("808", "kick", "Cmin", "140bpm").
2. **Sound.** Campus measures each file when it is indexed: type (from the sound's shape: attack, length, pitch and brightness), key for tonal sounds, BPM for loops (from the name first, else from its beats), length.
3. **The user.** Right-click to add or remove tags, or to correct the type. A user's tag always wins over a guessed one.

Guessed tags show in grey until the user confirms or edits them.

## Sound-alike

**Similar** (or right-click "Find similar") lists the sounds that sound most like the selected one, closest first, within the same type unless "Any type" is ticked.

- **How.** At index time each sound gets a short fingerprint of how it sounds: brightness, noisiness, punch of the attack, how fast it decays, its pitch for tonal sounds, and a 13-band timbre summary over the attack and the body. Similarity is the distance between fingerprints. This is ordinary DSP with no downloaded model, so it works offline and costs nothing to run.
- **Target.** On a labelled test set (the starter kit plus 500 sorted samples), at least 4 of the 5 nearest results share the selected sound's type, and two renders of the same sound at different levels come out as each other's nearest match.
- **Swap on the grid.** On a step grid row (Spec 6), Alt + Up / Down swaps the row's sound for the next or previous sound-alike, keeping the steps, so a beatmaker can try ten kicks without leaving the grid. Each swap is one undo step and plays the new sound.

## The library index

- **Where.** `Documents/Loud Kid Audio/Campus/Library/`, shared by all songs. It is rebuildable: deleting it only means rescanning.
- **What.** One SQLite database (public domain, one C file, no licence conflict with AGPLv3) holding path, size, modified time, content hash, tags, measurements and fingerprint per file.
- **Scanning.** On "Add folder" and at each launch, on a background worker at low priority (Spec 3). Only new or changed files (by size and time) are measured. Target: 10,000 one-shots indexed in under 3 minutes on the owner's PC; search answers in under 50 ms across 100,000 sounds.
- **Formats.** WAV, AIFF, FLAC, MP3 and OGG (what JUCE reads). Dragging a sound into a song copies it into `Audio/` as WAV (Spec 2's import rule).
- **Moved files.** A file found again elsewhere with the same content hash keeps its tags and favourite.

## What is saved

Nothing in the song: the index, tags and favourites belong to the user, not the song. The browser's open folders and filters are per-user preferences.

## Open questions

Numbers run on from Spec 19.

- [ ] **47. Sound-alike method.** Default: a DSP fingerprint and nearest-match search, local, no downloaded model.
- [ ] **48. Swap on the grid.** Default: Alt + Up / Down on a grid row swaps to the next sound-alike, keeping the steps.
- [ ] **49. Preview level and path.** Default: -6 dB, to the main outputs, skipping the master chain.
- [ ] **50. Auto-play.** Default: on; Up / Down move through results and play each.
- [ ] **51. Index database.** Default: SQLite in `Documents/Loud Kid Audio/Campus/Library/`, shared by all songs.
- [ ] **52. Type list.** Default: kick, snare, clap, hat, open hat, 808, perc, cymbal, FX, vocal, keys, bass, loop, other.
- [ ] **53. Key filter.** Default: "Fits the song key" offered; Any is selected at start.
