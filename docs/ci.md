# Windows build checks (CI)

Every pull request, and every push to `main`, is built and tested on a GitHub-hosted Windows machine by [`.github/workflows/windows.yml`](../.github/workflows/windows.yml). The checks show at the bottom of the PR. Nothing in them needs audio hardware; the spike's hardware checks stay on your PC.

| Check | What it does |
|---|---|
| **Engine tests (x64 Release)** | `cmake --preset windows`, then the `tests`, `spike`, `model-tests` and `engine-tests` build presets, then runs `CampusEngineTests` (spike), `CampusModelTests` and `CampusEngineLibTests` (the engine library). `CampusEngineDeviceCheck` is built so the device code always compiles, but not run (CI has no audio interface). |
| **Campus app and timeline tests (x64 Release)** | Downloads `loud-kid-audio` at the pinned commit (the app uses its Loud Kid look and fonts), builds and runs `CampusTimelineTests`, builds the `Campus` app, plays the demo song through the engine offline in Song and Pattern mode (`Campus --bounce`, fails if the result is silent or goes silent before the end), then saves the bounce and four screenshots of the window as the `campus-screenshots` artifact on the run's Summary page (best effort: the screenshot step never fails the check). Needs the same `LKA_DEPLOY_KEY` secret as the smoke test. |
| **LoudKidCore smoke test (x64 Release)** | Downloads `loud-kid-audio` at the commit pinned in `cmake/LoudKidAudio.cmake`, builds `tools/lkc-smoke`, and checks it prints `LKC SMOKE PASSED`. |

Both use Visual Studio 2026 on the `windows-2025-vs2026` runner image, set up the 64-bit (x64) compiler, and fail straight away if `cl.exe` is not the x64 one. JUCE is downloaded once per JUCE version and kept in the Actions cache; `JUCE_TAG` in the workflow must match `GIT_TAG` in the CMakeLists files, and the setup step fails if it doesn't.

PRs that only change `docs/` or Markdown files don't start a run, so spec work doesn't use build minutes. A new push to a PR cancels that PR's older run.

## One-time setup: let CI read loud-kid-audio

`loud-kid-audio` is private, so the smoke test needs a key to download it. Until the key is set, that check fails with "LKA_DEPLOY_KEY secret is missing". The key is a **deploy key**: it can only read `loud-kid-audio`, nothing else, and it never expires. Only the repo owner can do this.

1. **Make the key.** In PowerShell on your PC:

   ```powershell
   ssh-keygen -t ed25519 -C "loud-kid-daw CI" -f "$env:USERPROFILE\Desktop\lka-ci-key"
   ```

   Press Enter twice when it asks for a passphrase (CI can't type one). This makes two files on your Desktop: `lka-ci-key` (private) and `lka-ci-key.pub` (public).

2. **Give the public half to loud-kid-audio.** Copy it:

   ```powershell
   Get-Content "$env:USERPROFILE\Desktop\lka-ci-key.pub" | Set-Clipboard
   ```

   Open [loud-kid-audio → Settings → Deploy keys → Add deploy key](https://github.com/KingForADay933/loud-kid-audio/settings/keys/new). Title: `loud-kid-daw CI`. Paste into **Key**. Leave **Allow write access** unticked. Click **Add key**.

3. **Give the private half to loud-kid-daw as a secret.** Copy it:

   ```powershell
   Get-Content "$env:USERPROFILE\Desktop\lka-ci-key" -Raw | Set-Clipboard
   ```

   Open [loud-kid-daw → Settings → Secrets and variables → Actions → New repository secret](https://github.com/KingForADay933/loud-kid-daw/settings/secrets/actions/new). Name: `LKA_DEPLOY_KEY`. Paste into **Secret** (it starts with `-----BEGIN OPENSSH PRIVATE KEY-----`). Click **Add secret**.

4. **Delete both files** from your Desktop. GitHub has what it needs.

5. **Re-run the failed check:** on the PR's **Checks** tab, **Re-run failed jobs**.

To revoke CI's access later, delete the deploy key in loud-kid-audio. Once both repos are public, the key and this step can go.

## Cost

The repos are private, so runs come out of your account's monthly GitHub Actions allowance, and Windows minutes cost more than Linux ones. A run takes roughly 10 to 20 minutes per Windows job, most of it compiling JUCE. Usage is at [github.com/settings/billing](https://github.com/settings/billing). If it gets tight, the docs-only skip and run cancelling above already help, and a compiler cache is the next step.
