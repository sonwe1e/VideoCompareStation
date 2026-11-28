#requires -Version 7.0
param(
    [Parameter(Mandatory)][string]$AnalyzerPath,
    [Parameter(Mandatory)][string]$TestRoot
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
[void][IO.Directory]::CreateDirectory($TestRoot)
$checks = 0
function Check([bool]$condition, [string]$message) {
    if (-not $condition) { throw $message }
    ++$script:checks
}
function Event($t, $kind, $p, $run = 0, $request = 0, [switch]$Stale) {
    $r = [ordered]@{ t = $t; kind = $kind; s = 7; e = 2; topo = 3; tl = 4; al = 0
        gen = 5; dev = 1; req = 0; cmd = $null; p = $p }
    if ($kind -in 14, 15, 16, 17) {
        foreach ($key in 's','e','topo','tl','al','gen','dev') { $r[$key] = 0 }
    }
    if ($run) { $r.run = $run }
    if ($request -and $kind -in 4, 7) {
        $r.is = 7; $r.ie = 2; $r.igen = if ($Stale) { 4 } else { 5 }; $r.idev = 1; $r.ireq = $request
    } elseif ($request) { $r.req = $request }
    $r | ConvertTo-Json -Compress
}
function Fixture($name, [string[]]$events) {
    $path = Join-Path $TestRoot "$name.jsonl"
    [IO.File]::WriteAllLines($path, [string[]](@('{"traceVersion":1}') + $events))
    return $path
}
$multi = Fixture 'windows' @(
    (Event 10 8 90)
    (Event 100000 18 1 11)
    (Event 100010 14 5)
    (Event 100015 15 6)
    (Event 100044 15 5)
    (Event 100051 15 5)
    (Event 100100 4 1 11 101)
    (Event 100150 6 1 11)
    (Event 100180 16 1)
    (Event 100200 4 2 11 102)
    (Event 100210 17 1)
    (Event 100250 7 1 11 101)
    (Event 100270 8 1 11)
    (Event 100280 8 1 11)
    (Event 120000 16 2)
    (Event 120100 6 2 11)
    (Event 120130 16 2 99)
    (Event 120250 7 2 11 102)
    (Event 120270 8 2 11)
    (Event 160010 4 1 11 103)
    (Event 160050 4 1 11 777 -Stale)
    (Event 160100 6 1 11)
    (Event 160110 16 1)
    (Event 160135 17 1)
    (Event 160150 7 1 11 777)
    (Event 160270 8 1 11)
    (Event 170000 19 1)
    (Event 500000 8 44)
    (Event 501000 16 1)
    (Event 501050 17 1)
    (Event 1000000 18 1 12)
    (Event 1000020 4 1 12 201)
    (Event 1000120 6 1 12)
    (Event 1000160 16 1)
    (Event 1000260 17 1)
    (Event 1000300 7 1 12 201)
    (Event 1000310 8 1 12)
    (Event 1001310 8 3 12)
    (Event 1002000 19 3 12)
    (Event 7000000 8 55)
)
$r = & $AnalyzerPath -TracePath $multi -PassThru
Check ($r.Scope -eq 'BoundedPlayback' -and $r.WindowCount -eq 2) 'Both completed runs must contribute.'
Check ($r.CommitCount -eq 5 -and $r.CadenceGapMs.Count -eq 3) 'Navigation, repeat snapshots or inter-run gaps entered cadence.'
Check ($r.CadenceGapMs.Max -eq 40 -and $r.CommitSpanSeconds -eq 0.061) 'Expected 20, 40 and 1 ms intervals.'
Check ([math]::Abs($r.CommitRatePerSecond - 3 / 0.061) -lt 0.0001) 'Rate counts intervals per summed in-window span.'
Check ($r.ReadyPublishUs.Count -eq 3 -and $r.ReadyPublishUs.Max -eq 19900) 'Wrong request join or microsecond units.'
Check ($r.DrawSubmitUs.Count -eq 2 -and $r.DrawSubmitUs.Max -eq 100) 'Renderer observations must be consumed once within each visit.'
Check ($r.PublishedToDrawStartUs.Count -eq 2 -and $r.PublishedToDrawStartUs.Max -eq 40) 'Out-of-bounds or differently tagged renderer events entered the stage.'
Check ($r.DrawAckToPresentUs.Count -eq 2 -and $r.DrawAckToPresentUs.Max -eq 40) 'Relay timings must be in microseconds.'
Check ($r.AckCommitUs.Count -eq 3 -and $r.ReadyCommitMs.Count -eq 3) 'Missing stages must not inherit a prior visit.'
Check ($r.GrabSpanUs.Count -eq 1 -and $r.GrabSpanUs.Max -eq 34) 'A completion must match the grab frame exactly once.'
Check ($r.PreviousCommitToReadyMs.Count -eq 1 -and $r.PreviousCommitToReadyMs.Max -eq -0.070) 'Overlapping preparation is a signed measurement.'
Check ($null -eq $r.PSObject.Properties['CadenceResidualMs']) 'The unattributed gap cannot be reported as scheduler cadence.'
Check ($r.OutlierFrames.Count -eq 1 -and $null -eq $r.OutlierFrames[0].PublishAckUs -and
    $null -eq $r.OutlierFrames[0].AckCommitUs) 'A conflicting ACK cannot establish publication or commit of the requested frame.'
$competing = Fixture 'overlap' @(
    (Event 1 18 5)
    (Event 2 4 5 0 3), (Event 3 6 5 0 3)
    (Event 4 4 5 0 4), (Event 5 6 5 0 4)
    (Event 6 16 5), (Event 7 17 5)
    (Event 8 7 5 0 3), (Event 9 8 5 0 3)
    (Event 10 14 7), (Event 11 14 7), (Event 12 15 7)
    (Event 13 14 7), (Event 14 15 7), (Event 15 15 7)
    (Event 16 19 5)
)
$r = & $AnalyzerPath -TracePath $competing -PassThru
Check ($r.ReadyPublishUs.Max -eq 1 -and $r.PublishAckUs.Max -eq 5 -and
    $r.DrawSubmitUs.Count -eq 0) 'Named requests disambiguate coordinator hops but cannot assign anonymous draws.'
Check ($r.GrabRequestCount -eq 3 -and $r.GrabCompletedCount -eq 3 -and
    $r.GrabSpanUs.Count -eq 0) 'Interleaved same-frame grab completions have no unique owner.'
$empty = Fixture 'no-stages' @((Event 1 18 1), (Event 5 19 1))
$r = & $AnalyzerPath -TracePath $empty -PassThru
Check ($r.WindowCount -eq 1 -and $r.CadenceGapMs.Count -eq 0 -and $null -eq $r.CadenceGapMs.Max -and
    $null -eq $r.LateIntervalPercent -and $null -eq $r.CommitRatePerSecond) 'Empty windows must report absent statistics.'
$old = Fixture 'unmarked' @((Event 3 8 6), (Event 3003 8 7))
$r = & $AnalyzerPath -TracePath $old -PassThru
Check ($r.Scope -eq 'NoPlaybackWindows' -and $r.CommitCount -eq 0) 'Unmarked navigation must not become steady playback.'
$r = & $AnalyzerPath -TracePath $old -WholeTrace -PassThru
Check ($r.Scope -eq 'WholeTraceMixed' -and $r.CadenceGapMs.Max -eq 3) 'Legacy mode must be explicit and labelled.'
$partial = Fixture 'truncated' @((Event 1 18 1))
$failed = $false
try { $null = & $AnalyzerPath -TracePath $partial } catch { $failed = $_.Exception.Message.Contains('Incomplete playback window') }
Check $failed 'A truncated run cannot produce a complete-window report.'
if ($checks -ne 19) { throw "Expected 19 stage assertions, ran $checks." }
Write-Output "$checks playback-stage assertions passed."
