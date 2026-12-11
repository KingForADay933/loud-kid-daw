# LKA Campus Spec 21: Render in Place

Status: draft for owner review, 11 Dec 2026. Phase 2 spec; no code until approved.

## Goal

Turn a pattern, a tuned vocal or a chain-heavy track into plain audio in one step: to chop an 808 line, to free CPU, or to hand a finished stem to someone else. The original is always kept, so rendering never loses work. It uses the same offline render as export (Spec 12), so the rendered audio matches what was heard.

## What can be rendered

Right-click a clip, a selected range or a track header and pick **Render in place** (Ctrl+Alt+B).

| Source | What goes in |
| --- | --- |
| Pattern clips on an Instrument track | The pattern played through the track's instrument |
| An audio clip | The file with its pitch edits (Spec 14), clip gain and clip FX (Spec 17) |
| A vocal comp, or part of one | The comp as it plays: every segment's take with its edits, crossfades (Spec 8) and the comp range's clip FX |
| A whole track | Every clip on the track over the selected range, or the whole song with no range |

The panel asks one question, **How much of the track**:

| Choice | Includes | Use it for |
| --- | --- | --- |
| Clip only (default for vocals and audio) | Everything on the clip, nothing from the track | Baking tuning or clip FX, keeping the track's VStrip live |
| With inserts (default for pattern clips) | Also the track's inserts and their automation, before the fader | Freeing CPU, or committing a sound |

Fader, pan, sends and their automation are never included, so the rendered audio drops into the same mix at the same level.

## Where the result goes

| Source | Result | The original |
| --- | --- | --- |
| Pattern clip(s) | A new Audio track directly under the source, named "<Track> render", same colour, same output and sends. Clip edges match the source clips | The rendered pattern clips are muted (greyed, Spec 9) on the source track; other clips on it keep playing |
| Audio clip (Clip only) | Replaces the clip on the same track with the rendered clip, same position | The old clip stays in the song's audio pool and in the clip's undo history |
| Vocal comp (Clip only) | A new take on the same vocal track, named "T7 render", in its own lane, swiped into the comp over the rendered range | All earlier takes, their edits and the old comp segments stay as takes; swiping back undoes nothing |
| Any track, With inserts | A new Audio track under it | Source track muted and folded, never deleted |

Every render made on a new track gets "Unrender" in that track's right-click menu: it deletes the rendered clips and unmutes the source clips or track, one undo step. Every render is one undo step (Spec 1).

## Render details

- **Engine.** The render worker runs the graph offline, faster than real time where it can, exactly as export does (Spec 12): plug-ins are told they are rendering offline, with a 2-second state pre-roll so delays and reverbs start warm.
- **Tails.** Renders with inserts keep the tail, until it falls below -90 dB or 10 s pass (Spec 12's auto tail), and the new clip is long enough to hold it. Clip-only renders keep clip FX tails (Spec 17).
- **Files.** 32-bit float WAV at the song's sample rate, in `Audio/`, named `<Track> R<n>.wav` (Spec 2's naming: never replacing an existing file). Mono sources render mono unless a stereo insert or pan made them stereo.
- **Lock mode.** Renders of pattern clips are beat-locked audio clips; renders of vocals and audio clips keep the source's lock mode (Spec 1).
- **Progress.** A bar on the track shows progress, with Cancel; playback keeps working while a render runs.
- **Freeze**, a hidden render that swaps back automatically when the user opens an insert, is not in Phase 2.

## Consolidate

Consolidate joins a run of edited clips into one clean clip without effects (Ableton's Ctrl+J and Pro Tools' Consolidate; owner adopted, 11 Dec 2026, behavior study O3). Select clips on one lane, or a range of a comp lane, and pick Consolidate (Alt+Shift+3, as in Pro Tools): Campus writes one new audio file covering the selection, with clip gain and fades applied and clip FX and inserts left off, and replaces the pieces with one clip. Gaps become silence. Undo brings the pieces back; the old files stay in `Audio/` until "Clean up unused audio" (Spec 2). On a Vocal track the result is a new take, swiped into the comp over that range, as a vocal render is.

## What is saved

Nothing new: rendered audio is a normal audio file, clip or take. The render track remembers its source track's id in an optional `renderedFrom` key so "Unrender" can find it.

## Open questions

Numbers run on from Spec 20.

- [ ] **54. Default scope.** Default: Clip only for vocals and audio clips; With inserts for pattern clips.
- [ ] **55. Pattern renders go to a new track.** Default: a new Audio track under the source; source muted and folded, never deleted.
- [ ] **56. Vocal renders become a take.** Default: a tuned comp renders to a new take on the same track, swiped into the comp; old takes stay.
- [ ] **57. Fader and sends excluded.** Default: never in a render, so the result sits in the mix at the same level.
- [ ] **58. Shortcut.** Default: Ctrl+Alt+B.
- [ ] **59. No Freeze in Phase 2.** Default: Render in place and Unrender only.
- [ ] **60. Consolidate key.** Default: Alt+Shift+3, as in Pro Tools. To check against the owner's layout.
