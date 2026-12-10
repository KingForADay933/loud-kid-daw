# LKA Campus

LKA Campus ("Campus" for short) is the Loud Kid Audio DAW. It is free and open source under AGPLv3, and it pairs fast beat-making with full vocal tracking, comping, mixing and mastering, with the LKA plug-in chain built in.

Status: Phase 0 (foundation). Specs come before code. The four Phase 0 specs are in [docs/specs](docs/specs/README.md) and are waiting for owner review. No code has been written yet.

Next in Phase 0, after the specs are approved:

- An engine spike that proves low-latency recording and playback on Windows ([Spec 3](docs/specs/03-engine-threading.md) has the pass criteria).
- Sharing LoudKidCore with the plug-in repo: [Spec 5](docs/specs/05-shared-code.md), `cmake/LoudKidAudio.cmake` and the `tools/lkc-smoke` check.
