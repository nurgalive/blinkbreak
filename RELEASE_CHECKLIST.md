# Release Checklist

Work through this list for every release, in order. A release is a git tag `vX.Y.Z` and the portable ZIP built from that commit.

## Before the Version Bump

- [ ] `main` is clean and pushed, and [docs/STAGES.md](docs/STAGES.md) lists no open work that blocks the release.
- [ ] `ctest --preset=debug --output-on-failure` passes. For a real toast and the real Do Not Disturb query, run it once more with `BLINKBREAK_SYSTEM_TESTS=1`.
- [ ] `.\scripts\run_analysis.ps1 -BuildFirst` reports 0 findings.
- [ ] `.\scripts\run_coverage.ps1` reports at least 80 % for `src/core`.
- [ ] The clang-format check in [README.md](README.md#clang-format) is clean.
- [ ] After a release build, `python scripts/third_party_notices.py` leaves `THIRD-PARTY-NOTICES.txt` unchanged.

## Version and Package

- [ ] `.\scripts\bump_version.ps1 X.Y.Z` (or `-Part major`, `minor` or `patch`).
- [ ] Commit both files as `release: bump version to X.Y.Z`. Commit before building: the About section of the settings shows the commit, with `-dirty` when tracked files have changes.
- [ ] Quit a BlinkBreak that runs from `build/release`; it keeps the linker from writing `blinkbreak.exe`.
- [ ] `cmake --preset=release`, `cmake --build --preset=release` and `cpack --preset=release`. The ZIP and its SHA-256 file land in `build/release/package`.

## Check the Package

Unpack the ZIP to a new folder and run that copy, with `APPDATA` pointing at a scratch folder and a short-interval config (see [Running the App](AGENTS.md#running-the-app)).

- [ ] The ZIP holds `blinkbreak.exe`, `slint_cpp.dll`, `README.txt`, `LICENSE` and `THIRD-PARTY-NOTICES.txt`, and nothing else. The MSVC runtime DLLs must not be in it: the GPL does not allow shipping them.
- [ ] `blinkbreak.exe --version` and the About section of the settings show the new version, and the About section shows the commit without `-dirty`.
- [ ] 15-minute smoke test: toasts, short and long breaks on every monitor, Skip, Snooze, pause and resume from the tray, a changed setting, hiding and showing the window.
- [ ] A break that is due during a call waits, and comes a minute after the call.
- [ ] No toast appears with notifications off. With `respect_dnd` off, breaks still appear while Do Not Disturb is on.
- [ ] After the smoke test, with only the tray icon left, the working set is below 50 MB: `(Get-Process blinkbreak).WorkingSet64 / 1MB`. While a break is shown, the frame buffers of all monitors come on top.
- [ ] Quit from the tray ends the process with exit code 0, and the log has no warnings or errors.
- [ ] With the Visual C++ Redistributable installed, it starts on a computer without Visual Studio.

## Publish

- [ ] `git tag -a vX.Y.Z -m "BlinkBreak X.Y.Z"` on the commit the ZIP was built from, then `git push origin main vX.Y.Z`.
- [ ] The repository is public and the source link in `README.txt` opens. The GPL asks for the source code as long as the ZIP is offered, so never delete or move the tag of a release.
- [ ] Create the GitHub release from the tag, with a note that the app needs the [Visual C++ Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe), with the ZIP, the SHA-256 file and release notes written for users.
- [ ] Download the ZIP from the release page, compare its checksum, and start it once.
