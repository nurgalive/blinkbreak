# Scripts

This directory contains utility scripts that support the development and build processes of BlinkBreak.

## Icon Conversion

`convert_icons.py` converts the SVG logos in `resources/` into the multi-resolution `.ico` files that `resources/blinkbreak.rc` embeds in the executable.

It is a manual step, not part of the build. The `.ico` files are tracked in git, and the build only reads them, so it writes nothing into the source tree and needs neither Node.js nor Python. After changing an SVG, run the script and commit the regenerated `.ico` files with it.

### Why not just use Pillow?

Pillow's ICO writer downscales a single image to every frame size, which blurs the small tray icons. The script instead rasterizes the SVG with the Node.js **sharp** library at each target size and packs those PNG frames into the `.ico` by hand.

### Prerequisites

- Python 3.10+
- Node.js 16+
- sharp, installed once into `scripts/node_modules` (ignored by git) from `package-lock.json`:

```powershell
npm ci --prefix scripts
```

The script does not install anything itself; it stops with this command when sharp is missing.

### Usage

```powershell
# Regenerate resources/bb_logo_blue.ico and resources/bb_logo_yellow.ico
python scripts/convert_icons.py

# Convert other files
python scripts/convert_icons.py <input.svg> <output.ico> [<input2.svg> <output2.ico> ...]
```

Each `.ico` holds the sizes `[256, 64, 48, 32, 24, 16]`. The output is deterministic: running it on unchanged SVGs leaves the tracked files byte-identical.

## End Sounds

`generate_sounds.py` writes the sounds for the end of a break to `resources/sounds/*.wav`. Like the icons, they are tracked in git and the build only reads them. It needs only Python, and its output is the same on every run.

## Utilities

- `dump_ico.py`: A little inspection utility script to output and verify the layers, frame counts, and sizing embedded within a generated `.ico` package without needing a hex editor.

## Static Analysis

`run_analysis.ps1` runs clang-tidy over `src/` and `include/` with the checks in `.clang-tidy`. It needs the `ninja-debug` build, which `-BuildFirst` makes, and PowerShell 7.

## Coverage

`run_coverage.ps1` reports the line coverage of `src/core` by the unit tests, built with `clang-cl`. It fails below `-Threshold` (80); `-Html` adds a report with the source lines. Needs PowerShell 7.

## Release Package

`check_package.ps1` checks the ZIP from `cpack --preset=release`: its checksum, that it holds the five expected files and nothing else, and that the app in it prints the right version. CI runs it.

## Version

`bump_version.ps1` sets the version in `CMakeLists.txt` and `include/blinkbreak/version.hpp`; `-Check` only compares them.

## Third-Party Notices

`third_party_notices.py` writes `THIRD-PARTY-NOTICES.txt` for the release package: the licenses of the C++ libraries and of every Rust crate in `slint_cpp.dll`. Run it after a dependency update, on a finished release build. It needs `cargo`, downloads nothing, and stops at a license that is not known to be compatible with GPLv3.

## Memory Analysis

Use the `asan` preset for memory checks ([README.md](../README.md#sanitizers)). Dr. Memory crashes or reports false errors on Windows 11 24H2; the script is still here for other Windows versions.

Use `run_drmemory.ps1` to run a portable Dr. Memory scan against the BlinkBreak executable without installing anything system-wide.

### Usage

```powershell
# Baseline startup/shutdown check (default: runs blinkbreak.exe --version)
.\scripts\run_drmemory.ps1

# Configure + build first, then scan
.\scripts\run_drmemory.ps1 -BuildFirst

# Scan the full app instead of the non-interactive --version path
.\scripts\run_drmemory.ps1 -AppArgs @()

# Force a fresh Dr. Memory download/extract
.\scripts\run_drmemory.ps1 -Redownload
```

### Guidelines

- Use the default invocation first because `--version` exercises startup/shutdown cleanly and exits on its own.
- Use `-AppArgs @()` only when you want to inspect the interactive UI path and are ready to close the app manually.
- Dr. Memory returns a non-zero exit code when it finds errors because the script uses `-exit_code_if_errors 1`.
- Reports are written under `tmp/drmemory-results`, and the script prints the newest `results.txt` path after each run.
- The first run on a new Windows build may auto-generate syscall metadata before re-launching the target.
