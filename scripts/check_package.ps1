# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# check_package.ps1
# Checks the ZIP that cpack --preset=release wrote: its name, its checksum, its size, the files in
# it, and that the app in it starts and prints the version. Exit code 1: a check failed.

param(
    # The folder with the ZIP and its .sha256 file.
    [string]$PackageDir = (Join-Path (Split-Path $PSScriptRoot -Parent) "build/release/package"),
    # The largest accepted ZIP, which is what users download, in MB (1,000,000 bytes).
    [double]$MaxSizeMB = 15
)

#Requires -Version 7.0
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path $PSScriptRoot -Parent
$cmake = Get-Content (Join-Path $repoRoot "CMakeLists.txt") -Raw
$version = [regex]::Match($cmake, 'project\(BlinkBreak\s+VERSION (\d+\.\d+\.\d+)').Groups[1].Value
$zip = Join-Path $PackageDir "BlinkBreak-$version-win64.zip"
if (-not (Test-Path $zip)) { throw "There is no $zip." }

$expectedHash = (Get-Content "$zip.sha256" -Raw).Split()[0]
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $expectedHash) {
    throw "The checksum in $zip.sha256 does not match."
}

$sizeMB = (Get-Item $zip).Length / 1e6
if ($sizeMB -gt $MaxSizeMB) {
    throw ("The ZIP has {0:n1} MB, more than {1} MB." -f $sizeMB, $MaxSizeMB)
}

$folder = Join-Path ([IO.Path]::GetTempPath()) "blinkbreak-package-$([guid]::NewGuid())"
try {
    Expand-Archive $zip $folder
    # Above all, no MSVC runtime DLLs: the GPL does not allow shipping them.
    $expected = "blinkbreak.exe", "LICENSE", "README.txt", "slint_cpp.dll", "THIRD-PARTY-NOTICES.txt"
    $root = "BlinkBreak-$version-win64"
    $files = Get-ChildItem $folder -Recurse -File |
        ForEach-Object { [IO.Path]::GetRelativePath($folder, $_.FullName) -replace '\\', '/' }
    $difference = Compare-Object @($expected | ForEach-Object { "$root/$_" }) @($files)
    if ($difference) {
        $lines = $difference | ForEach-Object { ($_.SideIndicator -eq "<=" ? "missing: " : "extra: ") + $_.InputObject }
        throw "Wrong files in the package:`n$($lines -join "`n")"
    }

    # The app has no console; through a pipe PowerShell waits for it and gets its output.
    $output = & (Join-Path $folder "$root/blinkbreak.exe") --version | Out-String
    if ($LASTEXITCODE -ne 0 -or $output.Trim() -ne "BlinkBreak version $version") {
        throw "blinkbreak.exe --version: exit code $LASTEXITCODE, output '$($output.Trim())'."
    }
} finally {
    if (Test-Path $folder) { Remove-Item $folder -Recurse -Force }
}
Write-Host ("{0}: checksum, files and version are right, {1:n1} MB." -f (Split-Path $zip -Leaf), $sizeMB)
