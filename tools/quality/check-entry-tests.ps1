#requires -Version 7.0
# Guards the entry-point smoke tests against silent disappearance. Those tests are the only place
# where the shipped binaries are started for real - a GUI shell start, a single-source start, the CLI
# startup self-check, the fatal-startup log, the PE subsystem types - and nothing else notices if one
# is renamed or deleted: the remaining suite stays green and the entry points simply stop being
# exercised. Deleting a test is a legitimate act, but it must be recorded here with its reason.
#
# The check reads ctest's own registration list rather than the CMake text, so a name that survives in
# a comment or a disabled block cannot satisfy it.
[CmdletBinding()]
param(
    # Build tree whose CTestTestfile.cmake lists the registered tests.
    [Parameter(Position = 0)]
    [string]$BuildDirectory = '',
    [Parameter(Position = 1)]
    [string[]]$Expected = @(
        'app.startup-check',
        'app.cli-diagnostics',
        'app.fatal-startup-log',
        'app.gui-stderr-redirection',
        'app.gui-pe-subsystem',
        'app.cli-pe-subsystem',
        'app.ui-shell-smoke',
        'app.ui-single-source-smoke'
    )
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not $BuildDirectory) {
    $BuildDirectory = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
    $BuildDirectory = Join-Path $BuildDirectory 'out/build/dev'
}
if (-not (Test-Path -LiteralPath $BuildDirectory)) {
    throw "no build tree at $BuildDirectory"
}

$listing = & ctest --test-dir $BuildDirectory -N 2>&1
if ($LASTEXITCODE -ne 0) {
    throw "ctest -N failed in $BuildDirectory"
}

$registered = New-Object 'System.Collections.Generic.HashSet[string]'
foreach ($line in $listing) {
    $match = [regex]::Match([string]$line, '^\s*Test\s+#\d+:\s*(?<name>\S+)')
    if ($match.Success) { [void]$registered.Add($match.Groups['name'].Value) }
}

# A listing that parsed nothing would satisfy every absence check below.
if ($registered.Count -lt 100) {
    throw "parsed only $($registered.Count) registered tests - the ctest listing no longer matches"
}

$missing = New-Object 'System.Collections.Generic.List[string]'
foreach ($name in $Expected) {
    if (-not $registered.Contains($name)) { $missing.Add($name) }
}

Write-Host ("entry tests expected: {0}; registered tests seen: {1}; missing: {2}" -f `
    $Expected.Count, $registered.Count, $missing.Count)

if ($missing.Count -gt 0) {
    foreach ($name in $missing) { Write-Host "  MISSING: $name" }
    Write-Host 'An entry-point test is gone. Restore it, or remove it from this list in the same'
    Write-Host 'change and say why the entry point no longer needs to be started for real.'
    exit 1
}

Write-Host 'all entry-point tests are registered'
exit 0
