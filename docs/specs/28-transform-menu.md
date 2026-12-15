# LKA Campus Spec 28: Transform Menu

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

Turn a plain chord into a strummed or arpeggiated part without redrawing it, and get back to the original with one undo. The owner adopted this for Phase 3 on 11 Dec 2026 (behavior study M3): a Transform menu in the piano roll with five tools that work on the selected notes, each one undo step, following the song key like the rest of the piano roll (Spec 15).

## Where it is

A **Transform** button in the piano roll toolbar (and right-click > Transform on selected notes). It opens a small panel with the five tools as tabs, each with a live preview: notes change as the knobs move, and **Apply** (Enter) commits one undo step. **Cancel** (Esc) puts everything back. With no notes selected, a tool acts on every note in the pattern's row.

## The five tools

| Tool | What it does | Controls (default) |
| --- | --- | --- |
| Strum | Offsets the notes of each chord so they start one after another, like a strummed guitar | Direction Up / Down / Alternate per chord (Up); Time 0 to 200 ms (30 ms); Curve (linear); Velocity fade 0 to 50 % (10 %) |
| Arpeggiate | Breaks each chord into a repeating run over its length | Pattern Up / Down / Up-Down / Random / As written (Up); Rate 1/4 to 1/32 (1/16); Gate 10 to 100 % (80 %); Octaves 1 to 3 (1) |
| Humanize | Small random changes to timing and velocity | Timing 0 to 30 ms (8 ms); Velocity 0 to 30 % (10 %); Keep downbeats tight (on); Seed (reroll button) |
| Chop | Splits each note into repeats | Rate 1/8 to 1/64 and triplets (1/16); Velocity ramp -50 to +50 % (0); Pitch ramp -12 to +12 st (0), landing on in-key notes when Keep in key is on |
| Reverse | Mirrors the selection in time, last note first | Keep chord shapes (on); Mirror pitch (off): flips notes upside down within the selection's range, landing in key |

Arpeggiate here writes notes; the Arp generator (Spec 26) plays live. Both use the same pattern code so they agree.

## Rules

- Every tool snaps its output to the song key when Keep in key is on (Spec 13), and never writes notes outside 0 to 127.
- Notes made by a tool are ordinary notes: no hidden link back to the original.
- The step grid gets **Humanize** and **Reverse** in a note row's right-click menu, acting on the whole row of the open pattern.
- Chop on a hit row matches the step-grid Rolls (PR 38); the panel says so and offers "Make it a roll" instead when the selection is a single step.

## What is saved

Nothing new: the result is plain notes (Spec 1). The panel remembers its last settings per tool in the app preferences.

## Open questions

- [ ] **93. Five tools.** Default: Strum, Arpeggiate, Humanize, Chop, Reverse (owner adopted, 11 Dec 2026).
- [ ] **94. Live preview.** Default: notes change as knobs move; Apply commits one undo step.
- [ ] **95. Strum time.** Default: 30 ms up-strum.
- [ ] **96. Humanize amounts.** Default: 8 ms timing, 10 % velocity, downbeats kept tight.
- [ ] **97. Step grid.** Default: Humanize and Reverse in a note row's menu only.
