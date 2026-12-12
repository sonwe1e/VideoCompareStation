#requires -Version 7.0
param([Parameter(Mandatory)][string]$TestRoot)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$runner = Join-Path $PSScriptRoot '../../../tools/quality/run-gates.ps1'
$root = Join-Path $TestRoot ("gate fixture " + [guid]::NewGuid().ToString('N'))
$build = Join-Path $root 'tools/build'
[void][IO.Directory]::CreateDirectory($build)

# Exercise the process boundary, including pwsh -File argument binding, without recursively
# running the quality suite. The second build slot has no pre-existing dev executable.
@'
[CmdletBinding()]
param([string]$Preset, [string[]]$Target, [switch]$Test, [switch]$TestOnly, [string]$TestRegex)
$ErrorActionPreference = 'Stop'
if ($Preset -cne 'dev2') { throw 'Unexpected preset' }
if ($TestRegex -like '*ChromeGeometry*') {
    $report = Join-Path $env:DVS_REVIEW_EVIDENCE_DIR 'chrome-geometry.txt'
    if (Test-Path -LiteralPath $report) { throw 'Evidence directory was reused' }
    switch (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'scenario') -First 1) {
        'crash' { exit 7 }
        'missing' { exit 0 }
        'clamped' { $line = 'video1440.window.clamped=1440x894 - evidence unavailable' }
        'loop' { $line = 'binding_loops=1' }
        'malformed' { $line = 'binding_loops=unknown' }
        'pass' { $line = 'binding_loops=0' }
        default { throw 'Unexpected scenario' }
    }
    Set-Content -LiteralPath $report -Value $line
} elseif ($TestOnly) {
    if ($TestRegex -cne '^quality\.') { throw 'Wrong quality selector' }
} else {
    Add-Content -LiteralPath (Join-Path $PSScriptRoot 'targets') -Value $Target
}
'@ | Set-Content -LiteralPath (Join-Path $build 'build.ps1')

foreach ($scenario in 'pass', 'crash', 'missing', 'clamped', 'loop', 'malformed') {
    Set-Content -LiteralPath (Join-Path $build 'scenario') -Value $scenario
    $output = & pwsh -NoProfile -File $runner -RepositoryRoot $root -Preset dev2 2>&1 | Out-String
    $success = $LASTEXITCODE -eq 0
    if ($success -ne ($scenario -in 'pass', 'clamped') -or
        ($output -match 'gate=binding-loops skipped') -ne ($scenario -eq 'clamped') -or
        (-not $success -and $output -notmatch 'Gates failed: binding-loops') -or
        ($scenario -eq 'crash' -and $output -notmatch 'gate=binding-loops exit=7')) {
        throw "Unexpected result for $scenario in $root`n$output"
    }
    if ($scenario -eq 'pass') {
        $targets = Get-Content -LiteralPath (Join-Path $build 'targets')
        if (Compare-Object @('format-check-changed', 'dvs_format_check_qml', 'dvs_lint_qml') $targets) {
            throw "Wrong format or lint targets: $targets"
        }
    }
}
