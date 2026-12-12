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

if ($Expected.Count -eq 0) { throw 'No entry-point tests were specified.' }
$listing = & ctest --test-dir $BuildDirectory --show-only=json-v1
if ($LASTEXITCODE -ne 0) { throw "CTest discovery failed in $BuildDirectory" }
$tests = ($listing | ConvertFrom-Json -AsHashtable).tests
foreach ($name in $Expected) {
    $entry = @($tests.Where({ $_.name -ceq $name }))
    if ($entry.Count -ne 1) {
        throw "Expected one registration for $name, found $($entry.Count)."
    }
    if (-not $entry[0]['command'] -or $entry[0].properties.Where({ $_.name -eq 'DISABLED' -and $_.value })) {
        throw "Entry-point test $name is disabled or has no executable command."
    }
}
Write-Host "Verified $($Expected.Count) entry-point registrations among $($tests.Count) tests."
