#requires -Version 7.0
<#
.SYNOPSIS
Keeps the high-contrast mapping table and its Theme.qml delegate in step.

.DESCRIPTION
ThemeHighContrast.js lists the keys whose colour follows the Windows high-contrast palette.
Theme.qml turns each of those keys into a property by calling Hc.resolvedColour("<key>", ...).
A key added to the table without that call is dead weight: the table claims the key follows the
system palette while the property keeps its product colour, and nothing else notices. The
reverse is just as bad - a delegation for a key the table does not map silently resolves to the
base colour, which reads as "high contrast does nothing" for that surface.

The script asserts its own check count so a parse that finds no keys cannot pass as success: a
renamed array would otherwise turn every check into a silent skip.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repositoryRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$tablePath = Join-Path $repositoryRoot 'src/ui_qml/qml/ThemeHighContrast.js'
$themePath = Join-Path $repositoryRoot 'src/ui_qml/qml/Theme.qml'

foreach ($path in @($tablePath, $themePath)) {
    if (-not (Test-Path -LiteralPath $path)) {
        throw "missing file: $path"
    }
}

$table = Get-Content -LiteralPath $tablePath -Raw
$theme = Get-Content -LiteralPath $themePath -Raw

function Get-MappedKeys {
    param([string] $Name)

    $match = [regex]::Match($table, "var\s+$Name\s*=\s*\[(.*?)\];", 'Singleline')
    if (-not $match.Success) {
        throw "cannot find $Name in ThemeHighContrast.js; the script would otherwise check nothing"
    }
    $keys = @([regex]::Matches($match.Groups[1].Value, '"([^"]+)"') |
        ForEach-Object { $_.Groups[1].Value })
    if ($keys.Count -eq 0) {
        throw "$Name parsed as empty"
    }
    return $keys
}

$backgroundKeys = @(Get-MappedKeys -Name 'kBackgroundKeys')
$textKeys = @(Get-MappedKeys -Name 'kTextKeys')
$mappedKeys = $backgroundKeys + $textKeys

# The table's documented size. A smaller parse means the extraction broke, not that the product
# shrank, so fail instead of reporting a tidy zero.
if ($mappedKeys.Count -lt 22) {
    throw "parsed $($mappedKeys.Count) mapped keys, expected at least 22; the table or the parse changed"
}

$duplicates = @($mappedKeys | Group-Object | Where-Object { $_.Count -gt 1 } | ForEach-Object { $_.Name })
if ($duplicates.Count -gt 0) {
    throw "a key is mapped twice: $($duplicates -join ', ')"
}

$failures = [System.Collections.Generic.List[string]]::new()
$checks = 0
foreach ($key in $mappedKeys) {
    $checks++
    if (-not $theme.Contains("Hc.resolvedColour(`"$key`"")) {
        $failures.Add("key '$key' is mapped but Theme.qml never calls resolvedColour for it")
    }
}

# Delegations exist for every mapped key; nothing may delegate a key the table does not map.
$delegated = @([regex]::Matches($theme, 'Hc\.resolvedColour\("([^"]+)"') |
    ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
$checks++
$unmapped = @($delegated | Where-Object { $mappedKeys -notcontains $_ })
if ($unmapped.Count -gt 0) {
    $failures.Add("Theme.qml delegates keys the table does not map: $($unmapped -join ', ')")
}

$checks++
if ($delegated.Count -ne ($mappedKeys | Sort-Object -Unique).Count) {
    $failures.Add("the table maps $($mappedKeys.Count) keys but Theme.qml delegates $($delegated.Count)")
}

"keys=$($mappedKeys.Count) background=$($backgroundKeys.Count) text=$($textKeys.Count) checks=$checks failures=$($failures.Count)"
if ($failures.Count -gt 0) {
    $failures | ForEach-Object { "FAIL $_" }
    exit 1
}

foreach ($key in $mappedKeys) {
    "PASS  $key is mapped and delegated"
}
exit 0
