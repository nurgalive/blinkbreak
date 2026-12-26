# BlinkBreak Agent Guide

BlinkBreak is a Windows tray app that reminds people to take short and long breaks from the screen. It shows a dimmed full-screen overlay on every monitor during a break, a toast before it, and pauses when the user is idle or in Do Not Disturb.

This file is what a coding agent needs to work in the repository. Other docs:

- [README.md](README.md): build setup, clangd, clang-format, live preview, running the app.
- [docs/COMMIT_CONVENTIONS.md](docs/COMMIT_CONVENTIONS.md): commit message format and the scope table.
- [docs/STAGES.md](docs/STAGES.md): implementation history by stage, open work, and where progress notes go.
- [RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md): the steps of a release.

## Table of Contents

- [BlinkBreak Agent Guide](#blinkbreak-agent-guide)
  - [Table of Contents](#table-of-contents)
  - [Technology Stack](#technology-stack)
  - [Architecture](#architecture)
  - [Repository Layout](#repository-layout)
  - [Build and Test](#build-and-test)
  - [Running the App](#running-the-app)
  - [Rules for Coding Agents](#rules-for-coding-agents)
    - [Commit Messages](#commit-messages)
  - [Pitfalls](#pitfalls)
    - [Slint](#slint)
    - [Windows Platform Layer](#windows-platform-layer)
    - [Build System](#build-system)
    - [Configuration](#configuration)
    - [Tests](#tests)

## Technology Stack

| Component     | Technology                                                        |
| ------------- | ----------------------------------------------------------------- |
| Language      | C++23, MSVC (Visual Studio 2022)                                  |
| Build         | CMake 3.31+, presets for Visual Studio 17 2022 and Ninja          |
| GUI           | Slint 1.19.1                                                      |
| JSON config   | Glaze 9.1.0                                                       |
| Logging       | spdlog 1.17.0                                                     |
| Notifications | WinToast 1.3.2                                                    |
| Tests         | GoogleTest / GoogleMock 1.18.0                                    |
| Code style    | `.clang-format` (Google-based, Allman braces, 2 spaces, 100 cols) |

All dependencies come from `FetchContent` in the root `CMakeLists.txt`; bump a version by changing its `GIT_TAG`.

## Architecture

| Target                | Directory       | Contents                                                                                                                                                                                                                                                                                     |
| --------------------- | --------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `blinkbreak_core`     | `src/core`      | `Timer`, `StateMachine`, `ConfigManager` + `config_types.hpp`, `MessageProvider`, `BreakScheduler`, `break_timeline.hpp`, `SettingsForm`, `message_list.hpp`, `UsageHistory` and its report, `SavedState`, `break_sounds.hpp`, local time, command line, logger setup. No UI or Win32 code.  |
| `blinkbreak_platform` | `src/platform`  | Interfaces in `platform_interface.hpp` (`ITrayIcon`, `IMonitorManager`, `IIdleDetector`, `INotificationManager`, `IDndDetector`, `ICallDetector`, `ISingleInstance`, `ILaunchAtLogin`, `IUrlOpener`, `ISoundPlayer`) with `Create*()` factories; Win32 backends in `windows/`; a no-op tray. |
| `blinkbreak_ui`       | `src/ui`, `ui/` | `AppController` (wires everything together), `OverlayManager` (one overlay window per monitor), `TrayManager`, and the Slint files.                                                                                                                                                          |
| `blinkbreak`          | `src/main.cpp`  | Entry point: picks the Slint backend, parses arguments, takes the single-instance lock, sets up logging, runs `AppController`.                                                                                                                                                               |

Threads: the UI thread runs the Slint event loop. `AppController`'s timer thread advances the scheduler. The idle, DND and call detectors each poll on their own thread. Anything that touches Slint goes back to the UI thread through `slint::invoke_from_event_loop` (see [Slint](#slint)). So does anything that touches the tray: `TrayManager` and `ITrayIcon` are not thread-safe, and `TrayManager` logs an error (and asserts in debug builds) when called from another thread. The idle detector's callbacks are relayed to the UI thread for this reason.

The scheduler's break start, break end and warning callbacks run on the timer thread while it holds `AppController::scheduler_mutex_`, a plain `std::mutex`. Post anything from a callback that locks it again, such as `OnSkip` or `OnSnooze`, with `slint::invoke_from_event_loop`; calling it directly deadlocks. `StateMachine` has its own mutex and runs its state change callback under it, and `AppController`'s callback locks `mutex_`. The lock order is `scheduler_mutex_`, then the state machine, then `mutex_`; never the other way round. Process a state event and make the matching scheduler call under one `scheduler_mutex_` lock, so the timer thread cannot start or end a break between them.

The state machine has the states Idle, Running, Paused, Snoozed and BreakActive. `BreakScheduler` runs the short-break, long-break and snooze timers.

## Repository Layout

```plain
src/core/          core logic (blinkbreak_core)
src/platform/      platform interfaces, windows/ backends, null_tray_icon.cpp, url_opener.cpp
src/ui/            AppController, OverlayManager, TrayManager, ui_thread (PostToUiThread), slint_generated_odr_guard.cpp
src/main.cpp       entry point
include/blinkbreak/  types.hpp, events.hpp, version.hpp, path_text.hpp, app_id.hpp
ui/                main_window.slint, overlay.slint, components/ (header bar, timer display with the timeline, settings dialog, about section, statistics view, action button, segmented control, stat tile, colors, typography)
tests/unit/        blinkbreak_tests
tests/app/         blinkbreak_app_tests: AppController, OverlayManager, TrayManager (prefix app_)
tests/integration/ blinkbreak_integration_tests: cross-component flows through TestHarness
tests/support/     blinkbreak_app_test_support: TestHarness, mock_platform.hpp, Slint testing backend; temp_dir.hpp
tests/performance/ blinkbreak_performance_tests
tests/ui/          blinkbreak_ui_tests: headless Slint component tests
resources/         icons, sounds/, blinkbreak.rc, sounds.rc, config/default_config.json
cmake/             BlinkBreakRuntimeDlls.cmake, BlinkBreakBuildInfo.cmake (build date and commit), BlinkBreakCoverage.cmake, BlinkBreakSanitizers.cmake (ASan and UBSan), BlinkBreakPackaging.cmake (install rules and CPack)
scripts/           icon conversion, end sounds, Dr. Memory runner, clang-tidy, coverage, package check, third-party notices, version bump
.github/workflows/ ci.yml (hooks, tests, package, clang-tidy, coverage, sanitizers, leak check), release.yml (draft release from a tag)
docs/              commit conventions, stage history
tmp/               ignored scratch space for logs and manual runs
```

## Build and Test

```powershell
cmake --preset=debug                      # configure (not --fresh, see Build System pitfalls)
cmake --build --preset=debug
ctest --preset=debug --output-on-failure  # all tests

ctest --preset=debug -L ui                # Slint UI tests only (prefix ui_)
ctest --preset=debug -R "^app_"           # AppController, OverlayManager, TrayManager
ctest --preset=debug -R "^integration_"
ctest --preset=debug -R "^perf_"
build/debug/tests/Debug/blinkbreak_tests.exe --gtest_filter="BreakSchedulerTest.*"

cmake --preset ninja-debug; cmake --build --preset ninja-debug       # Ninja build; clangd reads its database
ctest --test-dir build/ninja-debug --output-on-failure               # no ninja-debug test preset

cmake --preset=release; cmake --build --preset=release               # no tests, no Slint interpreter
cpack --preset=release                                               # portable ZIP in build/release/package

cmake --preset=asan; cmake --build --preset=asan                     # ASan and UBSan (clang-cl)
ctest --preset=asan                                                  # all tests except perf_
# On Linux or WSL: cmake, build and ctest with the linux-core preset, for leaks in src/core

.\scripts\run_analysis.ps1                                           # clang-tidy, 0 findings expected
pre-commit run cppcheck --all-files                                  # cppcheck over src/ and include/
doxygen                                                              # fails on a public item without a comment
.\scripts\run_coverage.ps1                                           # src/core line coverage, at least 80 %
```

The last full run had 820 tests: 818 passed and the 2 system tests skipped (see [Tests](#tests)). Check formatting with the clang-format command in [README.md](README.md#clang-format).

## Running the App

- Binaries: `build/debug/src/Debug/blinkbreak.exe`, `build/release/src/Release/blinkbreak.exe`. They are GUI-subsystem apps with no console. `--version` prints the version to the parent console and exits.
- The log is `%APPDATA%\BlinkBreak\logs\blinkbreak.log`, next to the config, so a test `APPDATA` folder gets its own log. The level defaults to `debug` in Debug builds and `info` in Release; `--log-level <level>` or `BLINKBREAK_LOG_LEVEL` override it. stdout gets the log too when it is redirected.
- Only one instance runs per logon session (mutex `Local\BlinkBreak.SingleInstance`). A second start asks the first to show its main window and exits with code 0 without logging, so quit a running copy (including your own everyday one) before a manual test.
- The app reads and writes `%APPDATA%\BlinkBreak\config.json`, and keeps the usage history in `statistics.json` and the end of a timed pause in `state.json` next to it. For manual tests, point `APPDATA` at a folder under `tmp/` with a short-interval config (for example `short_break.interval` 8 s, `duration` 4 s, `auto_start` true), so the user's real config is not touched. For toasts, also create `Microsoft\Windows\Start Menu\Programs` in that folder: WinToast saves its shortcut there and does not create the folder, so without it `WinToast: initialize failed` is logged and no toast is shown.
- To drive the app with UI Automation, find the window titled `BlinkBreak` with `EnumWindows`: `Process.MainWindowHandle` is winit's hidden `Winit Thread Event Target` window. Only controls on screen are in the accessibility tree, so select the tab and scroll before searching for one; posting `WM_MOUSEWHEEL` to the window scrolls without moving the pointer, but winit applies it at the last pointer position it saw. Run such scripts from PowerShell 7 (`pwsh`): Windows PowerShell 5.1 is not DPI-aware, and its screen coordinates are off by the display scale. Keep the window inside the screen, as `PrintWindow` leaves the part outside it blank. The options of a segmented control are radio buttons: select them with `SelectionItemPattern`, as they have no `InvokePattern`. Wait about half a second between focusing a field, setting its value and leaving it, or its `changed has-focus` handler sees no change and nothing is saved. `PrintWindow` with `PW_RENDERFULLCONTENT` captures the window even when it is covered.
- To choose a tray menu entry from a script, post `WM_USER + 1` with `WM_RBUTTONUP` as `lParam` to the `BlinkBreakTrayWindow` window, wait for the `#32768` menu window, then post `MN_SELECTITEM` (`0x1E5`, entry position with separators counted) and Enter to it. Arrow keys are unreliable, because they start from the entry under the mouse. Check the `Tray: ...` line in the debug log for what ran.
- A scratch `APPDATA` does not cover the registry: the **Start with Windows** switch writes the real `BlinkBreak` value in `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, pointing at the build you run. Turn it off again after a manual test.
- Exit through the tray menu's **Quit**. Closing the main window only hides it, and a `WM_QUIT` posted to the UI thread does not end the app.
- Environment switches for diagnosis: `BLINKBREAK_LOG_LEVEL`, `BLINKBREAK_DISABLE_TRAY` and `BLINKBREAK_DISABLE_DND` (any non-empty value except `0`), and `SLINT_BACKEND` to override the default `winit-software` renderer.
- Memory checks: run the `asan` build, `build/asan/src/blinkbreak.exe`, with `ASAN_OPTIONS=log_path=<file>`, because the app has no console. No such file afterwards means no error. Dr. Memory (`scripts/run_drmemory.ps1`) is of no use on Windows 11 24H2 (seen on 26100.10191 with 2.6.20434 and 2.6.20799): it crashes at startup, and with copies of the system DLLs in its `bin64\release` folder, the workaround until then, `blinkbreak.exe --version` ends with `0xc0000374`, and even a program that only prints a line gets an "invalid heap argument" error.

## Rules for Coding Agents

1. Write tests with every behaviour change: unit tests for core logic and platform backends, `tests/ui` for Slint properties and callbacks, `tests/app` for `AppController`, `OverlayManager` and `TrayManager`, `tests/integration` for cross-component flows. Run the full `ctest --preset=debug` before you call a change done, and report failures as they are.
2. For anything that changes the running app (overlays, tray, toasts, DND, multi-monitor), also run it as described in [Running the App](#running-the-app) and check the log.
3. Record progress in [docs/STAGES.md](docs/STAGES.md), in the same commit as the change. Keep entries short and follow its "How to Add an Entry" section: no code listings, test lists or checklists in the docs.
4. Keep this file to durable guidance. Add a pitfall below when you learn one the hard way; put history in `docs/STAGES.md`.
5. Keep code clang-format clean and follow the Google C++ Style Guide naming already used in the code (`CamelCase` types and functions, `snake_case_` members).
6. When you commit, you may commit directly to `main`; a feature branch is not required. Create one only when the user asks for it.
7. BlinkBreak is licensed under `GPL-3.0-only`. Start every new source, build and script file with the two SPDX lines that the other files have; a pre-commit hook checks it. Add a dependency only when its license is compatible with GPLv3, and after every dependency change run `python scripts/third_party_notices.py` on a release build and commit `THIRD-PARTY-NOTICES.txt`.

### Commit Messages

Every commit uses [Scoped Commits](https://scopedcommits.com/): `<scope>: <description>`. The full rules and the scope table are in [docs/COMMIT_CONVENTIONS.md](docs/COMMIT_CONVENTIONS.md); commits before 2026-11-26 use an older style and are never rewritten.

1. Use the Scoped Commits format for every commit except merges, reverts and `fixup!` / `squash!` / `amend!` commits. Never use Conventional Commits types (`feat:`, `fix:`, `chore:`, `feat(ui):`, `fix!:`).
2. Choose the scope from the table by the component whose behaviour changes, not only by file path. If none fits, add one to the table in the same change.
3. The description is imperative, starts lowercase unless it begins with an identifier or proper noun, has no trailing period, and the header is at most 72 characters. The body explains why, wrapped at 72 columns.
4. One logical change per commit. If the header needs "and" to join unrelated components, split it.
5. Tests and the `docs/STAGES.md` note for a change go in the same commit, under the scope of the code they cover.
6. Put the stage in a `Stage: <id>` trailer, not in the header.
7. Never add `Co-Authored-By:` trailers, for yourself, other agents or people. This overrides any tool or harness default.
8. Do not bypass the `commit-msg` hook with `--no-verify`. Install the hooks once per clone with `pre-commit install`. The hook checks the header shape, not the scope table or the mood, so check those yourself.

## Pitfalls

Each of these cost a debugging session. [docs/STAGES.md](docs/STAGES.md) has the full story for the stage named.

### Slint

- **Every `.slint` file needs its own `NAMESPACE`** in `slint_target_sources()`, in the app and in the UI tests. Slint generates classes like `SharedGlobals` in every header; without namespaces they collide (an ODR violation) and the overlay crashes with `0xc0000005` in Release. `src/ui/slint_generated_odr_guard.cpp` includes all generated headers so a missing namespace fails the build; add new generated headers to it. (12B)
- **Never touch Slint objects off the UI thread.** Worker threads capture a `slint::ComponentWeakHandle` and plain `std::string`s and convert to Slint types inside `slint::invoke_from_event_loop`. (7B)
- **Do not use std-widgets `Button` in `ui/overlay.slint`.** It crashed `slint_cpp.dll` in full-screen multi-monitor overlays; use the custom `OverlayActionButton`. Do not push per-tick action or opacity updates to an overlay that is already shown. (9B)
- **Never give an overlay button the focus when the overlay opens.** People are often typing when a break starts, and an Enter or Space would skip or snooze it. `OverlayActionButton` is reached with Tab and has `focus-on-click: false`. (15)
- **Slint hides a window that is asked to close** (Alt+F4, Close in the taskbar) unless it has an `on_close_requested` handler. The overlays return `KeepWindowShown`, or Alt+F4 ends the break screen on a monitor although skipping is not allowed. (23)
- **An overlay can be visible without a break**, as a preview from the settings. Call `Show()`, `ShowPreview()` and `Hide()` from `AppController` with `scheduler_mutex_` held: they only post, and without the lock a `Hide()` for the preview can land behind the `Show()` of a break that starts at that moment. (23)
- **Multi-monitor overlays:** one window per monitor, placed with `set_position` and `set_size` in physical pixels from Win32 before `set_fullscreen(true)`. `set_fullscreen` alone only covers the primary monitor. (8)
- **Renderer:** `main.cpp` defaults `SLINT_BACKEND` to `winit-software`, because the GPU renderers draw portrait monitors stretched or misrotated. (8)
- **The software renderer draws a `Path` only with Slint's `software-renderer-path` feature**, which this build leaves off (turning it on rebuilds Slint), so a `Path` is silently not drawn. Draw rings and arcs with a conic gradient in a rounded `Rectangle`, and icons from rectangles, as `SettingsIcon` does. (18, 27)
- **A translucent border shows on a fill of the same color**, because the border is drawn over the fill. The colors in `AppColors` are translucent, so give a filled shape no border. (27)
- **`changed` handlers run later, from the event loop**, not inside the C++ setter. A C++ flag set around property writes cannot suppress them, and they fire for writes from C++ as well as for user input. Trigger saves from user actions instead (`toggled`, `accepted`, focus loss); the settings tab does this. (12F)
- **Live preview** (debug presets) applies only to `blinkbreak_ui`; the UI tests always use the compiled UI. New properties or callbacks used from C++ still need a rebuild. (12C)
- **An explicit `min-height` on an element replaces the minimum its child layout gives it**, so the element stops growing with its content: a settings row with one drew its error note over the next row. Put the limit on the inner layout instead. (16)
- **Slint's generated structs leave `int`, `float` and `bool` fields uninitialized.** Write `StatisticsSummary summary{};`, not `StatisticsSummary summary;`, in the app and in tests: a field left out otherwise holds garbage, which the UI then shows. (20)
- **A `ScrollView` whose content can wrap text gets a binding loop** through the content's minimum width, the scroll view's content width and the text's width. Place and size the content layout explicitly (`x: 0; y: 0; width: parent.width; height: self.preferred-height;`) and set the scroll view's `content-width: self.visible-width;` and `content-height` from the layout, as the Statistics tab does. (20)
- **An element outside a layout is centered in its parent** when it has a size but no `x` or `y`. The pointer area of the charts had no `y: 0` and lay half the height of the labels too low. (20)
- **`ComboBox` and `RadioGroup` assign their own `current-index`** when the user picks an item. That breaks a binding to it, so a value set later from C++ no longer shows. For a choice that C++ also sets, use a control that only reports the choice, like the settings tab's `SegmentedControl`. (16)
- **Typing in a field breaks a plain binding to a model row**, so a later change from C++ no longer shows in it. Use `text <=> row` in the `for`, as the message list does; the model then holds the text while it is typed. Change only the rows that differ: `set_vector()` creates every row again and drops the keyboard focus. (24)
- **Derive the status text, do not store it.** `AppController::StatusTextLocked()` builds it from the state, and `UpdateUI()` shows it in the window and the tray. A stored copy went stale whenever one of the many paths forgot to set it. (22)
- **`Tick()` does not update the window every time**, because waking the event loop costs far more than the update. It posts `UpdateUI()` when `ShownTimes` changes and at least once a second. Add a new value that counts with the scheduler to `ShownTimes`; a test for something that only depends on the clock has to advance a whole second. (12)

### Windows Platform Layer

- **WinToast** must initialize on the UI thread after Slint has set up COM, or COM fails with `RPC_E_CHANGED_MODE`. It initializes lazily, and toast callbacks are relayed to the Slint event loop before they touch app state. (10)
- **WinToast's Start Menu shortcut** (`%APPDATA%\Microsoft\Windows\Start Menu\Programs\BlinkBreak.lnk`) is accepted as long as its AUMI matches; WinToast never checks the target. A shortcut written by another build kept launching that build, so the toast backend deletes a shortcut that starts a different executable before `initialize()`, and WinToast writes a new one. Deleting retries for half a second, because a virus scanner can hold a fresh file open. (14)
- **DND:** `SHQueryUserNotificationState()` alone misses the Windows 11 DND toggle, so `DndDetectorWin` checks WinRT Focus, then the Quiet Hours profile, then the shell API. Only its poll thread queries the OS; `AppController` reads the cached `GetState()` before a toast or an overlay. Never query on the UI or timer thread: the Quiet Hours probe starts `readCloudDataSettings.exe` (50–150 ms), so it runs only when its registry values change (every collection's key, not only `default$`). The poll thread joins the multithreaded COM apartment, and it looks up WinRT factories by name, because C++/WinRT's process-wide factory cache dangles after `uninit_apartment()`. `respect_fullscreen` defaults to `false`, because `QUNS_BUSY` fires for maximized windows. (11)
- **A suppressed break** calls `BreakScheduler::SuppressBreak()`, not `SkipBreak()`: the state machine never entered BreakActive, so `OnBreakEnd` must not fire. Both restart the timers through `RestartIntervalTimers()`, which resets the long timer only after a long break; a path that resets it after a short break can stop long breaks from ever happening. (11)
- **Calls:** Windows records under `HKCU\Software\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore` which apps use the microphone and camera, and `LastUsedTimeStop` is 0 while one does. The same list under `HKLM` is not usable: it has the camera in use whenever Windows Hello recognizes a face. A power cut can leave an entry open, so `CallDetectorWin` ignores uses that began before Windows started. An app has one entry per folder it ran from and per device, so compare ids with `IsSameApp()`. The detector reads the record when Windows reports a change. Ask for the next report (`RegistryWatcher::Arm()`) before reading, not after, or the first change can be missed. (26)
- **A held break is a timer that stands at zero.** `BreakScheduler::GetHeldBreak()` goes by that, so code that extends an interval timer must also start it again. (26)
- **Tray icon:** `TrayIconWin` owns a hidden window for its callbacks. Do not attach it to the Slint main window: Slint can destroy and recreate that HWND (for example with `SLINT_DESTROY_WINDOW_ON_HIDE`), and the tray would lose it. The window must be top-level, not message-only (`HWND_MESSAGE`), because message-only windows miss the `TaskbarCreated` broadcast that Explorer sends after a restart; the tray adds its icon again on that message. It is created on the UI thread, whose Slint event loop dispatches its messages. The context menu is built each time it opens and destroyed when it closes, because `TrackPopupMenu`'s modal loop still runs queued Slint tasks, and one of them can call `SetMenu()`. Set `NIF_SHOWTIP` in every `NIM_ADD` and `NIM_MODIFY`: with `NOTIFYICON_VERSION_4`, Windows hides the tooltip without it. (6, 12)
- **The steady clock runs on while the PC sleeps**, so the first tick after waking can be hours long. `TimerThreadFunc()` sends a gap of 10 seconds or more to `TickAfterSleep()`; do not feed it to the scheduler or the usage history as normal time. (22)
- **The idle detector only reports changes.** A pause that starts or ends while the user is already away gets no callback, so check `PausesForIdleNow()` wherever the timers start again. (22)
- **After a sleep, a UI update can run before the detectors poll again**, and then works with what they knew before it. `IdleDetectorWin::GetLockedTime()` looks at the lock itself when the last poll is old, or a closed lid counts as two breaks. (25)
- **A virus scanner can hold a file that was just written**, and Windows then denies the rename over it. `WriteFileAtomically()` retries for that reason; use it for every file the app saves. (22)

### Build System

- **Avoid `cmake --fresh`.** It clones every dependency again and the next build recompiles Slint (several minutes). A plain `cmake --preset=<name>` picks up preset and `GIT_TAG` changes. Changing Slint feature options also rebuilds Slint. (12E)
- **New executables** need `blinkbreak_copy_runtime_dlls(<target>)`, or they fail to start with `0xC0000135`. (12E)
- **`BUILD_SHARED_LIBS` is a normal variable**, set `OFF` around the GoogleTest, glaze, spdlog and WinToast fetches and unset before Slint, so only Slint is a DLL. Never write it to the cache: Slint's `option(BUILD_SHARED_LIBS ... ON)` already puts `ON` there, and a cache `ON` turns every later dependency into a DLL. A dependency that stops being a DLL leaves its old copy next to the executables; delete it by hand. (13)
- **Do not define `GTEST_LINKED_AS_SHARED_LIBRARY`.** GoogleTest is a static library; the define causes hundreds of `LNK4217` / `LNK4286` warnings. (12E)
- **Sanitizer flags have to reach every C++ target**, dependencies included, so `BlinkBreakSanitizers.cmake` is included before the first `FetchContent`. The MSVC library checks `std::string` and `std::vector` differently with ASan, and the linker refuses to mix the two. clang's ASan also needs the release runtime (`/MD`), so the `asan` preset is a `RelWithDebInfo` build without `NDEBUG`. (29)
- **`src/core` also builds on Linux**, where CI looks for memory leaks (`BLINKBREAK_CORE_ONLY`). Keep Win32 calls in it behind `#ifdef _WIN32`, and add a new test file to the first list in `tests/CMakeLists.txt` only if it needs nothing from `src/platform`. (29)
- **Stale dependency checkouts:** a build directory with `FETCHCONTENT_SOURCE_DIR_<NAME>` in its `CMakeCache.txt` ignores `GIT_TAG` bumps. Clear it with `cmake --preset=<name> -U FETCHCONTENT_SOURCE_DIR_<NAME>`. (12C)
- **CI runs on `windows-2022`**, because the presets need Visual Studio 2022 and `windows-latest` has a newer one. The `ninja-debug` and `coverage` presets name the paths of one PC; CI uses `ci-ninja` and `ci-coverage`, which need a developer shell and build into the same folders. (28)
- **A cache of `_deps` needs `CMakeFiles/fc-stamp` too.** Without it CMake downloads every dependency again, and the new time stamps make Cargo build Slint again. (28)
- **`IncludeBlocks: Regroup` sorts `<shellapi.h>` above `<windows.h>`**, and shellapi.h then fails to compile without the Windows types. Keep such a pair between `// clang-format off` and `// clang-format on`, as `monitor_manager_win.cpp` and `url_opener_win.cpp` do. (18)
- **Line endings:** `.gitattributes` checks out text files with CRLF and `.clang-format` sets `LineEnding: CRLF`. A tool that writes LF lines into a source file makes the clang-format check fail although the code is formatted; `clang-format -i` fixes it, and git shows no diff because the stored text is unchanged. (12E)
- **Dependencies bring install rules of their own**, so BlinkBreak's are in the component `app` and CPack packages only that. An `install()` without `COMPONENT app` is missing from the ZIP. (21)
- **Never package the MSVC runtime DLLs** (`msvcp140.dll`, `vcruntime140*.dll`). Under the GPL they count as system libraries only while they are not distributed with the program. (21)

### Configuration

- **Paths can hold characters outside the ANSI code page** (a user folder named in another script). Never pass `path.string()` or a `char` path to a file API or a log call: MSVC's `path::string()` throws `std::system_error` for such a path, and `std::getenv` and narrow file APIs replace the characters with `?`. Use `PathToUtf8()` for text, wide or `std::filesystem::path` APIs for files, and `.native()` for spdlog file sinks, which are built with `SPDLOG_WCHAR_FILENAMES`. (15)
- **Glaze 9 validates UTF-8.** A hand-edited `config.json` with invalid UTF-8 fails to load, and the app falls back to the defaults. (12D)
- **A config file with problems never stops the app.** `ConfigManager` ignores unknown keys with a warning, `Repair()` replaces invalid values with their defaults, and the original is kept as `config.json.broken`. Validation of a new field therefore needs a valid default. (22)
- **Changing a break interval resets the timers**; other settings keep them running (`BreakScheduler::UpdateConfig`). (9)
- **Adding an end sound** means a WAV file from `scripts/generate_sounds.py`, a line in `resources/sounds.rc` and an entry in `kBreakSounds`. The config stores the id, and an unknown one plays the first sound. (22)
- **Adding a config field** means updating `config_types.hpp` (struct and `glz::meta`), the defaults and validation in `ConfigManager`, `resources/config/default_config.json`, `SettingsForm` and the settings dialog binding in `AppController` if it is shown, and the tests.
- **The settings tab rounds the opacity** to an opaque switch. Minute fields show values that are not whole minutes as minutes:seconds ("0:08"). `ApplySettingsForm` keeps the config value for every field the user did not edit; do not rebuild the config from the form text alone. (12F)

### Tests

- **Tests that write files use `test::MakeTestDir()`** (`tests/support/temp_dir.hpp`), which gives each test a folder of its own. Three suites had fixed names in `%TEMP%`, and two test processes running at once (`ctest -j`, GoogleTest shards) deleted each other's files. (21)
- **Find out what a slow start is made of before raising a limit.** The first use of a Windows facility in a process, such as `std::random_device` (3 to 6 ms), can take longer than all of BlinkBreak's own code. (24)
- **A fake that counts calls counts one that is still running.** `WaitForPoll()` of the idle detector tests went on while the poll had yet to read the clock, and failed now and then on a busy PC. Wait for the end of the call, for example with a call that takes the same lock. (28)
- **`perf_` tests are timing-based** and can fail on a busy machine. Rerun the failing test on its own before you investigate.
- **Every test program that uses Slint installs the testing backend**, the UI tests in `tests/ui/ui_test_backend.cpp`. Without it Slint takes the backend of the system, which opens hidden windows and loads the graphics driver, and Intel's driver now and then crashed the process with `0xc000041d` while it exited, after the test had passed. (14)
- **The testing backend does not run Slint's timers by itself.** Slint puts off work for each new window until they run, and keeps memory for it, which looks like a leak. `PumpSlintEvents()` runs them. (24)
- **Test binaries log to stdout** through spdlog's default logger, and the core logs at info level on every state transition. A benchmark that loops over logging code times the console unless it swaps in a null sink, as `CpuBenchmark` does. (12)
- **Simulated time is fast.** `TestHarness::AdvanceTime()` covers hours in milliseconds, so anything `AppController` does per stretch of time would run that often in a test. Work with a cost, such as saving the usage history, goes by the real clock (`statistics_save_interval`), and tests that need it shorten the interval. (19)
- **UI tests** drive generated components without an event loop. Expose state the tests need as `out` properties and actions as callbacks (see [README.md](README.md#ui-test-hook-examples)).
- **UI tests can point and click** with `window().dispatch_pointer_move_event()` and `dispatch_pointer_press_event()` / `dispatch_pointer_release_event()`, after `window().set_size()`. A test that scans down the window for its target starts below the tab bar, because a click on a tab header switches tabs. (20)
- **`TestHarness` runs the real `AppController`** with mock platform services (`AppControllerOptions::platform`), a config file in a temp folder, no timer thread (`run_timer_thread = false`; `AdvanceTime()` calls `Tick()`) and Slint's testing backend, so no window reaches the screen. After every step it drains the event loop with `PumpSlintEvents()`. (14)
- **Post UI work with `PostToUiThread()`**, not `slint::invoke_from_event_loop`: `PumpSlintEvents()` drains until `PendingUiTaskCount()` is zero, and the harness fails a test that destroys the controller with tasks still queued, since they would run on a dead object. For the same reason `~OverlayManager` closes its windows at once instead of posting `Hide()`. (14)
- **`blinkbreak_app_test_support` compiles the `src/ui` sources again** instead of linking `blinkbreak_ui`, whose debug build uses Slint live preview. Add a new `src/ui` source file to both targets. The Slint testing backend is installed through `slint::cbindgen_private::slint_testing_init_backend()`, because `slint::testing::init()` also needs `SLINT_FEATURE_EXPERIMENTAL`, and turning that on rebuilds Slint. (14)
- **Test configs must pass `ConfigManager::Validate`.** `Save()` validates, and `AppController` falls back to the defaults when the file does not load, so an invalid config in `TestHarness::Initialize()` silently runs the defaults. A bare `AppConfig{}` is invalid (no messages, idle on with a zero threshold); start from `TestHarness::DefaultTestConfig()`. A break must be shorter than its interval. (14)
- **Do not start several `ctest` runs at once right after a build.** They all write the list of discovered tests and break each other's file ("Parse error. Expected a command name"). Run `ctest --preset=debug -N` first; after that, `-R` runs of different suites can go side by side. (23)
- **Tests never show real toasts or start the DND probe by default.** `NotificationManagerWin` takes an `IToastBackend`, `DndDetectorWin` a state query and `IdleDetectorWin` a query for the last input, so unit tests use fakes. A test that reads the real idle time fails when someone uses the mouse. The two tests that use the real system skip unless `BLINKBREAK_SYSTEM_TESTS` is set (any non-empty value except `0`); the toast test points `APPDATA` at a temp folder first, so WinToast never writes a shortcut into the user's Start Menu. (14)
