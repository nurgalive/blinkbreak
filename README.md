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

- Stage 1 (Project Foundation): complete
  - Build system with CMake and Visual Studio 2022
  - Basic `Timer` class with full test coverage
  - Code formatting with clang-format
- Stage 2 (State Machine Implementation): complete
  - Events and `StateMachine` implemented
  - Unit tests added for transitions, callbacks, and workflows
  - `main.cpp` demonstrates basic state transitions
- Stage 3 (Configuration System): complete
  - Configuration types, manager, and validation added
  - Default config JSON added under `resources/config`
  - Unit tests added for parsing, validation, and file IO
  - `main.cpp` demonstrates config load/validate flow
- Stage 4 (Message Provider and Break Scheduler): complete
  - `MessageProvider` with sequential and random rotation
  - `BreakScheduler` for coordinating short and long breaks
  - Full unit test coverage (25+ new tests)
  - 80 tests total passing
- Stage 5 (Basic Slint UI): complete
  - Slint UI framework integration
  - Main window with timer display and controls
  - `AppController` orchestrating UI and core logic
  - Timer thread with periodic updates
- Stage 6 (System Tray Integration): complete
  - Platform abstraction layer for cross-platform support
  - Windows tray icon implementation with Win32 API
  - `TrayManager` with context menu (Show, Start/Pause, Skip, Settings, Quit)
  - Tooltip status updates showing time until break
  - Full integration with `AppController`
  - Bug fix #1: Menu now updates correctly when resuming from paused state
  - Bug fix #2: Window minimizes to tray on close instead of quitting app
- Stage 6B (UI Tests for Slint): complete
  - Headless UI tests for `MainWindow`, `SettingsDialog`, and `TimerDisplay`
  - UI tests registered separately (CTest label: `ui`, prefixed with `ui_`)
  - Documented UI test commands and component coverage
- Stage 7 (Break Overlay Window): complete
  - `BreakOverlay` Slint file with dimming, message, and countdown
  - `OverlayManager` wiring for show/hide and actions
  - UI + unit tests added for overlay and break countdown
- Stage 7B (Stability & Asset Pipeline): complete
  - Fixed Slint cross-thread UI update memory-graph panics using `ComponentWeakHandle`
  - Re-wrote SVG icon pipeline using `sharp` and manual ICO packing for crisp taskbar visuals
  - Added script documentation and optimized git tracking
- Stage 8 (Multi-Monitor Support): complete
  - Extended overlay system to optionally display on all connected monitors using physical Win32 geometry
  - Added `MonitorManagerWin` for precise per-monitor DPI and position logic
  - Added a configuration toggle to restrict the overlay to the primary monitor
  - **Note**: Currently, GPU acceleration is not working with portrait monitors
- Stage 9 (Idle Detection): complete
  - `IIdleDetector` interface with lifecycle management and callbacks
  - `IdleDetectorWin` implementation using `GetLastInputInfo` Win32 API
  - Auto-pause timers when user is idle (configurable via settings)
  - Auto-reset timers on idle (optional, configurable)
  - Auto-resume when user becomes active
  - Settings UI for idle detection (enable/disable, threshold, pause/reset options)
  - Theme support added for follow-system, light, and dark modes in the main window and settings dialog
  - Bug fix #3: Replaced overlay std-widget buttons with custom action buttons to stop a `slint_cpp.dll` crash during fullscreen multi-monitor overlays
  - Validated 3 consecutive 10-second short-break overlay cycles with the roaming config, including the portrait monitor, with no crash
  - 135 unit tests + 23 UI tests = 158 tests total

## Building

### Prerequisites

- CMake 3.31 or later (required by Glaze 9)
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

Every executable gets the DLLs it needs (spdlog, Slint) copied next to it after each build, by `blinkbreak_copy_runtime_dlls()` in `cmake/BlinkBreakRuntimeDlls.cmake`.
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

A `compile_commands.json` is required for clangd.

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

```bash
# Debug build (Visual Studio generator)
build/debug/src/Debug/blinkbreak.exe

# With version flag
build/debug/src/Debug/blinkbreak.exe --version

# Release version
\build\release\src\Release\blinkbreak.exe

```

## Project Structure

- `src/` - Source code
  - `core/` - Core business logic
  - `ui/` - UI integration
  - `platform/` - Platform-specific code
- `include/` - Public headers
- `tests/` - Unit, UI, and integration tests (`tests/ui` contains Slint UI tests)
- `ui/` - Slint UI files
- `resources/` - Icons and assets

## License

MIT License
