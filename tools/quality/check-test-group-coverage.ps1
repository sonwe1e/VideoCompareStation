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

$selection = Import-PowerShellDataFile -LiteralPath (Join-Path (Split-Path $BuildScript) 'test-groups.psd1')
$groups = $selection.Groups
$parameter = (Get-Command -Name $BuildScript).Parameters['TestGroup']
$allowed = $parameter.Attributes.Where({ $_ -is [System.Management.Automation.ValidateSetAttribute] }).ValidValues
if ($groups.Count -eq 0 -or (Compare-Object -ReferenceObject $allowed -DifferenceObject @($groups.Keys) -CaseSensitive)) {
    throw "The -TestGroup choices [$allowed] differ from the configured selectors [$($groups.Keys)]."
}

$listing = & $CTestExecutable --test-dir $BinaryDir --show-only=json-v1
if ($LASTEXITCODE -ne 0) { throw "CTest discovery failed in $BinaryDir" }
$tests = ($listing | ConvertFrom-Json -AsHashtable).tests
if ($tests.Count -eq 0) { throw 'CTest registered no tests.' }

# CTest matches case sensitively. A broad group can mask a broken, narrower selector.
$names = @($tests.name)
$covered = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
foreach ($group in $groups.Keys) {
    $matchesForGroup = @($names -cmatch $groups[$group])
    if ($matchesForGroup.Count -eq 0) { throw "Test group $group selects no registered tests." }
    foreach ($name in $matchesForGroup) { [void]$covered.Add($name) }
}
$uncovered = @($names | Where-Object { -not $covered.Contains($_) })
if ($uncovered.Count) {
    throw "$($uncovered.Count) tests belong to no development group: $(($uncovered | Select-Object -First 8) -join ', ')"
}

# Optional UI variants may change. Every discovered family needs a representative run.
$uiNames = @($names -cmatch '^ui[.]')
if ($uiNames.Count -eq 0) { throw 'The desktop build registered no UI tests.' }
$families = $uiNames | Group-Object -CaseSensitive { ($_ -split '[.]', 3)[1] }
foreach ($family in $families) {
    if (-not ($family.Group -cnotmatch $selection.RepresentativeExclusion)) {
        throw "A representative group run omits all tests in ui.$($family.Name)."
    }
}
Write-Output "$($groups.Count) groups cover all $($names.Count) tests and keep representatives for $(@($families).Count) UI suites."
