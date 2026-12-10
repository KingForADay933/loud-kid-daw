# LKA Campus Spec 5: Sharing LoudKidCore with the plug-ins

Status: draft for owner review, 10 Dec 2026. Phase 0 spec.

## The problem

Campus needs the code that already lives in the plug-in repo (`KingForADay933/loud-kid-audio`):

- **LoudKidCore** (`libs/LoudKidCore`, namespace `lkc`, about 10k lines): modules, `ModuleChain`, DSP (biquads, compressors, loudness, true peak, limiter, resonance, reverb), presets and the LkaLook themes. Campus uses it for its built-in effects, mixer strip, meters and look.
- **The plug-ins' own processors** later on. The design plan compiles VStrip, Assembly and Honor Roll into Campus as internal processors, not as VST3 files. Their code lives in `plugins/<Name>/Source`, not in LoudKidCore.

Today every plug-in pulls LoudKidCore in with `add_subdirectory("../../libs/LoudKidCore")`. LoudKidCore is already a clean library: it includes only JUCE modules and its own headers, and nothing in it reaches into a plug-in. So the "split" is not about untangling code. It is about how a second repo gets a known version of that code without breaking the shipping plug-ins.

## Rules this must keep

1. The shipping plug-ins keep building exactly as they do now, with the same commands (AGENTS.md rules 5 and 6). Nothing moves in the plug-in repo.
2. One copy of LoudKidCore. No pasted copies that drift apart.
3. Campus always builds against a known, pinned version, so a change in the plug-in repo can never break Campus by surprise.
4. Easy to work on both at once on the owner's PCs.
5. Works with GitHub Desktop and the VS 2026 CMake the owner already uses. No new tools.

## Options considered

| Option | What it means | Plug-in repo changes | Day-to-day cost | Verdict |
| --- | --- | --- | --- | --- |
| **A. Pinned fetch from the plug-in repo** | Campus's CMake downloads `loud-kid-audio` at one pinned commit and adds `libs/LoudKidCore` from it. A setting points it at a local clone instead. | None | A core change lands in the plug-in repo first; Campus picks it up with a one-line pin bump PR | **Chosen** |
| B. Move LoudKidCore to its own new repo | New `loud-kid-core` repo; plug-ins and Campus both fetch it | Every plug-in's CMake changes; core leaves the monorepo | Every core change is two PRs (core, then a pin bump in each consumer); plug-in builds now depend on a download | Not now |
| C. Git submodule | `loud-kid-audio` checked out inside Campus as a submodule | None | Same pin bump as A, plus an extra clone step and submodule states that confuse GitHub Desktop | No |
| D. Copy the files in | Paste LoudKidCore into Campus | None | Two copies drift; breaks rule 2 | No |

Why A: it is the only option that changes nothing for the plug-ins, and it also brings the plug-ins' processor code along for free, which Campus needs in Phase 1 for the built-in VStrip, Assembly and Honor Roll. Option B is still open later: if LoudKidCore grows its own release cycle, or for the open-source release, it can move to its own repo, and Campus would only change the URL in one file.

## How it works

```mermaid
flowchart LR
    LKA["loud-kid-audio<br/>(plug-in repo, main)"]
    PIN["cmake/LoudKidAudio.cmake<br/>pinned commit"]
    LOCAL["Local clone<br/>CAMPUS_LKA_DIR"]
    CORE["LoudKidCore target<br/>(compiled into Campus)"]

    LKA -- "download at pinned commit" --> PIN
    PIN --> CORE
    LOCAL -. "when set, used instead" .-> CORE
```

