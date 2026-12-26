# BlinkBreak

<!--toc:start-->

- [BlinkBreak](#blinkbreak)
  - [Features](#features)
  - [Progress](#progress)
  - [Building](#building)
    - [Prerequisites](#prerequisites)
    - [Build Commands](#build-commands)
      - [Ninja build and compile commands](#ninja-build-and-compile-commands)
      - [Debug dev build](#debug-dev-build)
      - [Configure and Build Release](#configure-and-build-release)
      - [Release Package](#release-package)
    - [UI Tests](#ui-tests)
    - [UI Test Hook Examples](#ui-test-hook-examples)
    - [Clangd support](#clangd-support)
    - [Clang-Format](#clang-format)
    - [Static Analysis](#static-analysis)
    - [Sanitizers](#sanitizers)
    - [Coverage](#coverage)
    - [API Documentation](#api-documentation)
    - [Pre-commit Hooks](#pre-commit-hooks)
    - [Continuous Integration](#continuous-integration)
    - [Running](#running)
  - [Project Structure](#project-structure)
  - [License](#license)

A lightweight, cross-platform eye strain prevention application.

## Features

- Configurable short and long break reminders
- Non-intrusive overlay notifications
- System tray integration, with the time until the next break, a break on demand, skipping the next one, and pauses that end by themselves
- An optional sound when a break ends
- Your own break messages, and a preview of the break screen
- Multi-monitor support
- Idle detection (auto-pause when away or when the PC is locked)
- Do Not Disturb awareness, and breaks that wait until a call is over

## Progress

[docs/STAGES.md](docs/STAGES.md) has the stage-by-stage history, the current test status and the open work.

Known limitation: Slint's GPU renderers draw portrait monitors stretched or misrotated, so BlinkBreak uses the software renderer (`SLINT_BACKEND=winit-software`) by default.

## Building

### Prerequisites

- CMake 3.31 or later
- Visual Studio 2022 (MSVC with C++23 support)
- Rust 1.95 or later (builds Slint)
- Slint 1.19 or later (optional, for UI development)
- Clang-Format 15 or later (optional, for code formatting)
- Gtest 1.18 or later (for unit testing)
- Spdlog 1.17 or later (for logging)
- Glaze 9.1 or later (for JSON parsing)

### Build Commands

Presets use the Visual Studio 17 2022 generator (multi-config).

#### Ninja build and compile commands

Run with ninja:

```bash
cmake --preset ninja-debug
cmake --build --preset ninja-debug
```

Run the tests from the Ninja build (there is no `ninja-debug` test preset):

```bash
ctest --test-dir build/ninja-debug --output-on-failure
```

Every executable gets the DLLs it needs (Slint) copied next to it after each build, by `blinkbreak_copy_runtime_dlls()` in `cmake/BlinkBreakRuntimeDlls.cmake`.
Add that call for any new executable target, or it fails to start with `0xC0000135` (DLL not found).

The Ninja build also writes the compilation database for clangd (see [Clangd support](#clangd-support)).

#### Debug dev build

```bash
# Configure (Debug)
cmake --preset=debug --fresh

# Configure with Rust (with explicit paths)
$toolchain = "$env:USERPROFILE\.rustup\toolchains\stable-x86_64-pc-windows-msvc\bin"
cmake --preset=debug --fresh `
  -DRust_COMPILER="$toolchain\rustc.exe" `
  -DRust_CARGO="$toolchain\cargo.exe"

# Build
cmake --build --preset=debug

# Run tests
ctest --preset=debug

# Run tests verbosely
ctest --preset=debug --output-on-failure -V

# Run only UI tests (Slint UI components)
ctest --preset=debug -L ui

# Run UI tests by name prefix
ctest --preset=debug -R "^ui_"

# Save test output to file
ctest --preset=debug -V > test_output.txt
```

#### Slint Live Preview (Debug Builds)

The `debug` and `ninja-debug` presets build Slint with its interpreter and live preview (`SLINT_FEATURE_LIVE_PREVIEW`).
In these builds, `blinkbreak.exe` loads the `ui/*.slint` files at run time and reloads a file when you save it.
UI changes then show up in the running app without a rebuild, with the real timers and settings still connected.

1. Build with `cmake --build --preset=debug` and start `build/debug/src/Debug/blinkbreak.exe`.
2. Edit and save a file under `ui/`, for example `ui/main_window.slint`.
3. The open windows update in place.

C++ changes still need a rebuild, and so do new properties or callbacks that C++ code uses.
The `release` and `relwithdebinfo` presets turn the interpreter off, so release binaries contain only the compiled UI.
The UI tests always use the compiled UI.
Switching these options rebuilds Slint in that build directory.

#### Configure and Build Release

```bash
cmake --preset=release
cmake --build --preset=release
```

#### Release Package

```bash
cpack --preset=release
```

This writes a portable ZIP and its SHA-256 file to `build/release/package`: the app, `slint_cpp.dll`, a short `README.txt` and the licenses. Quit a BlinkBreak that runs from `build/release` first, because it keeps the build from replacing `blinkbreak.exe`. [RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md) has the steps of a release, and `scripts/bump_version.ps1` sets the version.

The ZIP does not contain the Microsoft Visual C++ runtime, because the GPL [does not allow shipping it with the program](https://www.gnu.org/licenses/gpl-faq.html#WindowsRuntimeAndGPL). The app needs the [Visual C++ Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe) on the computer.

### UI Tests

UI tests live under `tests/ui` and exercise Slint components without starting the full event loop (headless). Covered components:

- `MainWindow`
- `SettingsDialog`
- `TimerDisplay`
- `BreakOverlay`

Run only UI tests:

```bash
ctest --preset=debug -L ui
```

Run UI tests by name prefix:

```bash
ctest --preset=debug -R "^ui_"
```

### UI Test Hook Examples

Use simple, exported properties and callbacks so UI tests can drive logic without a window:

- Computed UI state: expose as `out property` (for example, a start/pause label derived from `is-running`).
- Validation state: expose as `in-out property` for the message plus a derived `out property` flag.
- User actions: wire `callback` declarations and test with generated `invoke_*` methods.

### Clangd support

clangd reads `build/ninja-debug/compile_commands.json`, which `.clangd` names as its `CompilationDatabase`. CMake writes it when it configures the ninja debug preset, and the build generates the Slint headers the sources include:

```bash
cmake --preset ninja-debug
cmake --build --preset ninja-debug
```

The database holds absolute paths for one checkout, so it is not committed. CMake rewrites it on every configure, including the automatic one after a `CMakeLists.txt` change, so it stays in step with the source list.

### Clang-Format

Dry run to check formatting:

```powershell
Get-ChildItem -Recurse -Include *.cpp,*.hpp src,tests,include | ForEach-Object { clang-format --dry-run -Werror $_.FullName }; clang-format --version
```

Apply formatting:

```powershell
Get-ChildItem -Recurse -Include *.cpp,*.hpp src,tests,include | ForEach-Object { clang-format -i $_.FullName }; clang-format --version
```

### Static Analysis

```powershell
.\scripts\run_analysis.ps1 -BuildFirst       # clang-tidy over src/ and include/
.\scripts\run_analysis.ps1 -Filter src/core  # only some files
```

It reads the `ninja-debug` compilation database and the checks in `.clang-tidy`, where every enabled check is an error and every disabled one has a reason. A full run takes about three minutes, nearly all of it in the static analyzer on `app_controller.cpp`.

cppcheck runs as a [pre-commit hook](#pre-commit-hooks) over the same folders and takes a few seconds: `pre-commit run cppcheck --all-files`. The checks it leaves out are in `.cppcheck-suppressions`, with the reasons.

### Sanitizers

```powershell
cmake --preset=asan
cmake --build --preset=asan  # its own build folder, so the first build compiles Slint
ctest --preset=asan          # all tests except perf_
```

The `asan` preset builds BlinkBreak, its C++ dependencies and the tests with AddressSanitizer and UndefinedBehaviorSanitizer. A test fails at the first error, with a stack trace in its output. It needs LLVM (`clang-cl`). Slint's DLL is not instrumented. Memory leaks are not found, because LeakSanitizer does not exist for Windows.

On Linux, for example in WSL, the `linux-core` preset builds `src/core` and its tests with LeakSanitizer as well. The rest of the app needs Windows. It takes GCC 13 and CMake 3.31:

```bash
cmake --preset=linux-core
cmake --build --preset=linux-core --parallel
ctest --preset=linux-core
```

### Coverage

```powershell
.\scripts\run_coverage.ps1        # line coverage of src/core, fails below 80 %
.\scripts\run_coverage.ps1 -Html  # also build/coverage/coverage-report/html/index.html
```

It needs LLVM (`clang-cl`, `llvm-profdata`, `llvm-cov`) and uses the `coverage` preset, which turns on `BLINKBREAK_ENABLE_COVERAGE` and has its own build folder. Only the unit tests are counted.

### API Documentation

```powershell
winget install DimitriVanHeesch.Doxygen
doxygen  # in the repository root; writes build/doxygen/html/index.html
```

It fails when a public class, function or member has no comment.

### Pre-commit Hooks

```powershell
pre-commit install          # once per clone: file checks and commit message checks
pre-commit run --all-files  # check everything, not only what is staged
```

The hooks format C++ code, run cppcheck, check the license headers, spelling, Markdown and YAML, and look for secrets and stray whitespace. Some of them fix the file and stop the commit; stage the file again and repeat it. The clang-format version in `.pre-commit-config.yaml` should be the one you have installed. Add words that codespell should ignore to `cspell_words.txt`, one per line.

### Continuous Integration

`.github/workflows/ci.yml` runs for every push to `main` and every pull request:

| Job                       | Checks                                                                                                |
| ------------------------- | ----------------------------------------------------------------------------------------------------- |
| Hooks and commit messages | All pre-commit hooks on all files, the message of every new commit, the version in both files         |
| Tests                     | The debug build and all tests; the performance tests run alone and get three tries                    |
| Release package           | The release build, the content and size of the ZIP, a start of the app in it, the third-party notices |
| clang-tidy                | `scripts/run_analysis.ps1`                                                                            |
| Coverage of src/core      | `scripts/run_coverage.ps1`                                                                            |
| Tests with sanitizers     | The `asan` build and all tests but the performance tests                                              |
| Leak check of src/core    | The `linux-core` build and its tests, on Ubuntu                                                       |

The Release package job keeps the ZIP as the artifact `BlinkBreak-win64`. `.github/workflows/release.yml` runs when a tag `vX.Y.Z` is pushed: it takes that ZIP from the CI run of the tagged commit and makes a draft release, which you publish by hand.

### Running

Config location:
On Windows: `%APPDATA%\BlinkBreak\config.json`
Example: `C:\Users\<your-username>\AppData\Roaming\BlinkBreak\config.json`

Everything in it can also be changed in the Settings tab, except `rotate_messages`. If the file cannot be read, or has values that cannot be used, BlinkBreak uses the defaults for them, says so in Settings and keeps your file as `config.json.broken`.

BlinkBreak is a GUI app without a console window. It logs to `%APPDATA%\BlinkBreak\logs\blinkbreak.log` (rotated at 1 MB, three old files kept); follow it with `Get-Content -Wait`. The level is `info` in Release and `debug` in Debug builds; `--log-level <level>` or the `BLINKBREAK_LOG_LEVEL` environment variable change it (`trace`, `debug`, `info`, `warn`, `error`, `critical`, `off`). Only one copy runs per Windows session: starting it again shows the running copy's window. Set `"start_minimized": true` in `config.json` to start with only the tray icon.

```bash
# Debug build (Visual Studio generator)
build/debug/src/Debug/blinkbreak.exe

# With version flag (prints to the console that started it)
build/debug/src/Debug/blinkbreak.exe --version

# With more logging
build/debug/src/Debug/blinkbreak.exe --log-level trace

# Release version
\build\release\src\Release\blinkbreak.exe

```

## Project Structure

- `src/` - Source code
  - `core/` - Core business logic
  - `ui/` - UI integration
  - `platform/` - Platform-specific code
- `include/` - Public headers
- `tests/` - Unit, UI, app and integration tests (`tests/ui` contains Slint UI tests, `tests/app` the `AppController`, `OverlayManager` and `TrayManager` tests, `tests/support` the shared harness and mocks)
- `ui/` - Slint UI files
- `resources/` - Icons and assets

## License

Copyright © 2026 nurgalive

BlinkBreak is free software: you can redistribute it and change it under the terms of the [GNU General Public License, version 3](LICENSE) (`GPL-3.0-only`). It comes without any warranty. The license also covers the logos and icons in `resources/`.

The release package also contains third-party software under its own licenses, listed in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). Slint is used under its GPLv3 option.
