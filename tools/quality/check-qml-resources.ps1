#requires -Version 7.0
# Keeps the QML module's explicit resource list and its source tree identical in both
# directions. A QML/JS file that nobody registers in dvs_ui_qml_resources.qrc fails at run
# time ("module is not installed" / window does not load) while the build stays green, which
# turns into a pile of unrelated red tests - the batch-B lesson. The reverse (an entry whose
# file moved away) is just as silent until something loads that module.
[CmdletBinding()]
param(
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
$qmlDirectory = Join-Path $root 'src/ui_qml/qml'
$qrcPath = Join-Path $root 'src/ui_qml/dvs_ui_qml_resources.qrc'
foreach ($required in @($qmlDirectory, $qrcPath)) {
    if (-not (Test-Path -LiteralPath $required)) {
        throw "Missing required path: $required"
    }
}

# Every runtime QML/JavaScript file the module must ship. Sorted so the planned count below
# is deterministic; a nested directory would appear here as a relative path.
$sourceFiles = @(Get-ChildItem -LiteralPath $qmlDirectory -File -Recurse |
    Where-Object { $_.Extension -in @('.qml', '.js') } |
    ForEach-Object { $_.FullName.Substring($qmlDirectory.Length + 1).Replace('\', '/') } |
    Sort-Object)
if ($sourceFiles.Count -eq 0) {
    throw "No QML/JS files found under $qmlDirectory; the checker would pass on nothing."
}

[xml]$resources = Get-Content -LiteralPath $qrcPath -Raw
$entries = @($resources.RCC.qresource | ForEach-Object { @($_.file) } | Where-Object { $_ })
if ($entries.Count -eq 0) {
    throw "No <file> entries found in $qrcPath; the checker would pass on nothing."
}
$entryPaths = @($entries | ForEach-Object { ([string]$_.InnerText).Replace('\', '/') })

$problems = [System.Collections.Generic.List[string]]::new()
# The script asserts its own check count (AGENTS): a missing anchor (no files, no entries)
# must fail instead of turning the checks into silent passes.
$plannedChecks = $sourceFiles.Count + $entries.Count
$executedChecks = 0

foreach ($relative in $sourceFiles) {
    $expectedEntry = "qml/$relative"
    if ($entryPaths -notcontains $expectedEntry) {
        $alias = [IO.Path]::GetFileName($relative)
        $problems.Add("QML/JS file is not registered: $relative (add <file alias=""$alias"">$expectedEntry</file> to $([IO.Path]::GetFileName($qrcPath)))")
    }
    $executedChecks += 1
}

$qrcDirectory = Split-Path -Parent $qrcPath
foreach ($entry in $entries) {
    $path = ([string]$entry.InnerText).Replace('\', '/')
    if (-not (Test-Path -LiteralPath (Join-Path $qrcDirectory $path) -PathType Leaf)) {
        $problems.Add("qrc entry points at a file that does not exist: $path")
    } elseif ($path -match '^qml/(.+)$' -and $sourceFiles -notcontains $Matches[1] -and
        [IO.Path]::GetFileName($path) -ne 'qmldir') {
        # The reverse direction: an entry under qml/ that no longer has a source file (a
        # rename or a typo) would ship a dangling module member. A qmldir is the one legitimate
        # module member that is neither a .qml nor a .js file; its own contents are checked
        # below, so allowing the filename here cannot hide a dangling declaration.
        $problems.Add("qrc entry under qml/ has no QML/JS source file: $path")
    }
    $executedChecks += 1
}

# A module descriptor exists only to declare members that the runtime resolves by name, so a
# declaration that points at a file nobody registers would fail at run time instead of here.
# Each singleton declaration is one check; a qmldir with none is drift, not a pass.
$moduleDescriptor = 'qml/qmldir'
if ($entryPaths -contains $moduleDescriptor) {
    $modulePath = Join-Path $qrcDirectory $moduleDescriptor
    $singletonLines = @(Get-Content -LiteralPath $modulePath |
        Where-Object { $_ -match '^\s*singleton\s+(\w+)\s+\d+\.\d+\s+(\S+\.qml)\s*$' })
    if ($singletonLines.Count -eq 0) {
        throw "$moduleDescriptor declares no singleton; the descriptor checks would pass on nothing."
    }
    $plannedChecks += $singletonLines.Count
    foreach ($line in $singletonLines) {
        $null = $line -match '^\s*singleton\s+(\w+)\s+\d+\.\d+\s+(\S+\.qml)\s*$'
        $target = $Matches[2]
        if ($sourceFiles -notcontains $target) {
            $problems.Add("$moduleDescriptor declares a singleton whose file does not exist: $target")
        } elseif ($entryPaths -notcontains "qml/$target") {
            $problems.Add("$moduleDescriptor declares a singleton whose file is not registered: $target")
        }
        $executedChecks += 1
    }
}

if ($executedChecks -ne $plannedChecks) {
    throw "qml-resources executed $executedChecks checks, expected $plannedChecks; the checker and its inputs drifted apart."
}

if ($problems.Count -gt 0) {
    foreach ($problem in $problems) {
        Write-Host "FAIL: $problem"
    }
    throw "QML module resources do not match the source tree ($($problems.Count) problem(s))."
}

Write-Host "qml-resources OK: $($sourceFiles.Count) QML/JS files and $($entries.Count) qrc entries agree."
