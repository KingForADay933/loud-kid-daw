# LKA Campus Spec 30: CLAP Hosting

Status: draft for owner review, 15 Dec 2026. Phase 3 spec; no code until approved.

## Goal

Users can load CLAP plug-ins alongside VST3, so Campus is not tied to one format (design plan: "VST3 only at MVP, CLAP in phase 3"; owner decision 9 Dec 2026). A CLAP plug-in should behave exactly like a VST3 one from the user's side: same picker, same slots, same windows, same safety rules (Spec 11).

## How Campus hosts CLAP

- JUCE 9 adds CLAP for **building** plug-ins (JUCE roadmap, Q3 2024) but does not document **hosting** them. So Campus hosts CLAP itself, with the official MIT-licensed CLAP headers (`free-audio/clap`) and `clap-helpers`, pinned in `third_party/` like the other dependencies. If JUCE 9.0.x turns out to ship a CLAP host format, Campus uses it instead; this is checked first.
- A `ClapInsert` sits next to `Vst3Insert` (`app/src/plugins/`) behind the same insert interface, so the engine, graph, mixer, automation and save code do not change.

## Finding CLAP plug-ins

- The scan helper (`CampusScan.exe`, Spec 11) also scans `C:\Program Files\Common Files\CLAP` and the user's `%LOCALAPPDATA%\Programs\Common\CLAP`, plus any folders added in Preferences > Plug-ins. When the Mac version comes (Spec 32, after 1.0), `/Library/Audio/Plug-Ins/CLAP` and `~/Library/Audio/Plug-Ins/CLAP`.
- One `.clap` file can hold several plug-ins; each is listed. The cache in `plugins.json` gains a `format` field.
- Same 30-second limit and blocked list as VST3.

## When a plug-in comes in both formats

The picker shows one row per plug-in with a small format tag. When the same product is installed as both CLAP and VST3, Campus lists it once and loads **VST3 by default** (question 104), with a right-click "Load as CLAP". This keeps old songs and their saved state loading the same way.

## What CLAP adds

| CLAP feature | What Campus does with it |
| --- | --- |
| Per-note modulation and note expressions | Passed through from the piano roll's per-note velocity and from MIDI; full MPE stays after 1.0 (design plan) |
| Parameter modulation (non-destructive) | Spec 18 automation and Spec 27 macros use it when the plug-in supports it, so the knob's saved value is not overwritten |
| Thread pool | Offered to plug-ins once the engine has more than one audio worker (single audio thread at MVP, Spec 3); until then plug-ins run their pool on the audio thread as the spec allows |
| Latency, tail, state, GUI (floating), note ports, audio ports | Same rules as Spec 11 |

## Rules carried over from Spec 11

Threads (create and destroy on the message thread), mono/stereo bus layouts, sidechain inputs offered to the routing view, tempo and transport every block, latency into delay compensation, NaN guard and bypass, the crash marker, offline rendering on export, and state saved untouched to `Plugins/<insert id>.clapstate`.

## What is saved

Third-party inserts gain `format: "clap"` with the CLAP plug-in id (for example `com.vendor.name`) and readable hints (vendor, name, version). Missing CLAP plug-ins behave as missing VST3s (Spec 2). `formatVersion` goes up by one; existing VST3 inserts get `format: "vst3"` in the migration.

## Open questions

- [ ] **103. Host library.** Default: official CLAP headers + clap-helpers, unless JUCE 9.0.x ships a host format.
- [ ] **104. Both formats installed.** Default: list once, load VST3, offer "Load as CLAP".
- [ ] **105. CLAP folders.** Default: the standard system and user CLAP folders, plus user-added ones.
