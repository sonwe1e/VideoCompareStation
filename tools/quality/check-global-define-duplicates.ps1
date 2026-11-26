#requires -Version 7.0
# Guards against a source file re-declaring a macro that CMake already defines for every target.
# A bare "#define NOMINMAX" next to "-DNOMINMAX" is a macro redefinition (C4005), which /WX turns
# into a build error - but only in a build tree that actually recompiles that translation unit.
# That is how the release preset broke while the dev tree stayed green, so the cheap guard belongs
# in the default gate set rather than in a note about remembering the release preset.
#
# The global set is read from CMakeLists.txt, not hardcoded: adding or removing a project-wide
# definition is exactly when this check has to change its answer.
[CmdletBinding()]
param(
    # Checkout override for fixtures; the default is the repository this script lives in.
    [string]$RepositoryRoot = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not $RepositoryRoot) {
    $RepositoryRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
}
$RepositoryRoot = (Resolve-Path -LiteralPath $RepositoryRoot).Path

$cmakePath = Join-Path $RepositoryRoot 'CMakeLists.txt'
if (-not (Test-Path -LiteralPath $cmakePath)) {
    throw "no CMakeLists.txt at $cmakePath"
}

# add_compile_definitions(NAME NAME=VALUE $<generator:expression>) - names only, and only the
# leading identifier of a value-carrying token.
$globalDefines = New-Object 'System.Collections.Generic.HashSet[string]'
$cmakeText = Get-Content -LiteralPath $cmakePath -Raw
foreach ($match in [regex]::Matches($cmakeText, '(?m)^\s*add_compile_definitions\((?<body>[^)]*)\)')) {
    foreach ($token in ($match.Groups['body'].Value -split '\s+')) {
        $clean = $token.Trim()
        if (-not $clean -or $clean.StartsWith('$') -or $clean.StartsWith('#')) { continue }
        $name = ($clean -split '=')[0].Trim()
        if ($name -match '^[A-Za-z_][A-Za-z0-9_]*$') { [void]$globalDefines.Add($name) }
    }
}

if ($globalDefines.Count -eq 0) {
    throw 'parsed zero global compile definitions - the CMakeLists.txt pattern no longer matches'
}

$sourceRoots = @(
    (Join-Path $RepositoryRoot 'src'),
    (Join-Path $RepositoryRoot 'tests')
)
$sourceRoots = @($sourceRoots | Where-Object { Test-Path -LiteralPath $_ })
$extensions = @('.cpp', '.h', '.hpp', '.cc', '.cxx')
$files = @()
foreach ($root in $sourceRoots) {
    if (-not (Test-Path -LiteralPath $root)) { continue }
    $files += @(Get-ChildItem -LiteralPath $root -Recurse -File | Where-Object { $extensions -contains $_.Extension })
}
if ($files.Count -eq 0) {
    throw 'found no C++ sources to scan - the directory layout no longer matches'
}

$duplicates = New-Object 'System.Collections.Generic.List[string]'
foreach ($file in $files) {
    $lineNumber = 0
    foreach ($line in (Get-Content -LiteralPath $file.FullName)) {
        ++$lineNumber
        $defineMatch = [regex]::Match($line, '^\s*#\s*define\s+(?<name>[A-Za-z_][A-Za-z0-9_]*)')
        if (-not $defineMatch.Success) { continue }
        $name = $defineMatch.Groups['name'].Value
        if (-not $globalDefines.Contains($name)) { continue }
        $relative = $file.FullName.Substring($RepositoryRoot.Length).TrimStart('\', '/')
        $duplicates.Add("${relative}:${lineNumber} redefines ${name}")
    }
}

Write-Host ("global defines: {0}; files scanned: {1}; duplicates: {2}" -f `
    $globalDefines.Count, $files.Count, $duplicates.Count)

if ($duplicates.Count -gt 0) {
    foreach ($duplicate in $duplicates) { Write-Host "  $duplicate" }
    Write-Host 'A macro that CMake already provides must not be re-defined in source: under /WX a'
    Write-Host 'redefinition is a build error, and only a build tree that recompiles that file sees it.'
    exit 1
}

Write-Host 'no source file redefines a project-wide compile definition'
exit 0
