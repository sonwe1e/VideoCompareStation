#requires -Version 7.0
# Keeps the accessibility metadata that other components inherit. These bindings are not visible in
# a screenshot and no behaviour test notices their absence: a button whose label stops feeding
# Accessible.name still draws and still clicks, it just goes silent for a screen reader. Each anchor
# names why it matters, so a deliberate removal has to argue with the reason, not just delete a line.
#
# The check reads the QML sources directly (the accessible names are bindings, not literals a test
# can enumerate) and asserts its own anchor count so a rename cannot quietly reduce the coverage.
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

$anchors = @(
    @{
        file = 'VcsToolButton.qml'
        pattern = 'Accessible\.name:'
        why = 'every transport and toolbar button takes its spoken label from here'
    },
    @{
        file = 'TimelineTracks.qml'
        pattern = 'Accessible\.role: Accessible\.Slider'
        why = 'the timeline is the one control a screen reader must identify as a slider'
    },
    @{
        file = 'TimelineTracks.qml'
        pattern = 'Accessible\.description:'
        why = 'the timeline reports its current frame through the description binding'
    },
    @{
        file = 'ComparisonViewport.qml'
        pattern = 'Accessible\.name: qsTr\("对比非精确对应'
        why = 'an inexact pairing changes how the picture may be read'
    },
    @{
        file = 'NotificationStack.qml'
        pattern = 'Accessible\.name: control\.intentMessage'
        why = 'the intent channel explains a refused or interrupted action'
    },
    @{
        file = 'ChromeRestorePill.qml'
        pattern = 'Accessible\.name: control\.labelText'
        why = 'the capsule is the only on-screen way back when the chrome is hidden'
    },
    @{
        file = 'ImageSourceChip.qml'
        pattern = 'Accessible\.name: qsTr\("%1 源'
        why = 'the image chip is the only place the A/B side and its file are named'
    },
    @{
        file = 'ImageWorkspace.qml'
        pattern = 'Accessible\.name: control\.errorText'
        why = 'the image workspace reports a failed action only through this text'
    },
    @{
        file = 'TabbedInspector.qml'
        pattern = 'Accessible\.role: Accessible\.StaticText\r?\n\s*Accessible\.name: text'
        why = 'the overflow note says some alignment markers are not on the timeline'
    },
    @{
        file = 'ComparisonViewport.qml'
        pattern = 'Accessible\.name: candidateBannerText\.text'
        why = 'the banner says the difference shown is a candidate pairing'
    },
    @{
        file = 'ImageWorkspace.qml'
        pattern = 'Accessible\.name: control\.marqueeNoticeText'
        why = 'copying a colour is confirmed only by this transient line'
    },
    @{
        file = 'ImageWorkspace.qml'
        pattern = 'Accessible\.name: imageDiffUnavailableText\.text'
        why = 'the bar says why the image difference is unavailable'
    },
    @{
        file = 'NearbyFramesCard.qml'
        pattern = 'Accessible\.name: epochText\.text'
        why = 'the badge says a nearby-frame record came from another session'
    },
    @{
        file = 'NearbyFramesCard.qml'
        pattern = 'Accessible\.name: seamTag\.text'
        why = 'the seam tag marks where a loop restarts'
    },
    @{
        file = 'TabbedInspector.qml'
        pattern = 'Accessible\.name: qsTr\("无法精确对应原因'
        why = 'the inspector block holds the reason for an inexact pairing'
    },
    @{
        file = 'TabbedInspector.qml'
        pattern = 'Accessible\.name: qsTr\("间接显示驱动环境'
        why = 'remote sessions change how timing numbers should be read'
    },
    @{
        file = 'ComparisonViewport.qml'
        pattern = 'Accessible\.name: qsTr\("差异不可用。%1"\)'
        why = 'the difference-unavailable panel names which source has no frame for this one'
    },    @{
        file = 'ComparisonViewport.qml'
        pattern = 'Accessible\.name: control\.overlayDetail'
        why = 'the stage overlay explains a failed open; without this name it is silent'
    },
    @{
        file = 'ComparisonViewport.qml'
        pattern = 'qsTr\("无法打开文件。%1"\)'
        why = 'the kept-frame banner must announce the failure, not the symptom'
    },    @{
        file = 'OpenFailureNotice.qml'
        pattern = 'Accessible\.name: message'
        why = 'a refused open explains itself only through this name'
    },
    @{
        file = 'TransportBar.qml'
        pattern = 'Accessible\.role: Accessible\.RadioButton'
        why = 'the continuity-policy options are radios, and their selected state needs the role'
    }
)

$matched = 0
$missing = New-Object 'System.Collections.Generic.List[string]'
foreach ($anchor in $anchors) {
    $path = Join-Path $SourceRoot $anchor.file
    if (-not (Test-Path -LiteralPath $path)) {
        $missing.Add("$($anchor.file): file is gone")
        continue
    }
    $text = Get-Content -LiteralPath $path -Raw
    if ($text -match $anchor.pattern) {
        $matched += 1
    } else {
        $missing.Add("$($anchor.file): $($anchor.why)")
    }
}

# A pattern list that silently shrank would pass every check above.
if ($anchors.Count -lt 19) {
    throw "only $($anchors.Count) accessibility anchors are declared; the list lost entries"
}

Write-Host ("accessibility anchors: {0} declared, {1} matched, {2} missing" -f `
    $anchors.Count, $matched, $missing.Count)

if ($missing.Count -gt 0) {
    foreach ($entry in $missing) { Write-Host "  MISSING: $entry" }
    Write-Host 'Restore the binding, or update this list with the reason the surface no longer needs'
    Write-Host 'to announce itself.'
    exit 1
}

Write-Host 'every accessibility anchor is still in place'
exit 0
