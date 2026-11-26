#requires -Version 7.0
# Instance-level assignments silently replace the bindings a component sets on itself. That class of
# mistake already produced one real regression: an instance that set objectName made the component's
# own object name disappear, and four contract cases failed because they look components up by that
# name. A QML file cannot report this - the assignment simply wins - so the check reads the sources.
#
# Only a component that names itself can lose its name, so the rule is narrow on purpose: for every
# file whose root sets objectName, flag any other file that instantiates it and sets objectName at the
# same time. Width, height and visible are deliberately out of scope: passing those from an instance
# is normal, and flagging them would make the check noise that gets switched off.
[CmdletBinding()]
param(
    [string]$SourceRoot = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not $SourceRoot) {
    $SourceRoot = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'src/ui_qml/qml'
}
if (-not (Test-Path -LiteralPath $SourceRoot)) {
    throw "no QML source directory at $SourceRoot"
}

# Names a component gives itself at its root. Instance assignments elsewhere are the defect.
$selfNamed = @{}
$files = Get-ChildItem -LiteralPath $SourceRoot -Filter '*.qml' -File
foreach ($file in $files) {
    $name = [System.IO.Path]::GetFileNameWithoutExtension($file.Name)
    $lines = Get-Content -LiteralPath $file.FullName
    $depth = 0
    foreach ($line in $lines) {
        $code = ($line -replace '//.*$', '')
        if ($depth -eq 1 -and $code -match '^\s*objectName\s*:') {
            $selfNamed[$name] = $file.Name
            break
        }
        $depth += ([regex]::Matches($code, '\{')).Count
        $depth -= ([regex]::Matches($code, '\}')).Count
        if ($depth -lt 0) { $depth = 0 }
    }
}

if ($selfNamed.Count -lt 1) {
    throw "found no self-named QML components under $SourceRoot; the parser lost its footing"
}

# Sites that already shadowed before this check existed. Each one is reported so the list stays
# visible, but it does not fail the run: the suite is green with them, so nothing looks those
# component names up today. The value of the check is that this list cannot grow silently - a new
# shadowing site fails until someone adds it here with a reason.
$accepted = @{
    'ActiveSourceStrip.qml:VcsToolTip' = 'pre-existing; the tooltip is found by the instance name'
    'ComparisonViewport.qml:RoiTripletStrip' = 'pre-existing; the strip is found by the instance name'
    'Main.qml:VideoTaskTabs' = 'pre-existing; the video tab strip is found by the instance name'
    'Main.qml:ImageWorkspace' = 'pre-existing; the workspace is found by the instance name'
    'Main.qml:NearbyFramesCard' = 'pre-existing; the card is found by the instance name'
    'ImageWorkspace.qml:FolderPairSidebar' = 'pre-existing; the sidebar is found by the instance name'
    'ImageWorkspace.qml:VcsToolTip' = 'pre-existing; the tooltip is found by the instance name'
    'PlayerOsc.qml:TimelineThumbnailPopup' = 'pre-existing; the popup is found by the instance name'
    'VcsMenuItem.qml:VcsToolTip' = 'pre-existing; the tooltip is found by the instance name'
}
$violations = New-Object 'System.Collections.Generic.List[string]'
foreach ($file in $files) {
    $lines = Get-Content -LiteralPath $file.FullName
    $component = $null
    $componentDepth = 0
    $pendingInstantiation = $null
    $depth = 0
    $lineNumber = 0
    foreach ($line in $lines) {
        $lineNumber += 1
        $code = ($line -replace '//.*$', '')

        # An instantiation of a self-named component opens a block whose properties we then watch.
        if ($null -eq $component -and $code -match '^\s*(?:Dvs\.)?([A-Z][A-Za-z0-9_]*)\s*\{\s*$') {
            $candidate = $Matches[1]
            if ($selfNamed.ContainsKey($candidate) -and $candidate -ne [System.IO.Path]::GetFileNameWithoutExtension($file.Name)) {
                $pendingInstantiation = @{ name = $candidate; line = $lineNumber }
                $componentDepth = $depth + 1
            }
        }
        if ($null -ne $pendingInstantiation -and $code -match '^\s*objectName\s*:') {
            $violations.Add(("{0}:{1}: sets objectName on {2}, which names itself in {3}" -f `
                $file.Name, $lineNumber, $pendingInstantiation.name, $selfNamed[$pendingInstantiation.name]))
        }

        $depth += ([regex]::Matches($code, '\{')).Count
        $depth -= ([regex]::Matches($code, '\}')).Count
        if ($null -ne $pendingInstantiation -and $depth -lt $componentDepth) {
            $pendingInstantiation = $null
        }
    }
}

Write-Host ("object name shadowing: {0} self-named components, {1} QML files scanned, {2} violations" -f `
    $selfNamed.Count, $files.Count, $violations.Count)

$failures = New-Object 'System.Collections.Generic.List[string]'
$acceptedHits = New-Object 'System.Collections.Generic.List[string]'
foreach ($violation in $violations) {
    # The key is "<consumer file>:<component>", taken from the message rather than guessed.
    $key = if ($violation -match '^([^:]+):\d+: sets objectName on ([A-Za-z0-9_]+)') {
        "{0}:{1}" -f $Matches[1], $Matches[2]
    } else {
        ''
    }
    if ($key -and $accepted.ContainsKey($key)) {
        $acceptedHits.Add($violation)
    } else {
        $failures.Add($violation)
    }
}
foreach ($hit in $acceptedHits) { Write-Host "  accepted: $hit" }
Write-Host ("accepted shadowing sites: {0}; new violations: {1}" -f $acceptedHits.Count, $failures.Count)

if ($failures.Count -gt 0) {
    foreach ($failure in $failures) { Write-Host "  NEW: $failure" }
    Write-Host 'Drop the instance objectName, or give the component a property to name it instead.'
    exit 1
}

Write-Host 'no new instance shadows a component object name'
exit 0
