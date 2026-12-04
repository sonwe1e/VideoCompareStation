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
$validateSetMatch = [regex]::Match($buildText, '\[ValidateSet\(([^\)]+)\)\]\s*\r?\n\s*\[string\]\$TestGroup')
if (-not $validateSetMatch.Success) { throw 'the -TestGroup ValidateSet attribute is not in the build script any more' }
$validateSetNames = @([regex]::Matches($validateSetMatch.Groups[1].Value, "'([^']+)'") |
    ForEach-Object { $_.Groups[1].Value })
if ($validateSetNames.Count -lt 8) { throw "parsed only $($validateSetNames.Count) ValidateSet groups; the attribute format changed" }

$tableMatch = [regex]::Match($buildText, '(?s)\$testGroups\s*=\s*@\{(.*?)\r?\n\}')
if (-not $tableMatch.Success) { throw 'the -TestGroup table is not in the build script any more' }
$groups = [ordered]@{}
foreach ($m in [regex]::Matches($tableMatch.Groups[1].Value, "(?m)^\s*(\w+)\s*=\s*'([^']+)'\s*$")) {
    $groups[$m.Groups[1].Value] = $m.Groups[2].Value
}
if ($groups.Count -lt 8) { throw "parsed only $($groups.Count) groups; the table format changed" }

$missingFromValidateSet = @($groups.Keys | Where-Object { $validateSetNames -cnotcontains $_ })
$missingFromTable = @($validateSetNames | Where-Object { -not $groups.Contains($_) })
if ($missingFromValidateSet.Count -gt 0 -or $missingFromTable.Count -gt 0) {
    throw ("-TestGroup ValidateSet and `$testGroups table drifted apart. " +
        "Missing from ValidateSet: [$($missingFromValidateSet -join ', ')]; " +
        "missing from `$testGroups: [$($missingFromTable -join ', ')].")
}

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

# A group run narrows the UI matrix to representative style and DPI variants. If a suite only ever
# registers the narrowed-away variants, the group would run none of it and still report green, so the
# exclusion has to leave at least one case of every UI suite standing.
$exclusionMatch = [regex]::Match($buildText, "-E'\s*,\s*'([^']+)'")
if (-not $exclusionMatch.Success) { throw 'the group matrix exclusion is not in the build script any more' }
$exclusion = $exclusionMatch.Groups[1].Value
$uiNames = @($names | Where-Object { $_ -match '^ui[.]' })
if ($uiNames.Count -lt 200) { throw "found only $($uiNames.Count) ui tests; expected the UI suites" }
$families = @{}
foreach ($name in $uiNames) {
    $parts = $name -split '[.]'
    $key = if ($parts.Count -ge 2) { "$($parts[0]).$($parts[1])" } else { $parts[0] }
    $kept = -not ($name -match $exclusion)
    $entry = $families[$key]
    if ($null -eq $entry) { $entry = @{ total = 0; kept = 0 } }
    $entry.total += 1
    if ($kept) { $entry.kept += 1 }
    $families[$key] = $entry
}
if ($families.Count -lt 20) { throw "found only $($families.Count) ui families; the naming changed" }
$wiped = @($families.Keys | Where-Object { $families[$_].kept -eq 0 })
if ($wiped.Count -gt 0) {
    throw ("$($wiped.Count) ui suites would run zero cases under a group run: " + ($wiped -join ', '))
}
Write-Output ("test groups: {0} groups cover all {1} registered tests; {2} ui suites keep a representative case" -f $groups.Count, $names.Count, $families.Count)
Write-Output 'every registered test is reachable from a documented development group'
