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
    - [UI Tests](#ui-tests)
    - [UI Test Hook Examples](#ui-test-hook-examples)
    - [Clangd support](#clangd-support)
    - [Clang-Format](#clang-format)
    - [Running](#running)
  - [Project Structure](#project-structure)
  - [License](#license)

A lightweight, cross-platform eye strain prevention application.

## Features

- Configurable short and long break reminders
- Non-intrusive overlay notifications
- System tray integration
- Multi-monitor support
- Idle detection (auto-pause when away)
- Do Not Disturb awareness

## Progress

Stages 1 to 12E are complete. [docs/STAGES.md](docs/STAGES.md) has the stage-by-stage history, the current test status and the open work.

Known limitation: Slint's GPU renderers draw portrait monitors stretched or misrotated, so BlinkBreak uses the software renderer (`SLINT_BACKEND=winit-software`) by default.

## Building

### Prerequisites

- CMake 3.31 or later
- Visual Studio 2022 (MSVC with C++23 support)
- Rust 19.0 or later (optional, for Slint UI integration)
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

Generate and patch compile commands:

```bash
python scripts/update_compile_commands.py
```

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
cmake --preset=release --fresh
cmake --build --preset=release
```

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

A `compile_commands.json` is required for clangd. It holds absolute paths for one checkout, so it is not committed (`.gitignore` lists it); generate your own after cloning and after adding or removing source files.

To generate it safely, run the ninja debug preset and our update script. The script copies the compilation database to the root folder, switches MSVC flags to clang-cl compatible flags, and formats the output properly.

```bash
cmake --preset ninja-debug
cmake --build --preset ninja-debug
python scripts/update_compile_commands.py
```

Verify that `compile_commands.json` now exists at the root of the project.

### Clang-Format

Dry run to check formatting:

```powershell
Get-ChildItem -Recurse -Include *.cpp,*.hpp src,tests,include | ForEach-Object { clang-format --dry-run -Werror $_.FullName }; clang-format --version
```

Apply formatting:

```powershell
Get-ChildItem -Recurse -Include *.cpp,*.hpp src,tests,include | ForEach-Object { clang-format -i $_.FullName }; clang-format --version
```

### Running

Config location:
On Windows: `%APPDATA%\BlinkBreak\config.json`
Example: `C:\Users\<your-username>\AppData\Roaming\BlinkBreak\config.json`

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

MIT License
