# lkc-smoke

Proves that LoudKidCore, the shared code from the plug-in repo, builds and runs inside Campus's build ([Spec 5](../../docs/specs/05-shared-code.md)). A console app: no window, no audio device.

## Windows (VS 2026)

From an "x64 Native Tools Command Prompt for VS 2026", or use the full cmake path from the plug-in repo's AGENTS.md:

```bat
cd C:\Users\Darius\Documents\GitHub\loud-kid-daw\tools\lkc-smoke
cmake -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
build\lkc-smoke_artefacts\Release\lkc-smoke.exe
```

The last line prints a few checks and ends with `LKC SMOKE PASSED`.

The first configure downloads JUCE 9.0.6 and the pinned commit of `loud-kid-audio`. If the `loud-kid-audio` download fails with a sign-in error, point it at your existing clone instead:

```bat
cmake -B build -G "Visual Studio 18 2026" -A x64 -DCAMPUS_LKA_DIR="C:\Users\Darius\Documents\GitHub\loud-kid-audio"
```

CMake then warns that it is using a local clone. That is expected.

## Linux (cloud)

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/lkc-smoke_artefacts/Release/lkc-smoke
```

Needs the same apt packages as the plug-ins (AGENTS.md section 8 in the plug-in repo).