- `cmake/LoudKidAudio.cmake` in this repo holds the pin: `CAMPUS_LKA_COMMIT`, a full commit hash of `loud-kid-audio` `main`. A commit hash, not a branch, so builds never change on their own.
- Any Campus CMake project adds JUCE first (the same JUCE 9.0.6 as the plug-ins), then `include(cmake/LoudKidAudio.cmake)`, then links `LoudKidCore`. Headers are included the same way as in the plug-ins: `<LoudKidCore/dsp/Biquad.h>`.
- The module also sets `CAMPUS_LKA_SOURCE_DIR`, the root of the plug-in repo, for when Campus starts compiling plug-in processors in Phase 1.
- LoudKidCore stays an INTERFACE library, so it compiles inside Campus with Campus's own JUCE settings, the same way it does in each plug-in.

### Working on both repos at once

Set `CAMPUS_LKA_DIR` to a local `loud-kid-audio` clone and Campus builds against that folder, edits and all, instead of the pinned download:

```bat
cmake -B build -G "Visual Studio 18 2026" -A x64 -DCAMPUS_LKA_DIR="C:\Users\Darius\Documents\GitHub\loud-kid-audio"
```

CMake prints which source it used, and warns when a local clone is in use, so a build made against unmerged plug-in-repo edits is easy to spot.

### Changing LoudKidCore

1. Change it in `loud-kid-audio` on a branch, with the usual byte-for-byte render proof that no plug-in's sound changes (AGENTS.md rule 6). Owner merges.
2. Open a small Campus PR that moves `CAMPUS_LKA_COMMIT` to the new `main` commit. Owner merges.

LoudKidCore must stay free of plug-in code: nothing in `libs/LoudKidCore` may include a plug-in header or use a `JucePlugin_*` macro. Campus's smoke test (below) fails the build if that rule breaks.

### The one thing a host must provide

LoudKidCore's look (`ui/LkaLook.h`) asks each product to define `lkc::productSettingsName()` once, so each product keeps its own theme and view settings file (`Loud Kid Audio/<name>.settings`). Every plug-in defines it in its `PluginEditor.cpp`. Campus defines it as `"Campus"`, so its settings never mix with a plug-in's.

This matters in Phase 1: when Campus compiles VStrip, Assembly and Honor Roll in, their editors each define that function too, and the link fails on the duplicates. The plug-ins' own code is otherwise ready for it: each one lives in its own namespace (`vstrip`, `assembly`, `honorroll`). The fix is a small change in the plug-in repo at that point (for example, moving each plug-in's definition into a file Campus leaves out), done with the usual proof that no plug-in changes. Not needed for Phase 0.

### Access while the repos are private

Both repos are private until the open-source release. The download uses plain `git`, so it uses whatever GitHub sign-in `git` already has on that PC. If the download fails with a sign-in error, either sign in once with `git` from a terminal, or set `CAMPUS_LKA_DIR` to the existing clone and skip the download. Cloud sessions already have access to both repos. Once both repos are public this stops mattering.

## Proof: the smoke test

`tools/lkc-smoke` is a tiny standalone CMake project (a console app, no UI, no audio device). It fetches JUCE and LoudKidCore through the module, then runs a few LoudKidCore pieces on a test signal (biquad, lookahead limiter, loudness meter, true peak) and checks the results are sane. It proves:

- LoudKidCore builds outside the plug-in repo with no plug-in code around it.
- The pin and the local-clone switch both work.

It also checks at configure time that LoudKidCore has no plug-in code in it, and defines `lkc::productSettingsName()` as Campus does. Checked on Linux, 10 Dec 2026: all checks pass against the pinned commit and against a local clone. It does not touch the engine spike's build. When the spike grows into the app, the app includes the same module.

## Licence

The design plan open-sources LoudKidCore and the built-in plug-ins under AGPLv3, the same as Campus. Nothing in this spec changes a licence. The plug-in repo still says GPLv3 in AGENTS.md; settling that wording, and adding licence files, belongs to the open-source release, not to this step.

## Open questions (default used unless the owner changes it)

| Question | Default |
| --- | --- |
| Which sharing method? | A, pinned fetch from the plug-in repo |
| How often to bump the pin? | Only when Campus needs a newer LoudKidCore, not on every plug-in-repo merge |
| Move LoudKidCore to its own repo later? | Revisit at the open-source release |
