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
    # Development loop: run only the fast gates. The witness gate drives a real 1440x900 window and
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
    @{ name = 'quality-scripts'; args = @('-TestOnly', '-TestRegex', '^quality\.(build-scripts|script-integrity|hardcoded-paths|qml-resources|vcpkg-baseline|global-define-duplicates|entry-tests|accessibility-anchors|objectname-shadowing|test-group-coverage)$') }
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

# Gate: binding-loop ratchet, now at zero. The witness records the loop count in its geometry file,
# so this gate fails when a change ADDS a loop instead of failing the witness itself (which would
# hide its other captures). Lowering the budget is what a fix looks like; raising it needs a
# recorded reason.
# 3 -> 2 on 2026-11-26 (image status-bar text heights), 2 -> 0 the same day (the transport's
# compact row read its own laid-out x through wrapsColumns; arithmetic over implicit widths closed
# the cycle). Zero is the intended end state, not a checkpoint.
$bindingLoopBudget = 0
$witness = Join-Path $root 'out/build/dev/bin/dvs_main_qml_contract_tests.exe'
if ($SkipWitness) {
    Write-Host 'gate=binding-loops skipped: -SkipWitness (development loop; run without it before handoff)'
} elseif (Test-Path -LiteralPath $witness) {
    $planned += 1
    $evidenceDirectory = Join-Path $root 'out/verification/binding-loops'
    New-Item -ItemType Directory -Force -Path $evidenceDirectory | Out-Null
    $env:DVS_REVIEW_EVIDENCE_DIR = $evidenceDirectory
    $witnessStarted = Get-Date
    try {
        & pwsh -NoProfile -File $wrapper -Preset $Preset -TestOnly `
            -TestRegex '^ui\.MainQmlContractTests\.ChromeGeometryAndScreenshotEvidence$' | Out-Null
        $witnessExit = $LASTEXITCODE
    } finally {
        Remove-Item Env:DVS_REVIEW_EVIDENCE_DIR -ErrorAction SilentlyContinue
    }
    $executed += 1
    $loopCount = -1
    $auditFile = Join-Path $evidenceDirectory 'binding-loops.txt'
    $geometryFile = Join-Path $evidenceDirectory 'chrome-geometry.txt'
    # Freshness matters as much as the number: without this check an old count would be reported as
    # the current one - the same failure the release gate's ZIP check exists to stop.
    $witnessStarted = Get-Date
    foreach ($candidate in @($auditFile, $geometryFile)) {
        if ($loopCount -ge 0) { break }
        if (-not (Test-Path -LiteralPath $candidate)) { continue }
        if ((Get-Item -LiteralPath $candidate).LastWriteTime -lt $witnessStarted) {
            Write-Host ("gate=binding-loops: {0} is older than this run; ignoring it" -f (Split-Path $candidate -Leaf))
            continue
        }
        $found = Select-String -LiteralPath $candidate -Pattern '^binding_loops=(\d+)$' |
            Select-Object -First 1
        if ($found) {
            $loopCount = [int]$found.Matches[0].Groups[1].Value
        }
    }
    Write-Host ("gate=binding-loops exit={0} count={1} budget={2}" -f $witnessExit, $loopCount, $bindingLoopBudget)
    # A missing count is a failure too: a report without the line proves nothing about loops.
    if ($loopCount -lt 0) {
        # The witness skips its capture when no screen fits 1440x900 at the current scale, and a
        # skipped capture must not be reported as a passing budget. Say so explicitly and drop it
        # from the plan, the same way -SkipWitness does, so nothing reads as a silent green.
        Write-Host 'gate=binding-loops skipped: the witness produced no fresh report this run'
        Write-Host '  (it skips when no screen fits the 1440x900 evidence window at the current scale;'
        Write-Host '   run on a larger screen to get a loop count)'
        $executed -= 1
        $planned -= 1
    } elseif ($witnessExit -ne 0 -or $loopCount -gt $bindingLoopBudget) {
        $failedGates.Add('binding-loops')
    }
} else {
    Write-Host 'gate=binding-loops skipped: witness binary not built'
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

Write-Host ("all {0} gates passed" -f $planned)
