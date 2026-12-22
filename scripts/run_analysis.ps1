# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# run_analysis.ps1
# Runs clang-tidy with the checks in .clang-tidy over src/ and include/.
# Exit code 0: no findings. 1: findings or a clang-tidy failure.

param(
    # Regular expression for the source paths, relative to the repository, with forward slashes.
    [string]$Filter = "",
    # Parallel clang-tidy processes; the default leaves a quarter of the logical processors free.
    [int]$Jobs = 0,
    [string]$ClangTidy = "clang-tidy",
    # Configure and build the ninja-debug preset first (it also generates the Slint headers).
    [switch]$BuildFirst
)

#Requires -Version 7.0
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path $PSScriptRoot -Parent
$buildDir = Join-Path $repoRoot "build/ninja-debug"
$database = Join-Path $buildDir "compile_commands.json"

if ($BuildFirst) {
    Push-Location $repoRoot
    try {
        cmake --preset ninja-debug
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        cmake --build --preset ninja-debug
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    } finally {
        Pop-Location
    }
}
if (-not (Test-Path $database)) {
    Write-Error "No $database. Run again with -BuildFirst."
}
$tidy = (Get-Command $ClangTidy -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
if ($Jobs -le 0) {
    $Jobs = [Math]::Max(1, [int][Math]::Floor([Environment]::ProcessorCount * 3 / 4))
}

# The ODR guard only includes the headers Slint generates, so there is nothing of ours to check.
$sourceRoot = "$($repoRoot -replace '\\', '/')/src/"
$sources = Get-Content $database -Raw | ConvertFrom-Json |
    ForEach-Object { $_.file -replace '\\', '/' } |
    Where-Object { $_.StartsWith($sourceRoot, "OrdinalIgnoreCase") -and $_ -match '\.cpp$' } |
    Where-Object { $_ -notmatch '/slint_generated_odr_guard\.cpp$' } |
    Where-Object { $_.Substring($sourceRoot.Length - 4) -match $Filter } |
    Sort-Object -Unique
if (-not $sources) {
    Write-Error "No source file matches '$Filter'."
}

# The static analyzer takes about as long as all other checks together, so it runs as a job of its
# own. That halves the wait for the largest file, which decides how long the whole run takes.
$passes = @{
    checks   = "--checks=-clang-analyzer-*"
    analyzer = "--checks=-bugprone-*,-concurrency-*,-cppcoreguidelines-*,-google-*,-misc-*,-modernize-*,-performance-*,-portability-*,-readability-*"
}
$work = $sources | Sort-Object { (Get-Item $_).Length } -Descending | ForEach-Object {
    foreach ($pass in $passes.Keys) { [pscustomobject]@{ File = $_; Pass = $pass; Checks = $passes[$pass] } }
}

$watch = [Diagnostics.Stopwatch]::StartNew()
Write-Host "clang-tidy: $(@($sources).Count) files, $Jobs jobs"
$results = $work | ForEach-Object -ThrottleLimit $Jobs -Parallel {
    $time = [Diagnostics.Stopwatch]::StartNew()
    $output = & $using:tidy -p $using:buildDir --quiet $_.Checks $_.File 2>&1 | ForEach-Object { "$_" }
    [pscustomobject]@{
        File = $_.File; Pass = $_.Pass; ExitCode = $LASTEXITCODE; Output = $output; Seconds = $time.Elapsed.TotalSeconds
    }
}

# A finding in a header shows up once for every source that includes it, with differently spelled
# paths, so compare full paths.
$findings = foreach ($line in $results.Output) {
    if ($line -match '^(?<file>[A-Za-z]:[^:]+):(?<line>\d+):(?<column>\d+): (?:warning|error): (?<text>.*)$') {
        "{0}:{1}:{2}: {3}" -f [IO.Path]::GetRelativePath($repoRoot, [IO.Path]::GetFullPath($Matches.file)),
            $Matches.line, $Matches.column, $Matches.text
    }
}
$findings = @($findings | Sort-Object -Unique)
$findings | ForEach-Object { Write-Host $_ }

$failed = @($results | Where-Object ExitCode -NE 0)
if ($failed -and -not $findings) {
    # clang-tidy failed without a finding, for example on a bad option.
    $failed | ForEach-Object { Write-Host "$($_.File) ($($_.Pass)):"; $_.Output | Select-Object -Last 10 | Write-Host }
}

$slowest = $results | Sort-Object Seconds -Descending | Select-Object -First 1
Write-Host ("{0} finding(s) in {1:n0} s; slowest: {2} ({3}, {4:n0} s)" -f $findings.Count, $watch.Elapsed.TotalSeconds,
    (Split-Path $slowest.File -Leaf), $slowest.Pass, $slowest.Seconds)
exit ($failed -or $findings ? 1 : 0)
