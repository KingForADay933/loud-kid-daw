# LKA Campus Spec 33: Song Folder Care

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

Keep song folders tidy and findable without ever risking audio. Three of the four hands-on REA findings (13 Dec 2026) are about this: keep the replaced version on every manual save (from FL Studio), build "Clean up unused audio" as Spec 2 already describes, and store an absolute-path hint beside each relative audio path (from Ableton). The fourth finding, the **undo journal**, is part of the owner's separate "protect old songs" work (with crash recovery and old-format open tests), so it is not specced here. If that work also takes on the replaced-version backups, section 1 moves there (question 116).

## 1. Keep the replaced version on save

- On every manual save (Ctrl+S), before the new session file replaces the old one, the old file is copied to `Backups/<Song name> saved <date-time>.campus`.
- The newest **20** are kept; older ones are removed from `Backups/` (session files only; they hold no audio). Autosaves keep their own limit of 10 (Spec 2), so the two never push each other out.
- **File > Open backup...** lists autosaves and saved versions together, newest first, with time, size and the number of tracks, and opens the chosen one as a copy ("<Song> (from backup 14 Dec 21:40)") so the current song is never overwritten by accident.

## 2. Clean up unused audio

Spec 2 defines this; Phase 3 builds it.

- **File > Clean up unused audio...** scans every clip, take, comp, slot (Spec 22), render source (Spec 21) and undo step still in memory, and lists the files in `Audio/` that nothing uses, with size, length, date and a play button.
- Files used only by backups or by the undo history are shown greyed, with the reason, and unticked.
- **Move to Unused/** moves the ticked files into `Unused/`. Nothing is deleted from disk by the app (Spec 2's rule stays). A summary says how much space was freed in `Audio/` and that the user can empty `Unused/` from Windows Explorer when sure.
- Moving files back: opening a song whose backups point into `Unused/` finds them there (the missing-file search looks in `Unused/` first).

## 3. Absolute-path hint

- Every audio reference keeps its relative path (Spec 2) and gains an `absHint`: the absolute path where the file was when last saved.
- On open, a missing file is looked for in this order: the relative path, the absolute hint, the song folder's `Unused/`, then the existing name-and-hash search (Spec 2). This finds files quickly after a song folder is moved but its linked samples were not.
- The hint is only a hint: if it points to another system (a `C:\` path on a Mac, once Spec 32's Mac version exists), it is skipped. It is never shown in the file as the main path.
- Imported files are copied into the song folder by default (Spec 2), so the hint mostly helps with songs whose files the user chose to reference in place.

## What is saved

Audio references gain `absHint`. `formatVersion` goes up by one; songs saved before keep working without it.

## Open questions

- [ ] **116. Replaced-version backups here or in "protect old songs".** Default: specced here; moves to that work if it covers it.
- [ ] **117. How many saved versions.** Default: newest 20, separate from the 10 autosaves.
- [ ] **118. Open backup as a copy.** Default: always opens as a copy with "(from backup ...)" in the name.
- [ ] **119. Files used only by undo or backups.** Default: listed greyed and unticked.
- [ ] **120. Search order for missing files.** Default: relative path, absolute hint, Unused/, then name-and-hash search.
