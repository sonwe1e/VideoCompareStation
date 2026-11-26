#requires -Version 7.0
# Runs the pre-handoff gates one at a time through the build wrapper and prints a
# `gate=<name> exit=<code>` line for each. A pipeline that ends in `Select-Object -Last N` reports
# its last command's status, so a failing gate can vanish from a chained one-liner; this script
# reports every gate's own exit code and fails if any of them failed.
[CmdletBinding()]
param(
    [string]$Preset = 'dev',
    # Checkout override for fixtures; the default is the repository this script lives in.
    [string]$RepositoryRoot = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root = if ($RepositoryRoot) {
    [IO.Path]::GetFullPath($RepositoryRoot)
} else {
    [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
}
$wrapper = Join-Path $root 'tools/build/build.ps1'
foreach ($required in @($wrapper)) {
    if (-not (Test-Path -LiteralPath $required)) {
        throw "Missing required path: $required"
    }
}

# Each gate is a wrapper argument list, so a new gate is one line and cannot drift from what the
# wrapper itself accepts. -Target is [string[]], so several targets ride one invocation; the
# earlier form passed the literal text "@('a','b')" as one target name and failed for the wrong
# reason - a gate must be argued exactly as the wrapper documents it.
$gates = @(
    @{ name = 'format-cpp'; args = @('-Target', 'format-check-changed') },
    @{ name = 'format-qml'; args = @('-Target', 'dvs_format_check_qml', 'dvs_lint_qml') },
    @{ name = 'quality-scripts'; args = @('-TestOnly', '-TestRegex', '^quality\.(build-scripts|script-integrity|hardcoded-paths|qml-resources|vcpkg-baseline)$') }
)

$planned = $gates.Count
$executed = 0
$failedGates = [System.Collections.Generic.List[string]]::new()

foreach ($gate in $gates) {
    $arguments = @('-NoProfile', '-File', $wrapper, '-Preset', $Preset) + $gate.args
    & pwsh @arguments
    $code = $LASTEXITCODE
    $executed += 1
    Write-Host ("gate={0} exit={1}" -f $gate.name, $code)
    if ($code -ne 0) {
        $failedGates.Add($gate.name)
    }
}

# A gate that silently disappears (renamed argument, filtered run matching nothing) must not look
# like success, so the script asserts it executed its whole plan.
if ($executed -ne $planned) {
    throw "gate-runner executed $executed gates, expected $planned; the plan and the loop drifted apart."
}

if ($failedGates.Count -gt 0) {
    throw "Gates failed: $($failedGates -join ', '). Each gate's exit code is printed above."
}

Write-Host ("all {0} gates passed" -f $planned)
