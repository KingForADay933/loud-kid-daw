# LKA Campus Spec 15: Piano Roll in Key (Chord Stamp, Ghost Notes, Fold)

Status: draft for owner review, 11 Dec 2026. Phase 2 spec; no code until approved.

## Goal

Writing chords and melodies that sit in the song's key takes one click per chord and no music theory. This spec adds the Phase 2 extras to the basic piano roll (Spec 13): the chord stamp, ghost notes, fold to scale, and more scales. Everything in Spec 13 stays as it is.

Clickable mockup: [LKA Campus mockups, screen 2](https://claude.ai/artifact/BBweE6TumKiRqwuY38oZUh).

## Toolbar after Phase 2

```
 [Draw|Chord|Erase]  Chord [7th v] [1st inv v] [Auto v]  Snap [1/16 v]  New note [1/4 v]  Key: C minor  [Keep in key: on]
 Ghosts [This pattern v]  Fold [Off v]                                                        Chord: Fm7 / Ab (1st inversion)
```

## Chord stamp

The owner settled the chord set on 11 Dec 2026: **triads and 7th chords, in root position or any inversion**, and the chord's name shows as it is drawn.

**Using it.** Pick the Chord tool (C), then click a row. The clicked row is the chord's **root**, and the chord is built from the song key's scale on that root, so every chord it makes belongs to the key. Dragging right as you click sets the length, as with a single note (Spec 13). The result is ordinary notes on the row (Spec 13 allows chords on one row), so every Spec 13 gesture works on them afterwards.

| Control | Choices | Default |
| --- | --- | --- |
| Size | Triad (3 notes) / 7th (4 notes). Keys 3 and 7 on the top row switch it (number pad 7 stays the metronome, Spec 8) | Triad |
| Inversion | Root / 1st / 2nd, plus 3rd for 7ths. I cycles it | Root |
| Quality | **Auto** (whatever the key gives on that root) or a fixed quality: maj, min, dim, aug for triads; maj7, 7, m7, m7b5, dim7, mMaj7 for 7ths | Auto |

**Inversions** move the lowest notes up an octave, so the root stays where you clicked and the chord rises from it. In C major, clicking D4 with a 1st-inversion triad draws F4, A4, D5.

**Names.** While hovering, a ghost of the chord shows on the rows with its name in the toolbar's chord readout, for example "Dm7b5 (1st inversion)" or "Fm / Ab"; slash names show the bass note of an inversion. After drawing, the name stays on the chord's notes in small text when zoomed in far enough.

**Keep in key off.** Auto still builds from the song key's scale, so on an out-of-key root it uses the nearest in-key chord shape and names what it drew. A fixed Quality always draws exactly that quality on the clicked root.

**Chord names on the ruler.** Any group of notes in the row that starts together and forms one of the chords above shows its name in a thin strip above the ruler, whether it was stamped, drawn by hand or played in (Spec 16). Other groups show nothing.

## Ghost notes

Ghost notes are other notes drawn faintly behind the row being edited, so a bassline can be written against the chords or a melody against the vocal. They cannot be selected or changed; double-clicking a ghost opens its own row.

| Ghosts menu | Shows |
| --- | --- |
| Off | Nothing |
| This pattern (default) | Every other note row of this pattern |
| Choose rows... | Ticked rows from any pattern in the pool, remembered per row |
| Vocal | The notes VPitch found in the vocal comp under the edited pattern clip (Spec 14), in the take's colour. Lets a user write a melody or 808 that follows the singer |

Ghosts use the row's colour at low opacity and never play.

## Fold

| Fold menu | Rows shown |
| --- | --- |
| Off (default) | Every row |
| Scale | Only rows in the song key. Rows holding out-of-key notes stay visible with their marker (Spec 13) |
| Used | Only rows that hold a note in this row or its visible ghosts |

Folding changes the view only. With Fold on, Up and Down still move by scale step or semitone as Keep in key says (Spec 13).

## More scales

Phase 1 has major and natural minor (Spec 6). Phase 2 adds a short list that covers most rap, R&B and pop, picked in the transport bar's key picker and used by the step grid, the piano roll, the chord stamp and VPitch (Spec 14) alike:

Major, natural minor, harmonic minor, Dorian, Phrygian, Mixolydian, major pentatonic, minor pentatonic, blues.

The chord stamp needs a 7-note scale. On a pentatonic or blues key, Auto uses the parent major or natural minor (the readout says so).

## Still later

Humanize, strum, MIDI controller lanes in the piano roll, and editing several rows at once are not in Phase 2. Automation of instrument parameters is on the track (Spec 18).

## What is saved

Nothing new in the song: stamped chords are notes. The new scales add values to the song key's `scale` key (Spec 2). The ghost choice, fold and chord tool settings are per-user preferences, like the rest of the piano roll's view (Spec 13).

## Open questions

Numbers run on from Spec 14.

- [x] **Chord set.** Triads and 7ths, every inversion, name shown as drawn (owner, 11 Dec 2026).
- [ ] **10. Clicked row is the root.** Default: the click sets the root and inversions stack upward from it. The alternative: the click sets the lowest note and the root moves.
- [ ] **11. Quality.** Default: Auto (from the key), with fixed qualities in the menu for borrowed chords.
- [ ] **12. Chord tool keys.** Default: C picks the Chord tool, 3 and 7 switch size, I cycles inversion.
- [ ] **13. Chord names on the ruler.** Default: on, for any recognised chord in the row.
- [ ] **14. Default ghosts.** Default: "This pattern", every other note row of the pattern.
- [ ] **15. Vocal ghosts.** Default: offered in the Ghosts menu, using VPitch's analysis.
- [ ] **16. Fold default.** Default: Off; Scale and Used in the menu.
- [ ] **17. Scale list.** Default: the nine scales above.

## As built (13 Dec 2026)

- Logic is headless in `app/src/patterns/ChordLogic.*` (chord stamp, names, recognition) and `PatternLogic.*` (the nine scales, ghosts, fold); tests in `app/tests/PatternTests.cpp`.
- Scale ids in the song's key: `major`, `minor`, `harmonic minor`, `dorian`, `phrygian`, `mixolydian`, `major pentatonic`, `minor pentatonic`, `blues`. A Campus that does not know an id reads it as major. No file-format bump.
- The piano roll toolbar has a second row: Chord, size, inversion, quality, Ghosts, Fold, and the chord readout on the right. The chord strip sits above the ruler.
- Auto on an out-of-key root (Keep in key off) uses the shape of the next in-key chord up and says "out of key" in the readout. Harmonic minor's third degree gives +maj7, which Auto can draw but the Quality menu does not offer.
- Chord names spell with flats in keys whose relative major is F, Bb, Eb, Ab or Db; note names on the keys stay sharp as in Phase 1.
- Vocal ghosts use the selected clip of the pattern, else its first clip, and show the clip's first pass through the pattern, at the pitch heard after tuning.
- Screenshot scenes 16 (chord stamp and ghosts) and 17 (Vocal ghosts, Fold Used).
