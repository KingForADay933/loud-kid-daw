# LKA Campus

LKA Campus ("Campus" for short) is the Loud Kid Audio DAW. It is free and open source under AGPLv3, and it pairs fast beat-making with full vocal tracking, comping, mixing and mastering, with the LKA plug-in chain built in.

Status: Phase 1 (MVP alpha) has started. Phase 0 is done: the specs are approved ([docs/specs](docs/specs/README.md)) and the engine spike passed its gate on ASIO ([results](spike-results/campus-spike-results.md)).

What is in the repo:

- `model/`: the session model and session file format (Specs 1 and 2), the first Phase 1 piece. See [model/README.md](model/README.md).
- `app/`: the Campus app window and the arrangement timeline (Spec 9), with new, open and save. See [app/README.md](app/README.md).
- `spike/`: the Phase 0 engine spike (Specs 3 and 4).
- `cmake/LoudKidAudio.cmake` and `tools/lkc-smoke`: sharing LoudKidCore with the plug-in repo (Spec 5).
- `tools/starter-kit`: the scripts that make the starter kit sounds (Spec 7).

## License

Campus is licensed under the GNU Affero General Public License v3.0 ([LICENSE.md](LICENSE.md)). The starter kit sounds made by `tools/starter-kit` are released under CC0 (see `app/resources/starter-kit/README.md`).

The app and `tools/lkc-smoke` build against LoudKidCore from the Loud Kid Audio plug-in repo, which is private for now, so outside contributors can build and test `model/`, `engine/` and `spike/` but not the app itself. CI skips the jobs that need it on pull requests from forks.
