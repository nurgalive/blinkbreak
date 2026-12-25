# Release Checklist

Work through this list for every release, in order. A release is a git tag `vX.Y.Z` and the portable ZIP that CI built from that commit.

## Before the Version Bump

- [ ] `main` is clean and pushed, and [docs/STAGES.md](docs/STAGES.md) lists no open work that blocks the release.
- [ ] [CI](README.md#continuous-integration) is green for the last commit on `main`. It covers the tests, clang-tidy, coverage, formatting and the third-party notices.
- [ ] `ctest --preset=debug` passes with `BLINKBREAK_SYSTEM_TESTS=1`, for a real toast and the real Do Not Disturb query, which CI skips.

## Version and Package

- [ ] `.\scripts\bump_version.ps1 X.Y.Z` (or `-Part major`, `minor` or `patch`).
- [ ] Commit both files as `release: bump version to X.Y.Z`.
- [ ] `git push origin main`, without the tag, and wait until CI is green.
- [ ] Download the artifact `BlinkBreak-win64` from that CI run. It holds the ZIP and its SHA-256 file.

## Check the Package

Unpack the ZIP to a new folder and run that copy, with `APPDATA` pointing at a scratch folder and a short-interval config (see [Running the App](AGENTS.md#running-the-app)).

- [ ] The About section of the settings shows the new version, and the commit without `-dirty`. CI has checked the files in the ZIP and `--version`.
- [ ] 15-minute smoke test: toasts, short and long breaks on every monitor, Skip, Snooze, pause and resume from the tray, a changed setting, hiding and showing the window.
- [ ] A break that is due during a call waits, and comes a minute after the call.
- [ ] No toast appears with notifications off. With `respect_dnd` off, breaks still appear while Do Not Disturb is on.
- [ ] After the smoke test, with only the tray icon left, the working set is below 50 MB: `(Get-Process blinkbreak).WorkingSet64 / 1MB`. While a break is shown, the frame buffers of all monitors come on top.
- [ ] Quit from the tray ends the process with exit code 0, and the log has no warnings or errors.
- [ ] With the Visual C++ Redistributable installed, it starts on a computer without Visual Studio.

## Publish

- [ ] `git tag -a vX.Y.Z -m "BlinkBreak X.Y.Z"` on the commit the ZIP was built from, then `git push origin vX.Y.Z`. The Release workflow makes a draft release with the ZIP from CI; it stops when CI has not passed for that commit or the tag does not match the version.
- [ ] The repository is public and the source link in `README.txt` opens. The GPL asks for the source code as long as the ZIP is offered, so never delete or move the tag of a release.
- [ ] Write the release notes for users in the draft. Keep the note that the app needs the [Visual C++ Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe). Then publish it.
- [ ] Download the ZIP from the release page, compare its checksum, and start it once.
