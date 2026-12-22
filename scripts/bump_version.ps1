# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# bump_version.ps1
# Sets the BlinkBreak version in CMakeLists.txt and include/blinkbreak/version.hpp.
#
#   .\scripts\bump_version.ps1 0.2.0          set this version
#   .\scripts\bump_version.ps1 -Part minor    0.1.0 -> 0.2.0
#   .\scripts\bump_version.ps1 -Check         only check that both files agree
#
# It changes the two files and nothing else: no commit and no tag. See RELEASE_CHECKLIST.md.

[CmdletBinding(DefaultParameterSetName = "Version", SupportsShouldProcess)]
param(
    [Parameter(ParameterSetName = "Version", Mandatory, Position = 0)]
    [ValidatePattern('^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)$')]
    [string]$Version,

    [Parameter(ParameterSetName = "Part", Mandatory)]
    [ValidateSet("major", "minor", "patch")]
    [string]$Part,

    [Parameter(ParameterSetName = "Check", Mandatory)]
    [switch]$Check,

    # The folder with CMakeLists.txt; another one only to try the script out.
    [string]$RepoRoot = (Split-Path $PSScriptRoot -Parent)
)

$ErrorActionPreference = "Stop"

$cmakePath = Join-Path $RepoRoot "CMakeLists.txt"
$headerPath = Join-Path $RepoRoot "include/blinkbreak/version.hpp"
$cmake = [IO.File]::ReadAllText($cmakePath)
$header = [IO.File]::ReadAllText($headerPath)

# Every place that holds the version: a pattern with the text before, the value and the text after.
$projectPattern = '(?<before>project\(BlinkBreak\s+VERSION )(?<value>\d+\.\d+\.\d+)(?<after>\b)'
$stringPattern = '(?<before>kVersionString = ")(?<value>[^"]*)(?<after>")'
$partPattern = { param($name) "(?<before>kVersion$name = )(?<value>\d+)(?<after>;)" }

function Get-VersionValue([string]$Text, [string]$Pattern, [string]$What) {
    $found = [regex]::Matches($Text, $Pattern)
    if ($found.Count -ne 1) {
        throw "Expected one $What, found $($found.Count)."
    }
    $found[0].Groups["value"].Value
}

function Set-VersionValue([string]$Text, [string]$Pattern, [string]$Value) {
    [regex]::Replace($Text, $Pattern, { param($m) $m.Groups["before"].Value + $Value + $m.Groups["after"].Value })
}

$current = Get-VersionValue $cmake $projectPattern "project(BlinkBreak VERSION ...) in CMakeLists.txt"
$headerString = Get-VersionValue $header $stringPattern "kVersionString in version.hpp"
$headerParts = ("Major", "Minor", "Patch" |
    ForEach-Object { Get-VersionValue $header (& $partPattern $_) "kVersion$_ in version.hpp" }) -join "."

if ($current -ne $headerString -or $current -ne $headerParts) {
    $message = "The versions differ: CMakeLists.txt $current, kVersionString $headerString, " +
        "kVersionMajor.Minor.Patch $headerParts."
    if ($Check) {
        Write-Host $message
        exit 1
    }
    # Setting a version repairs the difference; raising a part would start from an unclear one.
    if ($Part) { throw "$message Set the version explicitly." }
    Write-Warning $message
}
if ($Check) {
    Write-Host "Version $current in CMakeLists.txt and version.hpp."
    exit 0
}

if ($Part) {
    $major, $minor, $patch = $current.Split(".") | ForEach-Object { [int]$_ }
    $Version = switch ($Part) {
        "major" { "$($major + 1).0.0" }
        "minor" { "$major.$($minor + 1).0" }
        "patch" { "$major.$minor.$($patch + 1)" }
    }
}

$numbers = $Version.Split(".")
$cmake = Set-VersionValue $cmake $projectPattern $Version
$header = Set-VersionValue $header $stringPattern $Version
$header = Set-VersionValue $header (& $partPattern "Major") $numbers[0]
$header = Set-VersionValue $header (& $partPattern "Minor") $numbers[1]
$header = Set-VersionValue $header (& $partPattern "Patch") $numbers[2]

if ($PSCmdlet.ShouldProcess("CMakeLists.txt and version.hpp", "Set version $current -> $Version")) {
    [IO.File]::WriteAllText($cmakePath, $cmake)
    [IO.File]::WriteAllText($headerPath, $header)
    Write-Host "Version $current -> $Version"
    Write-Host "Next: follow RELEASE_CHECKLIST.md; the commit is 'release: bump version to $Version'."
}
