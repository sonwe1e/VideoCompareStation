#requires -Version 7.0
<#
.SYNOPSIS
    Every registered test must be reachable from at least one documented development group.
.DESCRIPTION
    tools/build/build.ps1 maps -TestGroup names to regexes. A suite that no group selects is still
    covered by an unfiltered -Test, but the documented development loop would silently skip it: a
    change to that area passes the group run and the author believes it was verified.

    The list has to come from ctest itself. The generated CTest files only hold the hand-registered
    cases, because gtest cases are discovered when ctest runs; parsing them tops out near ten percent
    of the suite and would turn this gate into a silent pass over a partial list.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $BinaryDir,
    [Parameter(Mandatory)][string] $BuildScript,
    [Parameter(Mandatory)][string] $CTestExecutable
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if (-not (Test-Path -LiteralPath $BuildScript)) { throw "missing build script: $BuildScript" }

$buildText = Get-Content -LiteralPath $BuildScript -Raw
$tableMatch = [regex]::Match($buildText, '(?s)\$testGroups\s*=\s*@\{(.*?)\r?\n\}')
if (-not $tableMatch.Success) { throw 'the -TestGroup table is not in the build script any more' }
$groups = [ordered]@{}
foreach ($m in [regex]::Matches($tableMatch.Groups[1].Value, "(?m)^\s*(\w+)\s*=\s*'([^']+)'\s*$")) {
    $groups[$m.Groups[1].Value] = $m.Groups[2].Value
}
if ($groups.Count -lt 8) { throw "parsed only $($groups.Count) groups; the table format changed" }

$listing = & $CTestExecutable --test-dir $BinaryDir -N 2>&1 | Out-String
if ($LASTEXITCODE -ne 0) { throw "ctest -N failed in $BinaryDir" }
$names = @([regex]::Matches($listing, '(?m)^\s*Test\s+#\d+:\s+(.+?)\s*$') |
    ForEach-Object { $_.Groups[1].Value })
# Self-guard: a broken listing must fail loudly instead of reporting a clean sweep over nothing.
if ($names.Count -lt 1200) { throw "ctest listed only $($names.Count) tests; expected the full suite" }

$uncovered = @(foreach ($name in $names) {
        $matched = $false
        foreach ($pattern in $groups.Values) {
            if ($name -match $pattern) { $matched = $true; break }
        }
        if (-not $matched) { $name }
    })

if ($uncovered.Count -gt 0) {
    $sample = ($uncovered | Select-Object -First 8) -join [Environment]::NewLine
    throw ("$($uncovered.Count) of $($names.Count) registered tests belong to no development group:" +
        [Environment]::NewLine + $sample)
}

Write-Output "test groups: $($groups.Count) groups cover all $($names.Count) registered tests"
Write-Output 'every registered test is reachable from a documented development group'
