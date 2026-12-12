#requires -Version 7.0
# Runs the pre-handoff gates one at a time through the build wrapper and prints a
# `gate=<name> exit=<code>` line for each. A pipeline that ends in `Select-Object -Last N` reports
# its last command's status, so a failing gate can vanish from a chained one-liner; this script
# reports every gate's own exit code and fails if any of them failed.
[CmdletBinding()]
param(
    [string]$Preset = 'dev',
    # Checkout override for fixtures; the default is the repository this script lives in.
    [string]$RepositoryRoot = '',
    # The witness gate drives a real 1440x900 window and
    # costs seconds to tens of seconds, so it belongs to the handoff run rather than every edit.
    [switch]$SkipWitness,
    # Release acceptance: build the release preset, package the ZIP and verify its contents. The
    # three steps only make sense together, and doing them by hand invited both a forgotten step
    # and verifying a ZIP left over from an earlier session.
    [switch]$IncludeRelease
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root = if ($RepositoryRoot) {
    [IO.Path]::GetFullPath($RepositoryRoot)
} else {
    [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
}
$wrapper = Join-Path $root 'tools/build/build.ps1'
if (-not (Test-Path -LiteralPath $wrapper -PathType Leaf)) {
    throw "Missing build wrapper: $wrapper"
}

# pwsh -File binds only the first target to -Target. Report each invocation separately.
$gates = @(
    @{ name = 'format-cpp'; args = @('-Target', 'format-check-changed') },
    @{ name = 'format-qml'; args = @('-Target', 'dvs_format_check_qml') },
    @{ name = 'lint-qml'; args = @('-Target', 'dvs_lint_qml') },
    @{ name = 'quality-scripts'; args = @('-TestOnly', '-TestRegex', '^quality\.') }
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

# A unique directory makes a stale report impossible to mistake for this run's result.
$witnessSkipped = $SkipWitness.IsPresent
if ($SkipWitness) {
    Write-Host 'gate=binding-loops skipped: -SkipWitness'
} else {
    $planned++
    $evidenceDirectory = Join-Path $root "out/verification/binding-loops/$([guid]::NewGuid().ToString('N'))"
    [void][IO.Directory]::CreateDirectory($evidenceDirectory)
    $previousDirectory = $env:DVS_REVIEW_EVIDENCE_DIR
    try {
        $env:DVS_REVIEW_EVIDENCE_DIR = $evidenceDirectory
        & pwsh -NoProfile -File $wrapper -Preset $Preset -Target dvs_main_qml_contract_tests -Test `
            -TestRegex '^ui\.MainQmlContractTests\.ChromeGeometryAndScreenshotEvidence$'
        $witnessExit = $LASTEXITCODE
    } finally {
        $env:DVS_REVIEW_EVIDENCE_DIR = $previousDirectory
    }
    $executed++
    $report = Join-Path $evidenceDirectory 'chrome-geometry.txt'
    Write-Host "gate=binding-loops exit=$witnessExit report=$report"
    $lines = @(if (Test-Path -LiteralPath $report -PathType Leaf) { Get-Content -LiteralPath $report })
    $counts = @($lines -cmatch '^binding_loops=')
    if ($witnessExit -ne 0) {
        $failedGates.Add('binding-loops')
    } elseif ($counts.Count -eq 0 -and ($lines -cmatch '^video1440\.window\.clamped=\d+x\d+ ')) {
        Write-Host 'gate=binding-loops skipped: the screen could not fit the 1440x900 capture'
        $witnessSkipped = $true
    } elseif ($counts.Count -ne 1 -or $counts[0] -cne 'binding_loops=0') {
        Write-Host "Expected one binding_loops=0 line, got [$counts]."
        $failedGates.Add('binding-loops')
    }
}

# Release acceptance: build, package, verify - and prove the ZIP is the one just built. A ZIP with
# the same name and the same size already sat in the package directory from an earlier session, so
# a verifier that reads whatever is lying there can report success for a two-week-old artifact.
# Steps are planned as they are attempted (like the witness above), so a failure stops the chain
# instead of making the self-count expect steps that never ran.
if ($IncludeRelease) {
    $releaseStarted = Get-Date
    $planned += 1
    & pwsh -NoProfile -File $wrapper -Preset 'release'
    $buildExit = $LASTEXITCODE
    $executed += 1
    Write-Host ("gate=release-build exit={0}" -f $buildExit)
    if ($buildExit -ne 0) {
        $failedGates.Add('release-build')
    } else {
        $planned += 1
        Push-Location $root
        try {
            & cpack --preset release-zip | Out-Null
            $packageExit = $LASTEXITCODE
        } finally {
            Pop-Location
        }
        $executed += 1
        $packageDirectory = Join-Path $root 'out/package/zip'
        $zip = Get-ChildItem -Path $packageDirectory -Filter 'CompareStation-*-windows-x64.zip' `
            -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        $fresh = [bool]($zip -and $zip.LastWriteTime -ge $releaseStarted)
        $zipName = if ($zip) { $zip.Name } else { 'none' }
        Write-Host ("gate=release-package exit={0} zip={1} fresh={2}" -f $packageExit, $zipName, $fresh)
        if ($packageExit -ne 0 -or -not $fresh) {
            $failedGates.Add('release-package')
        } else {
            $planned += 1
            & pwsh -NoProfile -File (Join-Path $root 'tools/release/verify-release-package.ps1') `
                -ZipPath $zip.FullName | Out-Null
            $verifyExit = $LASTEXITCODE
            $executed += 1
            Write-Host ("gate=release-verify exit={0}" -f $verifyExit)
            if ($verifyExit -ne 0) {
                $failedGates.Add('release-verify')
            }
        }
    }
} else {
    Write-Host 'gate=release-chain skipped: -IncludeRelease runs it (release acceptance, not the dev loop)'
}

# A gate that silently disappears (renamed argument, filtered run matching nothing) must not look
# like success, so the script asserts it executed its whole plan.
if ($executed -ne $planned) {
    throw "gate-runner executed $executed gates, expected $planned; the plan and the loop drifted apart."
}

if ($failedGates.Count -gt 0) {
    throw "Gates failed: $($failedGates -join ', '). Each gate's exit code is printed above."
}

if ($witnessSkipped) {
    Write-Host 'Requested checks completed with binding-loop verification skipped.'
} else {
    Write-Host ("all {0} gates passed" -f $planned)
}
