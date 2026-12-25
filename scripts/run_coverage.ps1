# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# run_coverage.ps1
# Builds the unit tests with clang-cl coverage, runs them and reports the line coverage of
# src/core. Exit code 1: a failed step, a failed test, or coverage below -Threshold.

param(
    # Lowest accepted line coverage of src/core, in percent.
    [double]$Threshold = 80,
    # Test processes and compile jobs at the same time.
    [int]$Jobs = 6,
    # CI uses ci-coverage, which takes the Visual Studio paths from the developer shell.
    [ValidateSet("coverage", "ci-coverage")]
    [string]$Preset = "coverage",
    # Also write an HTML report with the source lines.
    [switch]$Html
)

#Requires -Version 7.0
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path $PSScriptRoot -Parent
$buildDir = Join-Path $repoRoot "build/coverage"
$reportDir = Join-Path $buildDir "coverage-report"
$testExe = Join-Path $buildDir "tests/blinkbreak_tests.exe"

Push-Location $repoRoot
try {
    cmake --preset $Preset | Out-Host
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    cmake --build --preset $Preset --parallel $Jobs | Select-Object -Last 3 | Out-Host
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
} finally {
    Pop-Location
}

# The LLVM tools must match the compiler that wrote the profile.
$compiler = (Select-String -Path (Join-Path $buildDir "CMakeCache.txt") -Pattern '^CMAKE_CXX_COMPILER:\w+=(.+)$').Matches[0].Groups[1].Value
$llvmBin = Split-Path $compiler -Parent
$profdata = Join-Path $llvmBin "llvm-profdata.exe"
$llvmCov = Join-Path $llvmBin "llvm-cov.exe"

New-Item -ItemType Directory -Force $reportDir | Out-Null
Get-ChildItem $reportDir -Filter *.profraw | Remove-Item

# GoogleTest splits the tests over the processes; each one writes its own profile.
$shards = 0..($Jobs - 1) | ForEach-Object -ThrottleLimit $Jobs -Parallel {
    $start = [Diagnostics.ProcessStartInfo]::new($using:testExe, "--gtest_brief=1")
    $start.WorkingDirectory = $using:reportDir
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $start.UseShellExecute = $false
    $start.Environment["GTEST_TOTAL_SHARDS"] = "$using:Jobs"
    $start.Environment["GTEST_SHARD_INDEX"] = "$_"
    $start.Environment["LLVM_PROFILE_FILE"] = Join-Path $using:reportDir "shard-$_.profraw"
    $process = [Diagnostics.Process]::Start($start)
    $errors = $process.StandardError.ReadToEndAsync()
    $output = $process.StandardOutput.ReadToEnd()
    $process.WaitForExit()
    [pscustomobject]@{ Index = $_; ExitCode = $process.ExitCode; Output = $output + $errors.Result }
}
$failed = @($shards | Where-Object ExitCode -NE 0)
$failed | ForEach-Object {
    Write-Host "Test shard $($_.Index) failed (exit code $($_.ExitCode)):"
    $_.Output -split "`r?`n" | Select-String -Pattern 'FAILED|Failure|error:' | Select-Object -First 20 | Out-Host
}

$merged = Join-Path $reportDir "core.profdata"
& $profdata merge -sparse -o $merged (Get-ChildItem $reportDir -Filter *.profraw).FullName
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$sources = Join-Path $repoRoot "src\core"
# Only blinkbreak_core is instrumented, but the linker may keep the copy of an inline function that
# a test file compiled, which counts as never run. So the headers are left out.
$ignore = "-ignore-filename-regex=\.hpp$"
$export = & $llvmCov export -summary-only $ignore "-instr-profile=$merged" $testExe $sources | ConvertFrom-Json
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$data = $export.data[0]
$data.files | Sort-Object { $_.summary.lines.percent } | ForEach-Object {
    [pscustomobject]@{
        File        = Split-Path $_.filename -Leaf
        "Lines %"   = [Math]::Round($_.summary.lines.percent, 1)
        Uncovered   = $_.summary.lines.count - $_.summary.lines.covered
        "Branches %" = $_.summary.branches.count ? [Math]::Round($_.summary.branches.percent, 1) : $null
    }
} | Format-Table | Out-Host

if ($Html) {
    & $llvmCov show -format=html $ignore "-output-dir=$reportDir/html" "-instr-profile=$merged" $testExe $sources
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Host "HTML report: $(Join-Path $reportDir 'html/index.html')"
}

$percent = $data.totals.lines.percent
Write-Host ("src/core line coverage: {0:n1} % (threshold {1} %)" -f $percent, $Threshold)
exit ($failed -or $percent -lt $Threshold ? 1 : 0)
