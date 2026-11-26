#requires -Version 7.0
# Guards the installed vcpkg package set against silent changes. A dependency edit that swaps a
# version or pulls a different port rebuilds a large part of the tree - the 40-minute full rebuild
# class - and nothing in a normal build reports it: the build simply takes much longer much later.
# The baseline records one "<port> <triplet> <version>" line per installed package; drift is a
# gate failure with the exact entries named, and refreshing the baseline is an explicit -Update.
[CmdletBinding()]
param(
    # Checkout override for fixtures; the default is the repository this script lives in.
    [string]$RepositoryRoot = '',
    # Per-checkout installed tree; the default is the local build output.
    [string]$InstalledRoot = '',
    [string]$BaselinePath = '',
    # Rewrite the baseline from the tree instead of comparing.
    [switch]$Update
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root = if ($RepositoryRoot) {
    [IO.Path]::GetFullPath($RepositoryRoot)
} else {
    [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
}
if (-not $InstalledRoot) {
    $InstalledRoot = Join-Path $root 'out/vcpkg/vcpkg/info'
}
if (-not $BaselinePath) {
    $BaselinePath = Join-Path $root 'tools/quality/vcpkg-baseline.txt'
}

if (-not (Test-Path -LiteralPath $InstalledRoot)) {
    # A fresh checkout has no installed tree yet, and saying "passed" here would be a lie about a
    # claim nobody made. Say what is missing and let the build create it.
    Write-Host "vcpkg-baseline skipped: no installed tree at $InstalledRoot"
    exit 0
}

# One list file per installed port: <port>_<version>_<triplet>.list
$actual = [System.Collections.Generic.List[string]]::new()
$lists = @(Get-ChildItem -LiteralPath $InstalledRoot -Filter '*.list' -File)
if ($lists.Count -eq 0) {
    throw "No *.list files under $InstalledRoot; the checker would pass on nothing."
}
foreach ($list in $lists) {
    $name = [IO.Path]::GetFileNameWithoutExtension($list.Name)
    $parts = $name -split '_'
    if ($parts.Count -lt 2) {
        $actual.Add("unparsed $name")
        continue
    }
    $triplet = $parts[-1]
    $version = $parts[-2]
    $port = ($parts[0..($parts.Count - 3)] -join '_')
    $actual.Add("$port $triplet $version")
}
$actualLines = @($actual | Sort-Object)

if ($Update) {
    Set-Content -LiteralPath $BaselinePath -Value $actualLines -Encoding utf8
    Write-Host "vcpkg-baseline updated: $($actualLines.Count) installed packages written to $([IO.Path]::GetFileName($BaselinePath))"
    exit 0
}

if (-not (Test-Path -LiteralPath $BaselinePath)) {
    throw "Missing baseline $BaselinePath; run this script with -Update to record the current tree."
}
$baselineLines = @(Get-Content -LiteralPath $BaselinePath | Where-Object { $_.Trim().Length -gt 0 } | ForEach-Object { $_.Trim() })

$planned = $baselineLines.Count + $actualLines.Count
$executed = 0
$problems = [System.Collections.Generic.List[string]]::new()

foreach ($line in $baselineLines) {
    $executed += 1
    if ($actualLines -notcontains $line) {
        $problems.Add("missing or changed: $line")
    }
}
foreach ($line in $actualLines) {
    $executed += 1
    if ($baselineLines -notcontains $line) {
        $problems.Add("not in the baseline: $line")
    }
}

if ($executed -ne $planned) {
    throw "vcpkg-baseline executed $executed comparisons, expected $planned; the checker and its inputs drifted apart."
}

if ($problems.Count -gt 0) {
    foreach ($problem in $problems) {
        Write-Host "FAIL: $problem"
    }
    throw "The installed vcpkg set differs from the baseline ($($problems.Count) entries). If the change is intended, run this script with -Update and explain the rebuild cost in the commit."
}

Write-Host "vcpkg-baseline OK: $($actualLines.Count) installed packages match the baseline."
