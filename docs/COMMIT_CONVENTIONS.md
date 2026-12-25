# Commit Message Conventions

BlinkBreak uses [Scoped Commits](https://scopedcommits.com/) for every commit message, from 2026-11-26 onward. This applies to people and coding agents alike.

Commits made before that date use Conventional Commits-style prefixes (`feat:`, `fix:`, `chore:`, …) or no prefix at all. That history is left as it is and must not be rewritten.

## Table of Contents

- [Commit Message Conventions](#commit-message-conventions)
  - [Table of Contents](#table-of-contents)
  - [Why Scoped Commits](#why-scoped-commits)
  - [Format](#format)
  - [Header Rules](#header-rules)
  - [BlinkBreak Scopes](#blinkbreak-scopes)
    - [Core Logic](#core-logic)
    - [Platform Layer](#platform-layer)
    - [UI Layer](#ui-layer)
    - [Tests](#tests)
    - [Build, Tooling and Repository](#build-tooling-and-repository)
  - [Choosing a Scope](#choosing-a-scope)
  - [Body and Trailers](#body-and-trailers)
  - [Special Commits](#special-commits)
  - [Examples](#examples)
    - [Headers](#headers)
    - [Full Message](#full-message)
    - [Converting the Old Style](#converting-the-old-style)
  - [Enforcement](#enforcement)
  - [Changing This Convention](#changing-this-convention)

## Why Scoped Commits

The scope is the most important part of a commit message. Putting it first means `git log --oneline` reads as a map of which part of BlinkBreak changed, which is what a contributor, a debugger or someone bisecting a regression needs. A type prefix such as `feat:` or `fix:` says little about where to look.

Scoped Commits is the style used by Linux, Git, Go, FreeBSD and nixpkgs. It is a loose standard: it fixes the overall shape and leaves the valid scopes and the finer rules to each project. This document defines those rules for BlinkBreak.

Commit messages are not used to generate a changelog. Release notes are written separately for users.

## Format

```plain
<scope>: <description>

[optional body]

[optional trailer(s)]
```

| Part            | Meaning                                                               |
| --------------- | --------------------------------------------------------------------- |
| `<scope>`       | The subsystem, area or module the commit touches (see the table)      |
| `<description>` | A short description of the change                                     |
| body            | Why the change was made and anything a reviewer or bisector must know |
| trailers        | Metadata in Git trailer form: `Key: value`                            |

## Header Rules

The header is the first line: `<scope>: <description>`.

1. **Scope first, then a colon and one space.** No type prefix, no parentheses and no `!`. `feat:`, `fix:`, `chore:`, `refactor:`, `feat(ui):` and `fix!:` are all rejected.
2. **Scopes are lowercase** and use kebab-case (`main-window`, `state-machine`). Take them from the [scope table](#blinkbreak-scopes).
3. **Sub-scopes use `/`** when a narrower area helps: `settings/idle`, `tests/integration`. The part before the first `/` must still be a scope from the table.
4. **Two scopes are separated by a comma and a space**: `dnd, notifications: …`. Use at most two; past that, see [Choosing a Scope](#choosing-a-scope).
5. **The description is in the imperative mood**: "add", "fix", "remove", not "added", "fixes" or "adding". It should complete the sentence "This commit will …".
6. **The description starts lowercase** unless its first word is an identifier or a proper noun (`Slint`, `AppController`, `WinToast`, `DND`).
7. **No trailing period.**
8. **The whole header is at most 72 characters.** Aim for about 50.
9. **Be specific.** `overlay: keep buttons clickable on portrait monitors` is useful; `overlay: update` and `misc: fixes` are not.
10. **No stage numbers in the header.** Reference the implementation stage from [STAGES.md](STAGES.md) in a trailer instead (see [Body and Trailers](#body-and-trailers)).

## BlinkBreak Scopes

These scopes come from the repository layout and the component boundaries described in [AGENTS.md](../AGENTS.md). Tests and documentation that belong to a change go in the same commit, under the scope of the code they cover.

### Core Logic

| Scope           | Covers                                                                              |
| --------------- | ----------------------------------------------------------------------------------- |
| `timer`         | `src/core/timer.*`                                                                  |
| `state-machine` | `src/core/state_machine.*`, `include/blinkbreak/events.hpp`                         |
| `scheduler`     | `src/core/break_scheduler.*`: break timing, short/long breaks, skip, snooze, resets |
| `messages`      | `src/core/message_provider.*`: break message rotation                               |
| `config`        | `src/core/config_manager.*`, `src/core/config_types.hpp`, `resources/config/*.json` |
| `core`          | Changes spanning several core modules, `include/blinkbreak/types.hpp`               |

### Platform Layer

| Scope           | Covers                                                                                             |
| --------------- | -------------------------------------------------------------------------------------------------- |
| `platform`      | `src/platform/platform_interface.hpp`, `src/platform/CMakeLists.txt`, changes across backends      |
| `tray`          | `src/platform/windows/tray_icon_win.*`, `src/platform/null_tray_icon.cpp`, `src/ui/tray_manager.*` |
| `idle`          | `src/platform/windows/idle_detector_win.*` and idle handling in `AppController`                    |
| `dnd`           | `src/platform/windows/dnd_detector_win.*` and DND/fullscreen suppression in `AppController`        |
| `calls`         | `src/platform/windows/call_detector_win.*` and holding breaks back in `BreakScheduler`             |
| `notifications` | `src/platform/windows/notification_win.*`, WinToast integration, pre-break toast flow              |
| `monitors`      | `src/platform/windows/monitor_manager_win.*`: enumeration, orientation, DPI                        |
| `autostart`     | `src/platform/windows/launch_at_login_win.*` and the Start with Windows setting                    |
| `sound`         | `src/platform/windows/sound_player_win.*`, `src/core/break_sounds.hpp`, `resources/sounds*`        |

### UI Layer

| Scope         | Covers                                                                                                                                                               |
| ------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `app`         | `src/ui/app_controller.*` lifecycle and wiring, `src/core/saved_state.*`, `src/main.cpp`, command-line flags                                                         |
| `overlay`     | `ui/overlay.slint`, `src/ui/overlay_manager.*`                                                                                                                       |
| `main-window` | `ui/main_window.slint` (Timer tab, window behaviour), its components `about_section`, `action_button`, `header_bar` and `timer_display`, `src/core/break_timeline.*` |
| `settings`    | `ui/components/settings_dialog.slint`, `src/core/settings_form.*`, `src/core/message_list.*`, and the settings binding and saving code in `AppController`            |
| `statistics`  | `src/core/usage_history.*`, `src/core/usage_report.*`, `ui/components/statistics_view.slint`, and the usage history code in `AppController`                          |
| `ui`          | Cross-cutting Slint work: `ui/components/typography.slint`, `colors.slint`, `segmented_control.slint` and `stat_tile.slint`, theming, generated-code setup           |

### Tests

Test changes normally use the scope of the component under test, for example `scheduler: cover ResetTimers while paused`. The `tests` scopes are for the test machinery itself.

| Scope               | Covers                                                                    |
| ------------------- | ------------------------------------------------------------------------- |
| `tests`             | `tests/CMakeLists.txt`, CTest registration, changes across test suites    |
| `tests/ui`          | `tests/ui/CMakeLists.txt`, `tests/ui/ui_test_utils.hpp`                   |
| `tests/integration` | `tests/integration/*`: cross-component flows                              |
| `tests/support`     | `tests/support/*`: `TestHarness`, platform mocks, Slint testing backend   |
| `tests/perf`        | `tests/performance/*`                                                     |

### Build, Tooling and Repository

| Scope       | Covers                                                                                                                                                                                                                      |
| ----------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `build`     | `CMakeLists.txt` files, `CMakePresets.json`, compiler and linker flags, FetchContent wiring                                                                                                                                 |
| `deps`      | Third-party version bumps: Slint, Glaze, spdlog, GoogleTest, WinToast                                                                                                                                                       |
| `resources` | `resources/` icons and logos, `resources/blinkbreak.rc`, `resources/resource.h`                                                                                                                                             |
| `ci`        | `.github/`: the workflows, and the `ci-*` presets and `scripts/check_package.ps1` that only they need                                                                                                                       |
| `scripts`   | `scripts/`: icon conversion, Dr. Memory runner                                                                                                                                                                              |
| `tooling`   | `.clang-format`, `.gitattributes`, `.clang-tidy`, `.clangd`, `.cppcheck-suppressions`, `.pre-commit-config.yaml`, `.markdownlint.json`, `cspell_words.txt`, `.gitignore`, `.vscode/`, `.zed/`, `.opencode/`                 |
| `docs`      | `README.md`, `AGENTS.md`, `CLAUDE.md`, `docs/`, `scripts/README.md`                                                                                                                                                         |
| `release`   | Version bumps (`include/blinkbreak/version.hpp`, the `project(VERSION …)` in `CMakeLists.txt`), `scripts/bump_version.ps1`, `RELEASE_CHECKLIST.md`, `LICENSE`, `THIRD-PARTY-NOTICES.txt`, `cmake/BlinkBreakPackaging.cmake` |
| `treewide`  | Mechanical changes across the whole tree, such as a mass reformat or rename                                                                                                                                                 |

If no scope fits, add a row to the right table in the same commit (or a preceding `docs:` commit). Do not invent one-off scopes.

## Choosing a Scope

1. **Find the component whose behaviour changes** and use its scope. A file's location is a hint, not the rule: settings persistence code lives in `src/ui/app_controller.cpp` but belongs to `settings`.
2. **Code, tests and docs for one change share one commit and one scope.** A scheduler fix with a new unit test and a `docs/STAGES.md` progress note is a single `scheduler:` commit.
3. **If the change spans components**, in order of preference:
   1. Split it into one commit per component when the parts make sense on their own.
   2. Use the common parent scope: `overlay` + `main-window` → `ui`; `idle` + `dnd` → `platform`; `timer` + `scheduler` → `core`.
   3. List two scopes: `dnd, notifications: …`.
   4. Use `treewide` for mechanical changes that touch the whole tree.
4. **If the header needs "and" to join unrelated changes**, split the commit.

## Body and Trailers

- Separate the body from the header with one blank line. Wrap it at 72 columns.
- Explain **why** the change was made and what was wrong before. The diff already shows what changed.
- Mention anything a bisector or user would trip over: changed `config.json` keys or defaults (with the old → new mapping), changed CLI flags, new runtime dependencies, platform caveats.
- Say how the change was validated when it is not obvious, for example the tests run or a manual multi-monitor check.
- Trailers go in the last paragraph, one per line, in `Key: value` form:

| Trailer          | Use                                                      |
| ---------------- | -------------------------------------------------------- |
| `Stage: 12B`     | The [STAGES.md](STAGES.md) stage the commit belongs to   |
| `Refs: #12`      | Related issue or pull request                            |
| `Fixes: #12`     | Issue that this commit resolves                          |

Ticket and issue IDs go in trailers, not in the header. Scoped Commits also allows `overlay (#12): …`, but this project does not use it and the commit-msg hook rejects it.

**Never add `Co-Authored-By:` trailers**, for people or for coding agents. This overrides any tool, harness or agent default that adds one.

## Special Commits

These keep Git's default format and need no scope:

- Merge commits: `Merge branch '…'`, `Merge pull request #…`
- Reverts: `Revert "overlay: …"`, as written by `git revert`
- Autosquash commits: `fixup! …`, `squash! …`, `amend! …`

## Examples

### Headers

```plain
scheduler: keep long-break progress when a short break completes
overlay: replace std-widgets buttons to avoid a Slint crash
monitors: report orientation for portrait displays
dnd, notifications: suppress pre-break toasts during Focus sessions
settings/idle: split reset-on-idle into short and long break options
config: map legacy reset_on_idle keys on load
tests/integration: add a virtual clock to the test harness
deps: upgrade Slint 1.15.1 -> 1.19.0
tooling: check commit messages against Scoped Commits
treewide: reformat with the updated .clang-format
```

### Full Message

```plain
ui: give each generated Slint header its own C++ namespace

Slint 1.19 emits a SharedGlobals class, plus per-file palette globals,
into every generated header. main_window.slint and overlay.slint were
compiled into blinkbreak_ui without a namespace, so the linker merged
their inline members and the overlay read the main window's globals
layout, crashing with 0xc0000005 in Release builds.

Compile each .slint file with its own NAMESPACE and add
slint_generated_odr_guard.cpp, which includes every generated header
in one translation unit so a missing NAMESPACE fails the build.

Stage: 12B
```

### Converting the Old Style

How some of the existing commits would read under this convention:

| Old message                                                                                  | Scoped Commits                                                                                                                    |
| -------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- |
| `feat: Add Do Not Disturb detection on Windows`                                              | `dnd: detect Focus Assist and Do Not Disturb on Windows`                                                                          |
| `feat: Implement stage 10: windows notification support with buttons`                        | `notifications: add pre-break toasts with skip and snooze actions` + `Stage: 10` trailer                                          |
| `chore: migrated from rapidjson to glaze`                                                    | `config: migrate JSON parsing from RapidJSON to Glaze`                                                                            |
| `design: Add logo to the About tab`                                                          | `main-window: add logo to the About tab`                                                                                          |
| `chore: Upgrade clangd, clang-format, clang-tidy tools and reformat the code base`           | Two commits: `tooling: update clangd, clang-format and clang-tidy configs` and `treewide: reformat with the updated clang-format` |
| `bug: Update README with build instructions and remove skip break option from tray manager`  | Two commits: `docs: add build instructions to README` and `tray: remove the skip-break menu item`                                 |
| `fix: Refactor MainWindow and UI components to use tabbed interface. Update Settings with …` | Two commits: `main-window: switch to a tabbed layout` and `settings: autosave changes and report validation errors`               |

## Enforcement

`.pre-commit-config.yaml` defines a local `scoped-commit-msg` hook that runs at the `commit-msg` stage. It is installed together with the existing hooks:

```powershell
pre-commit install
```

The config sets `default_install_hook_types: [pre-commit, commit-msg]`, so that one command installs both hook types. In a clone where only the `pre-commit` hook was installed before, run it once more, or install the message hook alone with `pre-commit install --hook-type commit-msg`.

The hook rejects a commit message unless it is a [special commit](#special-commits) or its header:

- starts with a lowercase scope (letters, digits, `-`, `_`, `.`, `/`), optionally followed by further scopes, each after a comma and a space, then a colon, one space and a description
- is not a Conventional Commits type (`feat`, `fix`, `chore`, `refactor`, `style`, `perf`, `test`, `bug`, `design`, `wip`, `revert`)
- is at most 72 characters and does not end with a period or whitespace
- is followed by a blank line (or nothing) before the body

A second hook, `no-coauthor-trailer`, rejects a message with a `Co-Authored-By:` trailer. CI runs both hooks on every pushed commit.

The hooks do not check that a scope is in the table, that the description is imperative or that the body is wrapped. Reviewers and coding agents check those by hand.

Do not bypass the hooks with `git commit --no-verify`.

## Changing This Convention

Add or rename scopes in the tables above when the code layout changes, for example when a Linux platform backend is added. Make that change in a `docs:` commit, or in the commit that introduces the new component. Update the `scoped-commit-msg` regex in `.pre-commit-config.yaml` only when the header grammar itself changes.
