# BlinkBreak Implementation Stages

A condensed record of how BlinkBreak was built, stage by stage. It keeps the decisions, root causes and validation results that still explain the code. Code listings, step-by-step checklists and per-test lists were dropped: the code and tests in the repository are the reference, and the full original plan is in Git history (`git show ac4c656:AGENTS.md`).

The `Stage: <id>` commit trailer (see [COMMIT_CONVENTIONS.md](COMMIT_CONVENTIONS.md#body-and-trailers)) refers to the stage IDs below.

## Table of Contents

- [BlinkBreak Implementation Stages](#blinkbreak-implementation-stages)
  - [Table of Contents](#table-of-contents)
  - [How to Add an Entry](#how-to-add-an-entry)
  - [Status](#status)
  - [Open Work](#open-work)
  - [Stages 1–4: Core Logic](#stages-14-core-logic)
  - [Stage 5: Basic Slint UI](#stage-5-basic-slint-ui)
  - [Stage 6: System Tray](#stage-6-system-tray)
  - [Stage 6B: Slint UI Tests](#stage-6b-slint-ui-tests)
  - [Stage 7: Break Overlay](#stage-7-break-overlay)
  - [Stage 7B: Thread Safety and Icon Pipeline](#stage-7b-thread-safety-and-icon-pipeline)
  - [Stage 8: Multi-Monitor Support](#stage-8-multi-monitor-support)
  - [Stage 9: Idle Detection, Theme, Overlay Crash Fix](#stage-9-idle-detection-theme-overlay-crash-fix)
  - [Stage 9C: Glaze JSON](#stage-9c-glaze-json)
  - [Stage 9D: Separate Short and Long Reset on Idle](#stage-9d-separate-short-and-long-reset-on-idle)
  - [Stage 10: Toast Notifications](#stage-10-toast-notifications)
  - [Stage 11: Do Not Disturb Detection](#stage-11-do-not-disturb-detection)
  - [Stage 12: Integration Tests, Performance Tests, Dr. Memory](#stage-12-integration-tests-performance-tests-dr-memory)
  - [Stage 12B: Slint 1.19 Upgrade and Overlay Crash Fix](#stage-12b-slint-119-upgrade-and-overlay-crash-fix)
  - [Stage 12C: Slint Live Preview and Dependency Updates](#stage-12c-slint-live-preview-and-dependency-updates)
  - [Stage 12D: Glaze 9.1.0](#stage-12d-glaze-910)
  - [Stage 12E: CMake 3.31 Minimum](#stage-12e-cmake-331-minimum)
  - [Stage 12F: Settings Tab Saves Only User Input](#stage-12f-settings-tab-saves-only-user-input)
  - [Stage 13: Packaging Basics](#stage-13-packaging-basics)
  - [Stage 14: Controller Tests and Test Isolation](#stage-14-controller-tests-and-test-isolation)
  - [Stage 15: Review Fixes](#stage-15-review-fixes)
  - [Stage 16: Settings Tab Layout](#stage-16-settings-tab-layout)
  - [Stage 17: Hidden Settings and Start with Windows](#stage-17-hidden-settings-and-start-with-windows)
  - [Stage 18: Timer and About Tabs](#stage-18-timer-and-about-tabs)
  - [Stage 19: Statistics Tab](#stage-19-statistics-tab)
  - [Stage 20: Statistics Periods, Year Calendar and Clearing](#stage-20-statistics-periods-year-calendar-and-clearing)
  - [Stage 21: Release Tooling](#stage-21-release-tooling)
  - [Stage 22: End Sound, Timed Pauses, Messages in Settings](#stage-22-end-sound-timed-pauses-messages-in-settings)
  - [Stage 23: Break Screen Preview, Skip Next Break](#stage-23-break-screen-preview-skip-next-break)
  - [Stage 24: Message List, Startup and Memory Tests](#stage-24-message-list-startup-and-memory-tests)
  - [Stage 25: Locked PC Counts as Away](#stage-25-locked-pc-counts-as-away)
  - [Stage 26: Breaks Wait During Calls](#stage-26-breaks-wait-during-calls)

## How to Add an Entry

Add a section for a new stage, or a dated "Follow-up" bullet under an existing one, in the same commit as the change. Keep it short:

- **Goal:** one or two sentences.
- **Changes:** the decisions and their reasons, naming files only where it helps. Not a file-by-file changelog.
- **Validation:** the commands run, test totals, and any manual or measured check that backs a decision.

Do not paste source code, test lists or checklists. Update [Status](#status) and [Open Work](#open-work) when they change.

## Status

Stages 1 to 26 are done. The latest full run (`ctest --preset=debug` on 2026-12-23) had 782 tests: 780 passed and the 2 opt-in system tests were skipped. Suites: unit, `app_`, `integration_`, `perf_` and `ui_`.

## Open Work

To try later with the everyday copy (Stages 22, 25 and 26). Note roughly when it happened, then check that time in the log, `%APPDATA%\BlinkBreak\logs\blinkbreak.log`:

- **A call in a browser**, also with a long mute. Expected: `Call started` names the browser, and `Call ended` comes only when the call is over. Firefox can free the microphone while it is muted, and a long mute then looks like the end of the call.
- **Closing the lid** for longer than a short break. Expected: `Short break reset` comes once, and the Statistics tab counts one break, not two.
- **A real sleep and wake-up.** Expected: `No tick for ...s, so the PC slept`, and the time asleep is not added to the screen time.

Left over from Stage 24:

- The message list was not tried with a screen reader.

Before a public release:

- A start of the packaged app on a computer without Visual Studio, with only the Visual C++ Redistributable.
- An installer, and a CI build. Neither exists yet.

Planned in Stage 12 but not done:

- `Doxyfile`, and Doxygen comments on every public class, method and config struct.
- Release size under 15 MB: `blinkbreak.exe` has 2.1 MB and the ZIP 8.3 MB, but unpacked it is 17.8 MB, 15.4 MB of it `slint_cpp.dll`. Decide which number counts.
- A clean Dr. Memory run (the remaining findings are inside Slint's `MainWindow::create`, see Stage 12).

Known problems:

- A UI test process sometimes crashes with `0xc000041d` while it exits, after its test has passed: once in Stage 13 and once in Stage 21, in different tests. 318 repeats in Stage 21 did not show it again.
- Slint keeps about 1.8 KB of every window it has created, also of one that BlinkBreak's code never touched. With 4 monitors and 50 breaks a day that is 0.35 MB a day. Measured with Slint's testing backend; keeping the overlay windows between breaks would avoid it.
- clang-tidy covers `src/` and `include/`, not the tests.

## Stages 1–4: Core Logic

- **1 — Foundation:** CMake presets (Visual Studio 17 2022, multi-config, so binaries land in `build/<preset>/<Config>`), Google-style `.clang-format`, `.clang-tidy`, GoogleTest, `Timer`, and `blinkbreak.exe --version`.
- **2 — State machine:** `StateMachine` (`src/core/state_machine.*`) with Idle, Running, Paused, Snoozed and BreakActive states, transition validation, callbacks and logging; events in `include/blinkbreak/events.hpp`.
- **3 — Configuration:** `config_types.hpp` (break, idle, notification, overlay and app settings), `ConfigManager` with defaults, validation and file persistence, and `resources/config/default_config.json`. The default path is `%APPDATA%\BlinkBreak\config.json`.
- **4 — Messages and scheduler:** `MessageProvider` (sequential or random rotation) and `BreakScheduler` (short and long breaks, warnings, pause/resume, skip, snooze). 80 tests.

## Stage 5: Basic Slint UI

Slint main window (`ui/main_window.slint`, `ui/components/timer_display.slint`) and `AppController`, which wires the UI to the state machine, scheduler and config and runs a timer thread for periodic updates.

## Stage 6: System Tray

- `ITrayIcon` in `platform_interface.hpp`, the Win32 backend `tray_icon_win.*`, and `TrayManager` with a context menu (Show, Start/Pause, Settings, Quit) and a tooltip with the time until the next break.
- Closing the main window hides it instead of quitting; the Slint event loop keeps running with all windows hidden until an explicit Quit.
- The scheduler keeps long-break progress when a short break completes, `UpdateConfig` keeps the running state, and the main window shows separate short and long progress and break counts.
- Follow-up (2026-11-30): the tray menu's **Settings...** did nothing while the main window was hidden or minimized: `OnOpenSettings()` switched to the settings tab but never showed the window. It now calls `ShowMainWindow()` as well. No test covers it, because no test target links `blinkbreak_ui`. Validation: 339/339 tests; in a debug run the main window was closed (hidden), and choosing **Settings...** from the tray menu brought it back on the Settings tab; Quit exited with code 0.
- Follow-up (2026-11-30): the tray icon was fragile. Nothing handled `TaskbarCreated`, so the icon was gone for good after an Explorer restart, and the tray lived on the Slint main window's HWND (Stage 12): when that window was destroyed, `WM_NCDESTROY` cleared the handle and nothing attached a new one. That blocked destroying the main window on hide (`SLINT_DESTROY_WINDOW_ON_HIDE`), the planned fix for stale renders after hide/show.
  - `TrayIconWin` now owns a hidden top-level window again and adds its icon back on `TaskbarCreated`, falling back to `NIM_MODIFY` when the shell still has the icon. Message-only windows do not get that broadcast, which is why the window is top-level. `ITrayIcon::SetHostWindow` and `AppController`'s host-assignment retry are gone; `Run()` shows the tray directly. The shell call is injectable, so unit tests cover the window, the re-add and the callbacks without touching the real notification area.
  - Validation: 347/347 tests (eight new `TrayIconWinTest` cases). A debug run with an isolated `APPDATA`: the tray icon showed, a `TaskbarCreated` sent to the tray window re-added it, the main window was closed (hidden) and a tray double-click showed it again, and the tray menu's Quit exited with code 0. A real Explorer restart with the app running (killing `explorer.exe`, which Windows restarted) logged the re-add, and afterwards the tray still showed the hidden main window and quit the app. Dr. Memory 2.6.20434 first crashed on startup for every program, `whoami.exe` included. Cause: Windows 11 24H2 patches the CFG thunks in system DLLs' `fothk` section with relative jumps that only work at the DLL's boot address, and DynamoRIO's private copies of those DLLs are mapped elsewhere, so their initializers jump into unmapped memory; the workaround is in AGENTS.md. With it, a tray session (start, `TaskbarCreated`, hide and show from the tray, Quit) ran under `-leaks_only` and exited cleanly: 11 leaks and 29 possible leaks, all from Slint or Windows DLLs, none from BlinkBreak code. Under `-light` the same session passed the tray steps and then ended with heap corruption (`0xc0000374`) while the main window, DND detector and notification manager were destroyed, before the tray was; with breaks enabled, both modes ended that way after the first toast. Runs without Dr. Memory show neither. The full mode still crashes in DynamoRIO's encoder.
- Follow-up (2026-11-30): `AppController::UpdateUI` refreshes the tray status every 100 ms, and `TrayIconWin::SetTooltip` sent `NIM_MODIFY` each time, although the text changes at most once a second. It now skips the shell call when the tooltip text is unchanged; `SetIcon` already did this for the icon. The check sits in the platform backend, so every caller gets it and the unit tests cover it through the injectable shell call. Validation: 349/349 tests (two new `TrayIconWinTest` cases); a debug run with an isolated `APPDATA` showed the tray icon and logged no errors.
- Follow-up (2026-12-23): the tooltip never appeared. With `NOTIFYICON_VERSION_4`, Windows hides it unless `NIF_SHOWTIP` is set, which no call did; the tests only checked that the text was sent. Every add and update sets the flag now, and an update that Windows rejects is logged. The unit tests link the icons as well, because without them `SetIcon()` did nothing there. Validation: `ctest --preset=debug`: 727 tests, 725 passed and the 2 system tests skipped. clang-tidy has 0 findings.

## Stage 6B: Slint UI Tests

Headless GoogleTest tests in `tests/ui` drive the generated Slint components through properties and callbacks without an event loop. They are registered with the `ui` label and the `ui_` prefix. Components gained test hooks: an exported `TimerDisplay`, a computed `start-button-label`, and `validation-error` / `has-validation-error` in the settings dialog.

## Stage 7: Break Overlay

`ui/overlay.slint` (dimmed full-screen window, message, countdown, Skip and Snooze buttons) and `OverlayManager`.

## Stage 7B: Thread Safety and Icon Pipeline

- Capturing `slint::ComponentHandle` and creating Slint strings on the timer thread caused Slint memory-graph panics. The timer thread now captures a `slint::ComponentWeakHandle` and plain `std::string`s, and converts them to Slint types only inside `slint::invoke_from_event_loop`.
- `scripts/convert_icons.py` rasterizes the SVG logos with Node.js `sharp` and packs the PNG frames into the `.ico` by hand, because Pillow's ICO downscaling blurred the icons. See `scripts/README.md`.
- Follow-up (2026-12-01): the icon conversion ran in every build. It rewrote the tracked `resources/*.ico` files in the source tree, made Node.js and Python build requirements, and could run `npm install` and `pip install` mid-build. The build now only reads the tracked icons (the `.rc` recompiles when one changes), and `convert_icons.py` is a manual step: with no arguments it regenerates both icons, and it no longer installs anything, but stops with `npm ci --prefix scripts` when sharp is missing. It also dropped the Pillow install, which nothing used. Validation: the script reproduces both tracked icons byte for byte; a debug build no longer runs the conversion, and touching an icon recompiles the `.rc`; 377/377 tests.
- Follow-up (2026-11-30): several objects were shared between threads without locks.
  - `StateMachine::ProcessEvent` ran on the timer, UI and idle threads with no lock. `StateMachine` now has an internal mutex and runs its state change callback under it, so callbacks arrive in transition order. `AppController` also makes each state event and its scheduler call under one `scheduler_mutex_` lock; otherwise the timer thread could start a break between a pause transition and `BreakScheduler::Pause()`, which leaves an overlay that Skip cannot close.
  - The tray was called from the timer and idle threads, and `UpdateMenu` on the idle thread could destroy the menu while `TrackPopupMenu` showed it. The tray is now UI-thread only: the idle detector's callbacks are relayed to the UI thread, the warning callback no longer updates the tooltip (`UpdateUI()` does on every tick), and `TrayManager` reports calls from other threads. `TrayIconWin` builds the menu each time it opens, because the menu's modal loop still runs queued Slint tasks.
  - The `ResetTimers()` posted for a DND-suppressed break now locks `scheduler_mutex_`, and the warning callbacks no longer read `is_running_` without a lock.
  - Validation: a new unit test failed on the old `StateMachine` (overlapping, out-of-order callbacks in 3 of 3 runs) and passes now; 321/321 tests. Two debug runs with an 8 s / 4 s config: the idle callback paused the app from the UI thread, two breaks started and ended on time, the tray menu's Start/Pause and Quit worked when driven through the tray callback message, and the app exited with code 0 with no errors in the log. A DND-suppressed break was not exercised.

## Stage 8: Multi-Monitor Support

- `IMonitorManager` / `MonitorManagerWin`: `EnumDisplayMonitors` + `GetMonitorInfoW` for geometry, `EnumDisplaySettingsW` for orientation, `GetDpiForMonitor` for DPI. Monitors are sorted primary first.
- `OverlayManager` creates one Slint window per target monitor and places it with `set_position` / `set_size` in physical pixels before `set_fullscreen(true)`. `set_fullscreen` on its own only covers the primary monitor.
- Setting `overlay.show_on_all_monitors` ("All Monitors" / "Primary Only") in the settings dialog.
- GPU renderers draw portrait monitors stretched or misrotated, so `main.cpp` defaults `SLINT_BACKEND` to `winit-software`.

## Stage 9: Idle Detection, Theme, Overlay Crash Fix

- `IIdleDetector` / `IdleDetectorWin`: polls `GetLastInputInfo()` every 100 ms on a background thread. `AppController` pauses on idle when `pause_on_idle` is set and resumes on activity only if the pause came from idle.
- Selective reset: `BreakScheduler::UpdateConfig()` recreates the break timers only when a break interval changes; other settings keep the timers running, and a snooze-duration change recreates only the snooze timer.
- **9A — Theme:** `ThemeConfig` (`theme.follow_system`, `theme.dark_mode`) drives `Palette.color-scheme` in the main window and settings dialog. The overlay was left unchanged.
- **9B — Overlay crash:** with the user's roaming config, the first overlay crashed in `slint_cpp.dll` (`0xc0000005` / `0xc000041d`). The cause was the std-widgets `Button` in the full-screen multi-monitor overlay. It was replaced with a custom `OverlayActionButton` (`Rectangle` + `TouchArea`), and `UpdateUI()` stopped pushing per-tick action and opacity updates to an overlay that is already shown. Three consecutive 10-second break cycles then ran on all monitors, including the portrait one, without a crash.
- 158 tests (135 unit + 23 UI).
- Follow-up (2026-11-30): changing an interval during a break no longer leaves the app stuck in BreakActive. `UpdateConfig()` cleared `break_active_` without calling `OnBreakEnd`, so the state machine stayed in BreakActive until the next break and Start and Pause did nothing; with "Primary Only" overlays the settings stay reachable on another monitor during a break. The active break now keeps its timer and ends normally, and its end starts the new interval timers. Ending the break from `UpdateConfig()` was rejected: it would close the overlay the user did not dismiss, and run `OnBreakEnd` from a settings save. Validation: 351/351 tests; the new unit and integration tests fail without the fix. A debug run with an isolated `APPDATA`, "Primary Only" overlays, a 20 s interval and an 18 s break, driven through UI Automation with the main window on a secondary monitor: changing the interval to 1:00 during the break kept the break, which ended on time into Running with the next break 60 s later, and Pause and Start worked. The same run without the fix stayed in BreakActive after the break, and Start did nothing.

## Stage 9C: Glaze JSON

`ConfigManager` moved from RapidJSON to Glaze: `glz::meta` mappings in `config_types.hpp`, `glz::read_json` / `glz::write_json`, and Glaze's `parse_error` for error messages. RapidJSON was removed.

## Stage 9D: Separate Short and Long Reset on Idle

- `reset_on_idle` was split into `reset_short_on_idle` and `reset_long_on_idle`, with thresholds `reset_short_threshold_seconds` and `reset_long_threshold_seconds` (default 20 minutes each). Validation requires each enabled threshold to be above the idle threshold, and `AppController` resets only the matching timer.
- Correction (2026-11-27): the original notes said old `reset_on_idle` / `reset_threshold_seconds` keys are mapped to the new settings on load. No such mapping exists in the code or in Git history; the old keys are not read. `resources/config/example_config.json` still contains `reset_on_idle`.

## Stage 10: Toast Notifications

- WinToast via FetchContent; `INotificationManager` / `NotificationManagerWin`. Pre-break toasts have **Skip break** and **Snooze break** actions and follow the OS theme.
- WinToast must be initialized on the UI thread after Slint has set up COM; otherwise COM fails with `RPC_E_CHANGED_MODE`. Toast callbacks are relayed onto the Slint event loop before they touch app state. Initialization was later made lazy, so it happens only once notifications are enabled.
- The active toast is dismissed when the overlay starts. The settings dialog has the enable toggle, warning time and DND toggle.
- 174 tests, 1 skipped (`NotificationManagerWinShowAndHide`, which shows a real toast).

## Stage 11: Do Not Disturb Detection

- `IDndDetector` / `DndDetectorWin` polls on a background thread (default 1 s) and combines three signals in order:
  1. the WinRT Focus session state,
  2. the Windows 11 Quiet Hours / DND profile, read with `readCloudDataSettings.exe` (`Windows.Data.DoNotDisturb.QuietHoursSettings`; any profile other than `Unrestricted` counts as DND),
  3. `SHQueryUserNotificationState()` as a fallback.
- `SHQueryUserNotificationState()` alone misses the plain Windows 11 DND toggle. It reports `QUNS_ACCEPTS_NOTIFICATIONS` until BlinkBreak's own full-screen overlay appears, which is too late. `AppController` therefore calls `RefreshState()` right before it shows a toast or an overlay.
- `notification.respect_dnd` suppresses toasts and overlays. `notification.respect_fullscreen` (default `false`) controls full-screen-app suppression separately, because `QUNS_BUSY` fires for maximized windows and other false positives.
- A suppressed break calls `BreakScheduler::ResetTimers()`, not `SkipBreak()`: the state machine never entered BreakActive, so `OnBreakEnd` must not fire.
- Manually confirmed: Presentation Mode, Windows 11 Focus, plain Windows 11 DND (suppresses both the toast and the overlay) and a full-screen game. 199 tests (174 unit + 25 UI).
- Follow-up (2026-11-30): the DND check blocked its callers. `RefreshState()` ran `cmd.exe` plus `readCloudDataSettings.exe` (about 150 ms) on the UI thread before each toast, and on the timer thread at break start while it held `scheduler_mutex_`, so `UpdateUI()` stalled behind it. The poll thread ran the same pair every second. `RefreshState()` also made the timer thread a single-threaded COM apartment that never pumped messages, and the probe path hard-coded `C:\Windows`.
  - `RefreshState()` is gone. Only the poll thread queries the OS, in the multithreaded apartment, and `AppController` reads the cached state, which is at most one polling interval old. A stop event wakes the poll thread, so `Stop()` no longer waits out the interval.
  - The probe starts `readCloudDataSettings.exe` from `GetSystemDirectoryW()` without `cmd.exe`, with a 3 s timeout, and only when needed (`QuietHoursProbeSchedule`): when the registry values behind the setting change, otherwise every 60 s, or every 10 s if they cannot be read. The poll thread compares the `Data` value of every `*$windows.data.donotdisturb.quiethourssettings` key under `CloudStore\...\Current` each second; the format is undocumented, so it is compared, not parsed. Watching only the `default$` key was not enough: toggling DND rewrote only the `{guid}$` collection, so the first manual run saw the change only at the 60 s probes.
  - The first version still called `FocusSessionManager::GetDefault()`. C++/WinRT caches that factory for the whole process; once one poll thread's `uninit_apartment()` shut the MTA down, the next detector crashed with `0xc0000005`. The factory is now looked up by name, which is not cached.
  - Validation: 335/335 tests. Two debug runs with a 20 s break, a 6 s warning and `respect_dnd`, toggling DND by hand: toasts and overlays were suppressed from the cached state while DND was on and came back after it was turned off, and Quit exited cleanly. In the second run (37 minutes) the probe ran once a minute plus once per toggle, in 57–154 ms; DND off was detected 0.8 s after Windows wrote the registry key.
- Follow-up (2026-11-30): a suppressed short break reset the long-break timer as well, while a skipped or completed short break keeps its progress. With DND on at every short break, the long break never came.
  - `ResetTimers()` is now `SuppressBreak()`. It restarts the timers through `RestartIntervalTimers()`, the helper `SkipBreak()` and `CompleteBreak()` now share, which resets the long timer only after a long break. It does nothing when no break is active, because `AppController` posts it to the UI thread and the break may have ended by then.
  - Validation: three new tests (two unit, one integration) failed with the old long-timer reset and pass now; 339/339 tests. A debug run with 15 s short and 50 s long breaks and `respect_dnd`, with DND turned on and off by hand: with DND on, the long break came due every 50 s through two cycles of three suppressed short breaks and was suppressed itself; after DND was turned off, two short breaks and the long break showed and ended normally, and Quit exited cleanly. Toasts: WinToast first failed to initialize because the isolated `APPDATA` had no `Microsoft\Windows\Start Menu\Programs` folder, which WinToast's shortcut save does not create; a real `APPDATA` always has it. With the folder created, toasts showed with DND off, the toast's **Skip break** and **Snooze break** worked, and with DND on every toast and break was suppressed, including the long break and its warning.

## Stage 12: Integration Tests, Performance Tests, Dr. Memory

- `tests/integration`: `TestHarness` with mock platform components and simulated time, plus workflow, idle, DND, config-change and extended-simulation suites (`integration_` prefix).
- `tests/performance`: memory, CPU and startup tests (`perf_` prefix). They are timing-based and can fail on a loaded machine.
- Dr. Memory, portable, no installer: `scripts/run_drmemory.ps1`. `blinkbreak.exe --version` runs with no errors. Live sessions were narrowed down step by step:
  - Notification and DND startup became lazy, so they no longer show up.
  - The tray icon stopped creating its own hidden window and now subclasses the Slint main window's HWND (`ITrayIcon::SetHostWindow`, `SetWindowSubclass`, `comctl32`). It is assigned after the main window is shown in `AppController::Run()`. Tray findings disappeared.
  - The main window is shown and hidden through the live Slint HWND (`window().win32_hwnd()`) instead of `FindWindowW` by title.
  - The only remaining findings are in Slint startup (`MainWindow::create` / `slint_cpp.dll`).
- Diagnostic switches: `BLINKBREAK_DISABLE_DND=1` and `BLINKBREAK_DISABLE_TRAY=1`.
  - Follow-up (2026-11-26): the Stage 12 commit had `null_tray_icon.cpp` outside every CMake target, so `BLINKBREAK_DISABLE_TRAY` did nothing. It is now compiled into `blinkbreak_platform`, declared as `CreateNullTrayIcon()`, and covered by `tests/unit/test_tray_icon.cpp`.
- 290 tests.
- Follow-up (2026-11-30): the retry that assigns the tray host window captured a local `std::function` by reference in its `slint::Timer::single_shot` callback. The function was destroyed before the timer fired, so every retry, the case the code exists for, was undefined behaviour. The retry is now the member `AppController::AssignTrayHostWindow(attempt)`, and its timer captures only `this` and the attempt number; `Run()` blocks in the event loop, so the controller outlives every timer. No test covers it, because no test target links `blinkbreak_ui`. Validation: 320/320 tests; a debug build patched to report no HWND for the first two attempts assigned the host on attempt 3 and showed the tray icon.
- Follow-up (2026-12-02): `perf_CpuBenchmark.StateMachineSingleTransitionPerformance` failed now and then in full runs. `StateMachine` logs every transition at info level, and the test binaries have spdlog's default stdout logger, so the three state machine benchmarks wrote about 600,000 lines and mostly timed how fast ctest read the pipe. `CpuBenchmark` now installs a null-sink logger at info level for each test and restores the old one afterwards: the messages are still formatted, as in the app, but nothing is written. The limits are unchanged. Validation: the single-transition test went from 0.6–0.75 s to 0.29–0.36 s against its 1 s limit, and the CPU benchmarks print 34 lines; `ctest --preset=debug` 443 tests, 441 passed and the 2 system tests skipped, serially and in three `-j 8` runs.

## Stage 12B: Slint 1.19 Upgrade and Overlay Crash Fix

- Slint 1.15.1 → 1.19.0, expected to fix the transparent window after hide/show. It now builds with its default features.
- **Root cause of the Release crash that followed:** Slint 1.19 generates a `SharedGlobals` class (plus per-file palette globals) in every generated header. The `.slint` files were compiled into `blinkbreak_ui` without a C++ namespace, so classes with the same name and different layouts existed side by side. The linker merged their inline members, and the overlay read the main window's globals layout: `0xc0000005`.
- **Fix:**
  - One `slint_target_sources()` call per `.slint` file, each with its own `NAMESPACE`. The app uses `blinkbreak_main_window_ui` and `blinkbreak_overlay_ui`; the UI tests use `ui_test_*`.
  - `src/ui/slint_generated_odr_guard.cpp` includes every generated header in one translation unit, so a missing `NAMESPACE` fails the build with `C2011` (verified against the old setup).
  - `timer_display.slint` is no longer compiled into the app; only the UI tests use it.
- Removed the +1 px resize "nudge" from `OverlayManager`. Measured over 16 cycles, the overlays painted in 331–510 ms with no flicker; with the nudge it was 385–680 ms and one flicker. A startup `request_redraw()` was tested and found redundant.
- Validation: 3 Release cycles on 4 monitors (portrait at 144 DPI, mixed 192/240 DPI), screen captures confirming opaque overlays, and a toast-then-overlay run with notifications, idle and DND on. 293 tests.
- Follow-up (2026-11-30): the stale main window after hide/show no longer reproduces on the current code (Slint 1.19.1), so destroying the window on hide (`SLINT_DESTROY_WINDOW_ON_HIDE`), named as the planned fix in the Stage 6 tray follow-up, is not needed. Validation: a debug run with an isolated `APPDATA` and a 10 s break; the main window was closed (hidden), shown again from a tray double-click three times, once across a break overlay on 3 monitors, and minimized and shown once. The window kept its HWND, and each `PrintWindow` capture showed the full timer tab at the same 1146x1191 size at 192 DPI, with its title bar icon and not minimized. Screen-region captures are unreliable for this check: the restored window can sit behind other windows.

## Stage 12C: Slint Live Preview and Dependency Updates

- Slint 1.19.0 → 1.19.1, which fixes a winit panic and a wrong window size when the scale factor changes after `set_size()` with a physical size (#15092). The overlays use that on mixed-DPI monitors. GoogleTest 1.17.0 → 1.18.0.
- `debug` and `ninja-debug` build Slint with `SLINT_FEATURE_INTERPRETER` and `SLINT_FEATURE_LIVE_PREVIEW`. `src/CMakeLists.txt` passes `SLINT_LIVE_PREVIEW=1` to `slint-compiler` for `blinkbreak_ui` only, so the UI tests keep testing the compiled UI. `release` and `relwithdebinfo` turn the interpreter off, which shrinks `slint_cpp.dll` from 21.5 MB to 14.6 MB.
- Removed the `FETCHCONTENT_SOURCE_DIR_<NAME>` overrides, which made FetchContent reuse old checkouts and ignore `GIT_TAG` bumps. Build directories that still have them in `CMakeCache.txt` need `cmake --preset=<name> -U FETCHCONTENT_SOURCE_DIR_<NAME>`, or `--fresh`.
- Validation: editing `ui/main_window.slint` updated the running debug app within 3 s. 293 tests.

## Stage 12D: Glaze 9.1.0

- Glaze 7.2.1 → 9.1.0 with no source changes. A scratch program built against both versions wrote and read the same JSON for every case tried, including the real roaming config, except for invalid UTF-8.
- Since Glaze 8, reads validate UTF-8. A `config.json` with invalid UTF-8, for example a message saved as Windows-1252, fails to load with `invalid_utf8`, and the app falls back to the defaults. Covered by `ParseJsonRejectsInvalidUtf8` and `LoadRejectsInvalidUtf8File`.
- Glaze 9.1.0 requires CMake 3.31, so `CMakePresets.json` does too. 302 tests.

## Stage 12E: CMake 3.31 Minimum

- Root `cmake_minimum_required` 3.25 → 3.31, which turns on policies CMP0143–CMP0181 for BlinkBreak's own directories. Dependencies keep their own policy versions.
- CMP0168: FetchContent downloads during configure, without sub-builds. The stamps now live in `CMakeFiles/fc-stamp/`, so `cmake --fresh` clones every dependency again and the next build recompiles Slint (about 1 minute of configure and 3 minutes of build). Reconfigure with a plain `cmake --preset=<name>`, which still picks up `GIT_TAG` changes. Configures with unchanged tags dropped from 20 s to 4–7 s.
- CMP0155 scans C++23 sources for module imports. The scan stays on: with the Visual Studio generator, a full rebuild of the project sources took 55–63 s with it and 146–149 s without it. Turn it off with `-DCMAKE_CXX_SCAN_FOR_MODULES=OFF`.
- Other effects: `UseDebugLibraries` in the `.vcxproj` files, the duplicate `gtest.lib` dropped from link lines, and the icon conversion builds in parallel. `compile_commands.json` is unchanged.
- Follow-up (2026-11-26): the test targets no longer define `GTEST_LINKED_AS_SHARED_LIBRARY=1` while GoogleTest is a static library. That removed 484 `LNK4217` / `LNK4286` warnings from the debug build.
- Follow-up (2026-11-30): seven sources failed the clang-format check only because their working copies mixed LF and CRLF lines; the committed text was already formatted. `.gitattributes` now checks out every text file with CRLF (`* text=auto eol=crlf`), and `.clang-format` sets `LineEnding: CRLF`, so the formatter and the checkout agree instead of clang-format guessing from the majority of lines. The repository still stores LF. Validation: the README dry-run check passes for `src`, `tests` and `include`.
- Follow-up (2026-12-02): `compile_commands.json` is no longer committed. It holds absolute paths for one checkout (the copies before 2026-12-02 had the author's home folder in them), so every clone needed its own anyway and a moved checkout produced a commit that only rewrote paths. `.gitignore` lists it, and `scripts/update_compile_commands.py` still writes it to the root for clangd. Validation: the README clang-format dry-run passes for `src`, `tests` and `include` with clang-format 22.1.8 and 19.1.5.
- Follow-up (2026-12-02): `.clangd` sets `CompilationDatabase: build/ninja-debug`, and `scripts/update_compile_commands.py` is gone. The script copied the database to the root and patched it for clang-cl, but clangd 22 runs the `cl.exe` commands in clang-cl mode on its own. Its rewrite of `/external:I` to `-I` was harmful: clang-cl maps `/external:I` to `-isystem`, and as plain includes GoogleTest's `TEST()` expansions raised clang-tidy `owning-memory` warnings in every test file. Validation: `clangd --check` on 11 sources and headers across core, platform, UI and tests reports no diagnostics, and the same flags as the patched copy apart from those `-isystem` paths.
- Validation: debug, release and ninja-debug build with no warnings; 302/302 tests pass. Release and debug apps complete break cycles on 4 monitors and exit with code 0 through the tray menu's Quit. A `WM_QUIT` posted to the UI thread does not end the app.

## Stage 12F: Settings Tab Saves Only User Input

- **Goal:** starting the app or opening the settings tab must not rewrite `config.json`, and saving one setting must not change others.
- **Root cause:** `MainWindow` saved through `changed <property> => settings-changed()` handlers. Slint runs `changed` handlers later, from the event loop, so the `suppress_settings_events_` flag that `PopulateSettingsTab()` set around its property writes was already cleared when they ran. Every startup saved the form back, 4 times in a manual run. The form shows intervals in whole minutes and the overlay opacity as an opaque switch, so 90 s became 60 s and 0.85 became 1.0. An 8 s interval showed as "0", which failed parsing and blocked every later save. Each keystroke in a number field also saved, and reset the timers when an interval changed.
- **Changes:**
  - The settings tab reports only user input: each `Switch` on `toggled`, and each number field on Enter or when it loses focus, which also covers switching tabs and closing or leaving the window. The `changed` handlers and the guard flag are gone.
  - `SettingsForm` (`src/core/settings_form.*`) converts between `AppConfig` and the form. A field that still shows the current value keeps the exact config value, and only edited fields are parsed and range-checked. `AppController` skips the save when the result equals the current config, so focus changes do not rewrite the file or touch the timers.
  - The config structs have defaulted `operator==`.
- **Validation:** the new UI tests failed before the fix (21 `settings-changed` calls from property writes alone, 2 while typing "25"). They drive the settings tab with key events headlessly, because Slint's `ElementHandle` testing API needs `SLINT_FEATURE_EXPERIMENTAL`. In debug runs with a 90 s / 0.85 config and an 8 s auto-start config, `config.json` kept its hash and timestamp, and the 8 s break started on time. 315/315 tests pass.
- Follow-up (2026-11-27): minute fields no longer round. A value that is not a whole number of minutes shows as minutes:seconds, so 8 s reads "0:08" instead of "0" and 90 s reads "1:30", and the fields accept that format. A plain number still means minutes. Switching the unit label to "seconds" was rejected: typing "10" to get back to 10 minutes would then give a 10 s interval, which validation allows. Validation: 320/320 tests; the debug app showed "0:08", "1:30" and "0:45" for an 8 s / 90 s / 45 s config and did not rewrite `config.json`.

## Stage 13: Packaging Basics

- **Goal:** make the app behave like an installed tray app: no console window, a log file to diagnose from, `start_minimized` honoured, and one running copy.
- **Changes:**
  - `blinkbreak` is a `WIN32_EXECUTABLE` linked with `/ENTRY:mainCRTStartup`, so `main()` stays the entry point and no console opens. `--version` attaches to the parent console (or writes to redirected stdout).
  - `src/core/command_line.*` parses `--version` and `--log-level <level>`; unknown arguments are logged as warnings instead of being silently ignored. `src/core/logging.*` builds the logger: a rotating file (1 MB, three old files) at `logs/blinkbreak.log` next to `config.json`, so test `APPDATA` folders keep their own logs, plus stdout when it is redirected. Level: `--log-level`, then `BLINKBREAK_LOG_LEVEL`, then `debug` in Debug and `info` in Release. Warnings flush at once; the rest every 2 s. A log file that cannot be opened is reported in the log and does not stop the app.
  - `AppController::Run` shows the tray first and skips the main window when `start_minimized` is set, unless there is no real tray icon (disabled or failed to show), because the window would then be unreachable. `start_minimized` stays config-only, like `auto_start`.
  - `ISingleInstance` (`windows/single_instance_win.*`) takes the mutex `Local\BlinkBreak.SingleInstance`, so the lock covers a logon session and other users run their own copy. A second copy finds the first's message-only activation window, grants it foreground rights and posts it a message, and the first shows its main window. `main.cpp` checks the lock before it opens the log file, so two processes never write or rotate the same file. An `ERROR_ACCESS_DENIED` mutex (an elevated copy) counts as taken; any other failure lets the app run.
- **Follow-up (2026-12-01): spdlog is a static library.** The root `CMakeLists.txt` wrote `BUILD_SHARED_LIBS` to the cache, forcing `ON` after the GoogleTest fetch, and Slint's `option(BUILD_SHARED_LIBS ... ON)` also leaves `ON` there, so from the second configure spdlog was a DLL in every build directory and the release build shipped `spdlog.dll`. `BUILD_SHARED_LIBS` is now a normal variable, `OFF` for GoogleTest, glaze, spdlog and WinToast and unset before Slint, which stays `slint_cpp.dll`. It shadows the existing cache entry, so build directories need no `-U`. Validation: debug and release reconfigured and built with no warnings; `dumpbin /dependents` shows `blinkbreak.exe` importing only `slint_cpp.dll` and `blinkbreak_tests.exe` no BlinkBreak DLL; 376/377 tests, with `perf_CpuBenchmark.StateMachineSingleTransitionPerformance` over its limit (1.50 s for 1.0 s) once and passing three reruns on its own; the release app with a scratch `APPDATA` started and wrote its log.
- **Validation:** 377/377 tests (26 new). `ui_SettingsViewUiTest.ThemeSettingsRoundTrip` failed once with `0xc000041d` in the first full run and passed five reruns; no changed code is linked into the UI tests. Debug and release build with no warnings. With a scratch `APPDATA`: the PE subsystem is GUI, the debug app logs at `debug` and the release app at `info`, `--version` prints through a pipe, a `start_minimized` start showed no main window, a second start exited with code 0 and the first instance showed its window and logged the activation, `BLINKBREAK_DISABLE_TRAY` with `start_minimized` showed the window, `--log-level=warn` won over an invalid `BLINKBREAK_LOG_LEVEL`, and an invalid `BLINKBREAK_LOG_LEVEL` alone or an unknown argument was logged as a warning.

## Stage 14: Controller Tests and Test Isolation

- **Goal:** test the code the app runs, not a copy of it, and keep tests off the real system. No test ran `AppController`, `OverlayManager` or `TrayManager`; the integration tests drove `TestHarness`, a simplified copy of the controller. Unit tests showed real toasts and started the DND probe, and WinToast had left a Start Menu shortcut, `BlinkBreak.lnk`, that started `build\debug\src\Debug\blinkbreak.exe`.
- **Changes:**
  - `AppController` takes `AppControllerOptions`: a config path, factories for every platform service (`PlatformFactories`, empty means the real one) and whether to run the timer thread. `Run()` is now `Start()`, the event loop and `Stop()`; one timer step is `Tick()`. `OnSaveSettings()` hands the parsed form to the new `UpdateConfig()`, which validates, saves and applies a config and returns the errors. A few read-only getters (state, config, next break, suppressed-break count) serve the tests. `TrayManager` accepts an `ITrayIcon`.
  - Every post to the event loop from `AppController` and `OverlayManager` goes through `PostToUiThread()`, which counts tasks until they have run, so a test can drain the loop completely. `~OverlayManager` closes its windows directly; the `Hide()` it posted before would have run on a destroyed object whenever the loop ran again.
  - `TestHarness` (`tests/support`) now wraps the real controller with mocks, a temp config file and Slint's testing backend, and checks after every time step that the overlay is shown exactly while a break is active. The integration tests run against it unchanged in intent. Their configs had never been validated, and 53 of 66 failed at first: a bare `AppConfig` is invalid, so `Save()` refused it and the controller ran the defaults; others used breaks as long as their interval. They now start from `DefaultTestConfig()` and use valid durations. The full-screen mock now reports through `GetState()`, like `DndDetectorWin`, and the idle mock reports nothing while stopped. A toast's Snooze before the break now snoozes the break when it comes due, as the app does; the old harness counted it at once.
  - New `blinkbreak_app_tests` (prefix `app_`): 34 `AppController` tests (startup, overlay, skip and snooze, DND and full-screen suppression, toasts and their actions, idle pause and reset, settings tab, `UpdateConfig`, tray, quit), 9 `OverlayManager` tests (one window per monitor at its physical size, primary-only, fallback, updates, buttons, destruction) and 7 `TrayManager` tests.
  - `NotificationManagerWin` takes an `IToastBackend` and `DndDetectorWin` a state query; unit tests use fakes, which also let them cover the toast worker thread and the poll thread's state cache and change callback. The real toast and the real DND restart test skip unless `BLINKBREAK_SYSTEM_TESTS` is set, and the toast test redirects `APPDATA` first.
  - WinToast accepts any `BlinkBreak.lnk` with the right AUMI and never checks its target. The toast backend now deletes a shortcut that starts another executable before WinToast initializes, so WinToast writes one for the running app. The stale shortcut in the user's Start Menu was deleted by hand.
- **Validation:** `ctest --preset=debug`: 443 tests, 441 passed, the 2 system tests skipped; with `BLINKBREAK_SYSTEM_TESTS=1` both pass, and the real Start Menu shortcut kept its timestamp. A parallel run (`-j 8`) failed three `perf_CpuBenchmark` timing tests, which passed in the serial run. The shortcut tests failed 1 run in 12 because a scanner held the new `.lnk` open; with the retry, 15 of 15 runs passed. Debug app with a scratch `APPDATA` holding a `BlinkBreak.lnk` that started the release build: the log shows the shortcut removed and recreated for the debug build, toast warnings, an overlay on all 4 monitors and the break ending on time, with no warnings or errors. The run was ended with `Stop-Process`, not the tray's Quit.

## Stage 15: Review Fixes

- **Goal:** act on five reported issues: an int overflow in minute fields, message rotation restarting on every save, config paths with characters outside the ANSI code page, non-atomic config writes, and an overlay that only a mouse could use.
- **Changes:**
  - Minute fields: no overflow. `ParsePositiveInt` caps at `INT_MAX`, and minutes are multiplied by `Duration` (`std::chrono::seconds`, 64-bit), so the product is 64-bit; `Timer` counts down by deltas and has no `time_point` to overflow. A test pins the largest value. The report's line number pointed at `UpdateConfig`, which has moved.
  - `BreakScheduler::UpdateConfig` calls `MessageProvider::SetMessages` only when a message list changed. `SetMessages` restarts the rotation and reshuffles, so every settings save showed the first message again.
  - Unicode paths: `GetDefaultPath` reads `APPDATA` with `_wdupenv_s`; `std::getenv` replaces characters outside the ANSI code page with `?`. `ConfigManager` reads and writes through UTF-16 paths instead of `glz::read_file_json` / `write_file_json`, which take narrow names. MSVC's `path::string()` throws `std::system_error` for such paths, and it was used in log calls, so log and error text now goes through `PathToUtf8()` (`include/blinkbreak/path_text.hpp`). spdlog is built with `SPDLOG_WCHAR_FILENAMES` on Windows, because it otherwise opens the log file through the ANSI code page.
  - `ConfigManager::Save` writes `config.json.tmp`, flushes it to the disk (`_commit` / `fsync`) and renames it over `config.json`, so a crash or power loss leaves the old file or the new one. A failed write removes the temporary file and leaves the old config alone.
  - Overlay buttons are focusable: Tab and Shift+Tab move between Skip and Snooze, Enter or Space presses the focused one, and a white border shows the focus. No button has the focus when the overlay opens and a click does not focus one, so keys typed as a break starts press nothing. The buttons have the accessible role "button".
- **Validation:** `ctest --preset=debug`: 454 tests, 452 passed and the 2 system tests skipped (11 new). Debug app with a scratch `APPDATA` folder named `manual_Ж日😀` (an emoji is in no ANSI code page), 8 s / 6 s short breaks: config and log loaded and written there, the toast shortcut created there, overlays on all 4 monitors, Tab then Enter sent to the overlay skipped the break 3 s in, the next break showed the second message, and the log had no warnings or errors. Ended with `Stop-Process`.

## Stage 16: Settings Tab Layout

- **Goal:** make the settings tab readable and its controls line up. Switch rows sat 8 px right of the number rows and were 16 px taller, because a plain `HorizontalBox` has Fluent's 8 px padding and `NumberFieldRow` set `padding: 0`. Sections were only headers in one long list, and settings with no effect stayed editable.
- **Changes:**
  - Every row is a `SettingRow` in `settings_dialog.slint`: label and an optional hint on the left, the control right-aligned, a divider between rows. `SwitchRow` and `NumberRow` derive from it. Rows are grouped in section cards (Breaks, Break screen, Notifications, Idle detection, Do not disturb, Appearance) with plainer labels, and the "Settings" heading inside the Settings tab is gone. Colours come from `Palette`, so cards, hints and errors follow the light and dark themes.
  - A row that only matters while a switch is on is indented under it and disabled while it is off: the warning time under notifications (`SetWarningCallback` drops the warning when they are off), everything under idle detection (the detector only runs while it is on), and each idle-reset threshold under its switch.
  - The theme is one System / Light / Dark choice instead of two switches. `SegmentedControl` keeps no selection of its own: it shows the index computed from the two theme properties and only reports a choice, so values set from C++ in `PopulateSettingsTab()` always show. `ComboBox` and `RadioGroup` assign their own `current-index`, which breaks that binding. The arrow keys move the choice, and the segments have the radio-button accessible role. The settings view no longer sets `Palette.color-scheme`; the main window applies the saved theme.
  - The long-break length is a minute field like the intervals ("5" instead of "300"): `SettingsForm::long_duration_minutes` replaces `long_duration_seconds`.
  - An error shows as a tinted note under its row; one that belongs to no field shows at the top of the page instead of below the last row. In the first version the note covered the next row, because a `min-height` on the row's `Rectangle` replaced the height its layout asked for.
  - Switches and number fields take their row's label as accessible label; before, they had none.
- **Validation:** `ctest --preset=debug`: 459 tests, 457 passed and the 2 system tests skipped (5 new). The three tests for disabled rows fail when the `enabled` bindings are removed. Debug app with a scratch `APPDATA`, captured with `PrintWindow` in light and dark: rows and controls line up. Driven through UI Automation: a long-break length of 4 saved 240 s; turning notifications off saved and disabled the warning field at once; choosing Dark saved `follow_system: false, dark_mode: true` and turned the window dark; an invalid interval showed the note and pushed the rows below it down. Ended with `Stop-Process`.

## Stage 17: Hidden Settings and Start with Windows

- **Goal:** show the settings that only existed in `config.json`, add Start with Windows, and replace the opaque switch with a dimming slider.
- **Changes:**
  - Toasts offer only the actions the settings allow. `INotificationManager::Show` takes `ToastActions`, the WinToast backend leaves out a button that is not allowed, and `NotificationActionFromButton` maps a button index against the buttons the toast shows. Before, every toast had **Skip break** and **Snooze break**, and pressing one skipped or snoozed the break even with `allow_skip` or `allow_snooze` off. A toast shown before the setting changed still has the button, so `AppController` treats a press that is no longer allowed as a dismissal.
  - The settings tab shows the switches that were only in `config.json`: Short breaks and Long breaks, with their interval and length indented under them and disabled while they are off; Allow skipping and Allow snoozing, with the snooze length moved under Allow snoozing; Start in the tray (`start_minimized`) and Start breaks automatically (`auto_start`). Appearance becomes General, with the startup switches and the theme. Indented rows have short labels ("Every", "Length") and give screen readers the full name through `SettingRow`'s `spoken-label`.
  - The Timer tab says "Short breaks are off" or "Long breaks are off" instead of a countdown, and leaves that progress bar empty. Before, a break type turned off in `config.json` kept a countdown that never moved.
  - A Dimming slider (20 to 100 %, in steps of 5) replaces the Opaque background switch, which could only set an opacity of 0.7 or 1.0. It saves on `released`, at the end of a drag or when an arrow key is released, so a drag writes `config.json` once. Its `value` has a two-way binding to the settings property: the slider assigns its own value, which would break a one-way binding the first time the user moves it, and a value set from C++ would no longer show. An opacity that is not a whole percentage is kept until the slider moves.
  - Start with Windows: `ILaunchAtLogin`, and `LaunchAtLoginWin`, which writes the quoted path of the running executable to `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`. The registry is the only record, not `config.json`, so turning BlinkBreak off on Task Manager's Startup apps page shows in the app the next time the tab is filled in. Task Manager keeps the Run value and marks it off in `Explorer\StartupApproved\Run` with a binary value whose first byte is odd; `IsEnabled()` reads both, and turning the switch on removes the mark. The switch has a callback of its own instead of `settings-changed`, because it does not go through `SettingsForm`. When Windows refuses the change, the switch shows what Windows has and an error appears under it. The unit tests use keys under `HKCU\Software\BlinkBreakTests` and `TestHarness` a mock, so no test touches the real Run key.
- **Validation:** `ctest --preset=debug` after the toast change: 464 tests, 462 passed and the 2 system tests skipped (5 new); after the new switches: 469 tests, 467 passed (5 new); after the dimming slider: 474 tests, 472 passed (5 new); after Start with Windows: 483 tests, 481 passed (9 new). One run failed `perf_StartupTest.CoreComponentInitialization`, which passed alone and in the next full run. The debug app was run with a scratch `APPDATA` and driven with UI Automation: each switch and the slider saved `config.json` at once, Start with Windows added and removed the `Run` value, and the Timer tab said "Long breaks are off".

## Stage 18: Timer and About Tabs

- **Goal:** make the time until the next break the main thing on the Timer tab, add a way to take a break early, and replace the About tab's placeholders.
- **Changes:**
  - The Timer tab is built around a progress ring (`TimerRing` in `ui/components/timer_display.slint`, which was an empty shell for the UI tests) with the countdown to the next break in the middle. A line under it gives the other break type, and the statistics are a row of three totals in a card. The ring is a circle with a conic-gradient fill and a smaller circle in the window background on top: the `winit-software` renderer draws conic gradients, but draws a `Path` only with Slint's `software-renderer-path` feature, and turning that on rebuilds Slint. The status for a timer that has not started is "Not started" instead of "Ready - Click Start". The settings tab's colors moved to `ui/components/colors.slint` as `AppColors`, so both tabs use them.
  - `BreakScheduler::StartBreakNow` starts a break of a given type at once, while the scheduler runs, no break is active and that break type is on. The break goes through the break start callback like any other, and the interval timers restart when it ends, as after a break that came on its own.
  - **Break now** on the Timer tab starts the next break through `StartBreakNow`, while the timers run or a break is snoozed. `AppController` sets `break_requested_` around the call, and the break start callback then skips the Do Not Disturb check and drops a Skip or Snooze pressed earlier on the toast: the user asked for this break after both.
  - The About tab shows the version from `version.hpp`, the commit and the build date on one line, which can be selected and copied into a bug report, instead of the placeholders "Build date 2026" and "Commit 2026". `cmake/BlinkBreakBuildInfo.cmake` runs on every build (the `blinkbreak_build_info` target) and rewrites `build_info_generated.hpp` only when its text changes, so only `core/build_info.cpp` recompiles: after a new commit, when the working tree turns clean or dirty, or on a new day. The commit ends in `-dirty` when tracked files had uncommitted changes. The source code and mail links open through `IUrlOpener` (`ShellExecuteW`), which opens only http, https and mailto links, and they work with Enter, Space or a screen reader as well as a click. `TestHarness` passes a mock, so no test starts a browser.
  - New configs start the breaks on launch: `auto_start` defaults to `true`, so a fresh install no longer waits for **Start** after every sign-in. An existing `config.json` keeps its value, and **Start breaks automatically** on the settings tab changes it.
- **Validation:** `ctest --preset=debug` on the finished stage: 510 tests, 508 passed and the 2 system tests skipped (27 new). The debug app was run with a scratch `APPDATA` in the light and dark themes and driven with UI Automation: the ring was a quarter full 30 s into a 120 s interval and turned grey when paused, with Break now disabled; Break now started a short break at once, after which the short countdown started over and the long one went on; the About tab showed "Version 0.1.0 (586b3db-dirty, built 2026-12-15)", and its source code link opened the default browser.

## Stage 19: Statistics Tab

- **Goal:** keep a history of breaks and screen time across restarts, and show it in a Statistics tab with a column per day for the last week or month.
- **Changes:**
  - `WriteFileAtomically` (a temporary file, flushed to the disk and renamed over the old one) moved from `ConfigManager` to `core/atomic_file.*`, so that the usage history is saved the same way.
  - `UsageHistory` (`core/usage_history.*`) keeps one entry per local calendar day with any activity: the short and long breaks taken (breaks that idle time stood in for included, and also counted on their own), the short and long breaks skipped, and the seconds the break timers ran. It is saved as `statistics.json` next to `config.json`, with a `version` field. Unknown fields are ignored, so a newer file still loads, and a file that cannot be read is renamed to `statistics.json.broken` instead of being overwritten by the next save. `core/usage_report.*` turns the history into what the tab shows: the columns with their labels, a scale with round steps (1, 2 or 5 times a power of ten, at most five gridlines, never below 4), the totals, and each day's numbers in a sentence for screen readers.
  - `AppController` counts every break that ends, taken or skipped, every break that idle time stands in for, and the time the timers run, under the local date (`AppControllerOptions::today` lets tests set it). It saves on the timer thread: at once after a counted break, and screen time once a minute by the real clock (`statistics_save_interval`), because the tests simulate hours and would otherwise write the file once per simulated minute. `Stop()` and the destructor save the rest. The Timer tab's card shows today's totals from the history instead of the counts since the app started, so a restart no longer resets them.
  - The Statistics tab (`ui/components/statistics_view.slint`) sits between Timer and Settings. It has a switch for the last 7 or 30 days, the period's totals, and a column chart of breaks per day built from rectangles, as Slint has no chart widget: taken breaks in the accent color, skipped ones stacked on top, 2px apart, in a gray (`#868686`) that keeps 3:1 contrast on the card and stays apart from the accent for color-blind eyes in both themes. Gridlines, a legend, and a line under the chart with the pointed-at day's numbers (today's otherwise) go with it, and a last line sums up the whole history. The tab is updated only when one of its numbers changes (a counted break, a new minute or a new day), and the rows change in place. `SegmentedControl` moved to its own file and got padding around longer option names, and the totals card to `stat_tile.slint`. The tray's **Settings** item now opens tab 2.
- **Validation:** `ctest --preset=debug` on the finished stage: 563 tests, 561 passed and the 2 system tests skipped (53 new). The debug app was run with a scratch `APPDATA` and a made-up history of 38 days, in the light and dark themes, and driven with UI Automation: the week showed seven labelled columns with the skipped breaks on top, the month 30 columns with a date every seven days and gaps for the two days without data, pointing at a column highlighted it and put its numbers under the chart, and an empty history showed "No breaks in these days yet".

## Stage 20: Statistics Periods, Year Calendar and Clearing

- **Goal:** browse the history by calendar week, month and year, chart the time tracked beside the breaks with an average per day, show a year as a calendar of days, and let the user clear the history.
- **Changes:**
  - The periods are calendar periods instead of the last 7 or 30 days: weeks run from Monday to Sunday, then calendar months and years. `BuildPeriodReport` (`core/usage_report.*`) builds any period around a date: its title ("14–20 Dec 2026", "December 2026", "2026"), a column per day (per month in a year), the scales and the totals. Days after today are columns without data, so a week always has seven.
  - The arrows move by one period, and a **This week** (month, year) button returns to the current one. Previous stops at the first period with history, Next at the current period. `AppController` keeps the shown date in `statistics_date_`, empty while the tab follows today, so it moves on to the new week by itself. Switching from a past week to a month or a year goes by the week's Thursday, which lies in the month and year that hold most of its days. A click on a month of the year opens that month, and a click on a day of a month or of the calendar opens its week. With the pointer on no column, the line under each chart gives the current day's or month's numbers, or in a past period a hint where to point.
  - A second chart shows the time tracked per day (per month in a year), with round steps of 15 minutes up to an hour and 1, 2 or 5 hours above, and the line under each chart now gives only its own numbers. A fourth total, **Per active day**, divides the time tracked by the days with at least a minute of it, so days the computer stayed off do not pull it down; a line across the week and month time charts marks it. The two charts share the column the pointer is on.
  - The year view adds a calendar of the breaks taken per day, like GitHub's contribution chart: a column per week with Monday on top, five shades of the accent color (a step for each quarter of the year's busiest day), and fainter cells for the days still to come.
  - **Clear history** asks first: it turns into **Cancel** in the same place, with a **Delete history** button beside it, so a double click lands on Cancel. Deleting empties the history and the Timer tab's totals, and the next tick saves the empty file.
  - The tab scrolls, so a short window shows all of it. A `ScrollView` whose content can wrap text gets a binding loop from the content's minimum width, so the content layout is placed and sized explicitly (see the Slint pitfalls in [AGENTS.md](../AGENTS.md#slint)).
- **Validation:** `ctest --preset=debug` on the finished stage: 598 tests, 596 passed and the 2 system tests skipped (35 new). The UI tests send pointer events to a window of fixed size, so the shared highlight and the clicks on columns and calendar days are checked without a screen. The debug app was run with a scratch `APPDATA` and a made-up history from 2 March 2026, in the light and dark themes, and driven with UI Automation: week, month, the previous month and the year with its calendar, then **Clear history** and **Delete history**, after which `statistics.json` held no days and the tab showed its empty state. Hovering could not be checked on the screen: the session's screen showed a lock image, so the pointer never reached the window.

## Stage 21: Release Tooling

- **Goal:** the tools a release needs, left over from Stage 12: coverage, enforced clang-tidy checks, a version script, a package and a checklist.
- The unit tests for atomic files, the config and the usage history used fixed folder names in `%TEMP%`, so test processes running at the same time deleted each other's files. `test::MakeTestDir()` gives each test its own. Validation: `ctest --preset=debug`: 598 tests, 596 passed and the 2 system tests skipped.
- `BLINKBREAK_ENABLE_COVERAGE` and the `coverage` preset instrument `blinkbreak_core` with clang-cl, because MSVC has source coverage only in Visual Studio Enterprise. `scripts/run_coverage.ps1` runs the unit tests in parallel shards and fails below 80 % line coverage; the first result was 87.4 %. Headers are left out: the linker can keep the copy of an inline function that a test file compiled without instrumentation, which then counts as never run.
- Every check that `.clang-tidy` enables is now an error, and `scripts/run_analysis.ps1` runs them over `src/` and `include/`, not the tests. The old configuration reported 1,429 findings, most of them from options that did not match the code, such as a `k` prefix on every local constant. Checks that conflict with the code style or the Win32 API are off, each with its reason in the file; the rest was fixed in the code, among it uninitialized members, virtual calls in destructors and a callback that was declared but never defined. Now there are 0 findings.
- BlinkBreak is licensed under GPLv3 (`GPL-3.0-only`). The README said MIT, but there was no license file. All commits are by one author, and every library is compatible: Slint offers GPLv3 itself, and Glaze, spdlog, fmt and WinToast are under MIT. "Only" instead of "or later", because Slint is offered under version 3 only.
- Every source, build and script file starts with an SPDX copyright and license line, so a file that is copied elsewhere keeps its license. A pre-commit hook checks new files.
- The About tab shows the copyright, that there is no warranty, a link to the license, and that the app is built with Slint. Validation: UI and app tests, and an off-screen render at the preferred and the minimum window size.
- `cpack --preset=release` writes a portable ZIP with the app, `slint_cpp.dll`, a readme that says where the source code is, the license and `THIRD-PARTY-NOTICES.txt`. `scripts/third_party_notices.py` collects those notices from the build: 232 components, most of them Rust crates in `slint_cpp.dll`. The ZIP leaves out the MSVC runtime DLLs, because the GPL does not allow shipping them, so the app needs the Visual C++ Redistributable. Validation: the ZIP holds these five files, its checksum matches, and the app from it prints its version.
- `scripts/bump_version.ps1` sets the version in both files that hold it, and [RELEASE_CHECKLIST.md](../RELEASE_CHECKLIST.md) lists the steps of a release. Validation: every mode of the script was tried on a copy of the two files.
- The manual checks left from Stages 10 to 12, on 4 monitors. They ran before the license change, with a ZIP that still held the MSVC runtime DLLs:
  - A 15-minute run showed 18 breaks on every monitor, with Skip, Snooze, pause and resume, showing and hiding the window, and a changed setting; the statistics matched the log, which had no warnings or errors. The script that drove it chose the wrong tray entry at the end and stopped the process, so Quit was checked in a second run: exit code 0.
  - With notifications off, 2 breaks came without a toast. With Do Not Disturb on, 3 of 3 breaks were suppressed with `respect_dnd` on, and 2 of 2 appeared with it off.
  - No sign of a leak: handles, GDI and USER objects and private memory stayed the same over 12 times showing and hiding the window, and a copy in daily use had 310 handles and 17 MB of private memory after 23 hours with 18 breaks and toasts. No leak detector was run.

## Stage 22: End Sound, Timed Pauses, Messages in Settings

- **Goal:** three features and the eight existing problems from [FEATURE_RESEARCH.md](FEATURE_RESEARCH.md), and a switch that turns the statistics off.
- **End sound:** off by default. `scripts/generate_sounds.py` makes five sounds (chime, bell, marimba, bowl, harp), so there is no license question. They are resources in the exe, played with `PlaySoundW`. Choosing one in Settings plays it. A break that was skipped, snoozed or suppressed, or that ended while the PC slept, is silent.
- **Tray menu:** Break now, and Pause for 30 minutes, for 1 hour and until tomorrow. "Tomorrow" is the next 06:00 local time, which after midnight is the same morning; the hour is a setting and the menu shows it. The end is a wall-clock time checked in `UpdateUI()`, so it also passes during sleep. When a pause ends while the user is away, it becomes an idle pause. It does not survive a restart.
- **Messages:** one text box per break type with one message per line, saved when it loses the focus, because Enter starts a new line.
- **Statistics off:** nothing is recorded or written. The existing history stays until the user deletes it, which the Statistics tab still offers.
- **Pause problems:** the status text is now derived from the state instead of being stored, which had left "Not started" or a running countdown on screen during a pause. Start clears the idle flag, so a later manual pause no longer ends by itself. A user who leaves during a break finds the timers paused after it.
- **Config problems:** unknown keys are ignored and logged, so an older version can read a newer file. An invalid value gets its default instead of stopping the app. In both an invalid and an unreadable file the user is told in Settings, and the file is kept as `config.json.broken`.
- **Sleep:** a gap of 10 seconds or more between two ticks counts as idle time, not as screen time, and no break starts at once after waking.
- **Idle time during a manual pause** resets the timers but no longer counts as a break taken.
- **Long messages** wrap on the break screen.
- Saving failed now and then with "Access is denied" when tests ran in parallel, probably because a virus scanner held the new file. `WriteFileAtomically()` now retries the rename for a quarter second: 1 of 1,344 repeated tests failed before, 0 of 2,240 after, and a unit test holds the file open.
- **Validation:** `ctest --preset=debug`: 675 tests, 673 passed and the 2 system tests skipped. clang-tidy has 0 findings. The Release build ran on 4 monitors with short intervals, driven through the real tray menu: breaks on demand, all states of the menu, a pause until 06:00, a 12-second gap made by suspending the process, statistics off, and a config file with an unknown and an invalid setting. The sound began 50 to 80 ms after the break ended, measured by the log and the output level, not by ear.
- **Follow-up (2026-12-23):** the unit tests of the idle detector no longer depend on the real idle time, so using the mouse or keyboard cannot make them fail. `IdleDetectorWin` takes a query for the last input, as `DndDetectorWin` does for its state. The tests now also cover the callbacks and the restart of the Windows tick count after 49.7 days. Validation: 60 repeats of the suite, 6 at a time, without a failure.
- **Follow-up (2026-12-23):** a timed pause survives a restart of the app or the PC. Its end is in `state.json` next to the config, not in `statistics.json`, which is not written while the statistics are off. The file is written when the end changes, so a crash or a power cut keeps it too. A pause without an end is still over after a restart, and without `auto_start` the saved pause is dropped, because its end would start timers that the user has to start. An end more than 25 hours away is ignored: the clock was wrong. The timers start from a full interval after such a pause. Validation: `ctest --preset=debug`: 726 tests, 724 passed and the 2 system tests skipped. clang-tidy has 0 findings. A throwaway program with the real `AppController`, timer thread and clock was killed during a pause; a second one went on with it, and a third ended it on time.

## Stage 23: Break Screen Preview, Skip Next Break

- **Goal:** show how much of a break is left at a glance, let the user look at the break screen without waiting for a break, and offer the next break in the tray menu. The flat grey background stays: a gradient or color presets were considered and are not wanted.
- **Progress bar:** a thin bar under the countdown fills once a second, together with the text. It is not animated, because the software renderer would redraw it on every monitor for each frame. It is a bar and not the Timer tab's ring, because that ring hides its middle behind a solid disc, which would show on a see-through screen.
- **Preview:** a button in the Break screen section shows the break screen for 10 seconds with the saved settings. It is no break: the timers run on, nothing is counted, no sound plays and the message rotation stays. Skip, Snooze, **Close preview** and Alt+F4 all close it, so there is a way out when the settings allow neither Skip nor Snooze. A break that is due replaces it.
- **Alt+F4:** the overlays had no close handler, so Slint hid the window, and Alt+F4 removed the break screen from a monitor even with skipping turned off. They now ignore it. It does not skip the break either, because it can be meant for the app that was in front when the break started.
- **Tray menu:** a greyed-out line gives the time until the next break in whole minutes, or says why there is none. **Skip next break** is hidden when the settings do not allow skipping. It leaves the timers as if the break had been skipped the moment it was due, so a short break due right after a skipped long one does not come in its place. It counts as skipped, removes the toast for that break and ends a snooze, for which the state machine now accepts `SkipEvent` while snoozed.
- With both break types off, the tray tooltip counted down from the largest possible number. It now says "Breaks are off".
- **Validation:** `ctest --preset=debug`: 707 tests, 705 passed and the 2 system tests skipped (32 new). clang-tidy has 0 findings. A throwaway program ran the real `AppController` on 4 monitors, with the real tray menu but without a taskbar icon, because a copy in daily use was running: the preview and a break covered every monitor, Alt+F4 closed the preview and left the break alone, and a window without the new handler did close. The Release build ran for a short time with a scratch profile: a break covered the 4 monitors, stayed on Alt+F4 and ended by itself.
- **Follow-up (2026-12-23):** the progress bar is gone again. It was too much on a break screen that is meant to be minimal, and the countdown already gives the time left. `BreakScheduler::GetActiveBreakDuration()`, which only the bar used, went with it. Validation: `ctest --preset=debug`: 705 tests, 703 passed and the 2 system tests skipped, after a rerun of the startup timing test listed under [Open Work](#open-work). clang-tidy has 0 findings. Off-screen renders of a break and a preview, landscape and portrait; the app itself was not run, because a copy in daily use was running.

## Stage 24: Message List, Startup and Memory Tests

- **Goal:** break messages that are easier to edit, and the two problems with the performance tests. All five end sounds stay.
- **Message list:** each message has a field of its own and a Remove button, and an empty field below adds another. The text box from Stage 22 was hard to edit. A change is saved at once on Enter or when the field loses the focus, without the rest of the settings form, so an invalid number elsewhere does not hold it back. The last message cannot be removed.
- **Undo** takes back the changes to a list one by one, also Remove and Restore defaults, up to 50 steps for each break type. It lasts until the app quits: a history in a file would need a view of its own to be of use.
- **Startup test:** `perf_StartupTest.CoreComponentInitialization` went over its 10 ms in 3 of 60 runs. The time was not the console, but the first `std::random_device` of the process, which took 3 to 6 ms. `MessageProvider` created one for a random order that the app never uses. It now does so only for a shuffle, so the app starts faster too: the core needs 0.15 ms instead of 4 ms. The startup tests also use a null sink, like the CPU tests.
- **Memory test:** the 50 MB are the target for the app in the tray. A new test runs the real `AppController` over 150 breaks on 4 monitors and checks the working set (34 MB) and the growth. It has no frame buffers, which come on top while a break is shown: 4 bytes for each pixel, 85 MB on the 4 monitors used here. A real break took the Release build from 43 to 128 MB, and back to 43 MB right after it. That probably explains the 57 MB average in the Stage 21 smoke test. The older memory tests measured reserved address space, which hides leaks; they now measure private memory, with a limit of 1 MB instead of 10.
- **Validation:** `ctest --preset=debug`: 742 tests, 740 passed and the 2 system tests skipped. clang-tidy has 0 findings. The startup test did not fail in 60 runs, with 0.46 ms at most. Off-screen renders of the message list in both themes and at the minimum width. The app itself was not run with the new list, because a copy in daily use was running; that copy stayed at 42.9 MB in the tray for 15 minutes.
- **Follow-up (2026-12-23):** the message list was tried in the Release build through UI Automation, with a scratch profile: removing and editing a message were saved at once, and Undo took both back.

## Stage 25: Locked PC Counts as Away

- **Goal:** the timers and the screen time stop when the user locks the PC, not after the idle threshold, and resting with the PC locked counts as a break.
- **Detection:** `IdleDetectorWin` asks `WTSQuerySessionInformationW(WTSSessionInfoEx)` in its poll, twice a second, and reports the user as idle at once while the session is locked or disconnected. An unknown state counts as unlocked. One query takes 0.11 ms. `WM_WTSSESSION_CHANGE` would need a window and a second path into the controller, to win half a second. The pause, the end of a timed pause and the end of a break work as they do for idle time.
- **Idle time** counts from the lock, so that the mouse on the lock screen does not end it, and starts again when the PC is unlocked, because a camera can do that without any input.
- **Breaks:** a lock as long as a break counts as that break. Without a lock, the limits for idle time stay (20 minutes by default), because someone who only reads gives no input either. An absence counts once for each break type: a break that was on the screen, was snoozed or came before a sleep is not counted again.
- **Sleep:** closing the lid locks the PC and puts it to sleep between two polls. After waking, the first UI update could run before the next poll, see an active user on an unlocked PC, and count the same absence twice. `GetLockedTime()` therefore looks at the lock itself when the last poll is 5 seconds old, and dates the lock to that poll.
- **No new setting:** it follows **Detect idle time**, **Pause the timers while idle** and the two **Count idle time as a break** switches, whose hints now mention the lock.
- **Validation:** 13 new tests, in the full run under [Status](#status). clang-tidy has 0 findings in the detector and in `AppController`. The hints were checked in an off-screen render. The Release build ran with the real query and did not take the unlocked PC for a locked one. With a real lock of 137 seconds, the timers paused at once, the 30-second short break was counted once after 30 seconds and the 5-minute long break was not, moving the mouse on the lock screen changed nothing, and the timers went on after unlocking.

## Stage 26: Breaks Wait During Calls

- **Goal:** no break screen in the middle of a meeting. A break that is due during a call comes a minute after it, because the user has looked at the screen the whole time.
- **Detection:** a call is any app that uses the microphone or the camera, so a recording counts too. `CallDetectorWin` reads the record that Windows keeps for its privacy settings every 2 seconds, in 1.4 ms. It was compared with the active audio sessions while a stream was opened, closed, and cut off by killing its process: both agreed within a tenth of a second. The audio sessions take 4.4 ms and do not know about the camera.
- **Holding:** the timers run on during a call, but a break that is due does not start, and there is no warning for it. When the call ends, any break that is due within the next minute is moved to the end of that minute, so the usual warning comes first. The minute also covers a short gap, such as a change of the headset. If a short and a long break are due, only the long one comes. Break now and Skip next break still work, a snoozed break waits too, and Do Not Disturb is checked when the break finally comes.
- **Not covered:** a break that is already on the screen when a call starts stays there, with Skip and Snooze.
- **Idle time:** someone who only listens gives no input, and was paused as idle after a few minutes. Later the idle time even counted as the break. During a call the user now counts as present, unless the PC is locked, and the idle time starts when the call ends.
- **Display:** the Timer tab and the tray say "Short break after the call" while a break waits. The log names the app that uses the microphone or camera, in case one never lets go of it.
- **Setting:** **Hold breaks during calls** (`notification.hold_during_calls`), on by default.
- **Validation:** 27 new tests, in the full run under [Status](#status). clang-tidy has 0 findings. In a real Teams call, the Release build with short intervals and a scratch profile held a short and a long break, and the tray menu said so. In everyday use, a Teams call and a later use of the microphone by OBS each ended with a short break waiting: the warning came 50 seconds after the end, the break after 60. The settings row was checked in an off-screen render.
