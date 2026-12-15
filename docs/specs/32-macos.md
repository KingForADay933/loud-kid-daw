# LKA Campus Spec 32: macOS

Status: parked, 15 Dec 2026. **Not part of 1.0:** the owner decided Campus 1.0 stays Windows only (question 111), so this spec waits until after 1.0. It is kept as the starting point for the Mac version; merging the Phase 3 specs does not approve it. Phase 3 specs still keep their file paths and session files portable, so nothing has to be undone later.

## Goal

After 1.0, Campus runs on Macs as well as Windows, with the same features, the same session files and the same look (design plan: "Windows only at MVP; macOS arrives in phase 3"). A song saved on one opens on the other. The owner first picked macOS with Audio Units for 1.0, then decided on 15 Dec 2026 that 1.0 stays Windows only; Audio Units hosting stays the plan for when the Mac version comes.

## Which Macs

- **Apple Silicon (arm64) only**, macOS 14 Sonoma or newer. Intel Macs are left out: Apple's current macOS is the last to support them, and a universal build doubles testing for a shrinking group. (Question 112.)
- Built with Xcode and the same CMake presets (new `mac` and `mac-app` presets) and JUCE 9.0.6, which supports macOS fully.

## What changes and what doesn't

| Area | Windows | macOS |
| --- | --- | --- |
| Audio | ASIO first, then WASAPI (Spec 3) | Core Audio; aggregate devices allowed. The Scarlett 2i2 works class-compliant |
| Plug-in formats | VST3, CLAP | VST3, CLAP and **Audio Units** (AUv2, and AUv3 where JUCE's host supports it) |
| Plug-in folders | `C:\Program Files\Common Files\VST3` and CLAP folders | `/Library/Audio/Plug-Ins/{VST3,CLAP,Components}` and the same under `~/Library` |
| Scan and safe-mode helpers | `CampusScan.exe`, `CampusHost.exe` | `CampusScan` and `CampusHost` inside the app bundle |
| App data | `%APPDATA%\Loud Kid Audio\Campus` | `~/Library/Application Support/Loud Kid Audio/Campus` |
| Library, presets, racks, templates | `Documents/Loud Kid Audio/Campus/...` | Same, under the Mac's Documents |
| Session files | `.campus` folder, forward-slash relative paths (Spec 2) | Identical |
| Built-in LKA chain and effects | Compiled in | Compiled in (LoudKidCore already builds on macOS for the plug-ins) |

The engine already avoids Windows APIs directly (design plan, build layout); the two exceptions found are `PluginKeyHook.cpp` (the Keys: Campus / Plug-in toggle, PR 28) and the scan helper's process code, which get macOS versions.

## Keyboard

The keymap's **Ctrl becomes Cmd** and **Alt becomes Option** on macOS, as both FL Studio and Pro Tools do on Mac, so the owner's Pro Tools habits carry over. Ctrl+Space (record) becomes **Cmd+Space**, which macOS uses for Spotlight; Campus asks once on first launch to use **Cmd+Space for record** (with a link to turn Spotlight's shortcut off) or falls back to **numpad 3 / F12** (behavior study R1). Single-letter FL keys (tools, navigation) are unchanged. The help strip and menus show Mac key names.

## Moving songs between machines

- Plug-in identity is matched across formats where the vendor ships the same product: a VST3 saved on Windows loads as the VST3 on the Mac. If only the AU is installed on the Mac, Campus offers to load the AU and tries the VST3 state (many vendors share state); otherwise the slot is missing, as Spec 2 says.
- Audio files are already relative paths and 32-bit float WAV.
- The absolute-path hint (Spec 33) is ignored when it points to the other system.

## Shipping

- **Signing and notarization** are needed for a Mac app to open without warnings. That takes an Apple Developer account (paid yearly) in LKA's name; until then, test builds are unsigned and opened with right-click > Open. (Question 113.)
- **CI.** A `macos.yml` workflow builds and runs the model, engine and timeline tests on GitHub's macOS arm64 runners (free for public repos), plus the offline `--bounce` check. Only docs-only PRs skip it, as on Windows.
- **Testing.** The Mac release needs a real Mac with an interface for the spike checks (Spec 3's table: round trip, loopback, 30-minute run). Whose Mac that is, is question 114.

## Open questions

- [x] **111. macOS in 1.0.** No: 1.0 stays Windows only; macOS (with AU) comes after 1.0 (owner decided, 15 Dec 2026).
- [ ] **112. Apple Silicon only.** Default: arm64, macOS 14 or newer.
- [ ] **113. Apple Developer account.** Default: the owner opens one in LKA's name before the first Mac release; unsigned test builds until then.
- [ ] **114. Test Mac.** Default: to be named by the owner; the Mac spike must pass Spec 3's table before the Mac release.
- [ ] **115. Record key on Mac.** Default: ask once to use Cmd+Space; fallback numpad 3 / F12.
