#requires -Version 7.0
<#
.SYNOPSIS
    Measures software playback stages within completed schema-v1 PlaybackRunStarted/Stopped
    windows. Use -PassThru for structured reports. For older traces without run boundaries,
    -WholeTrace opts into a mixed-operation report that cannot isolate continuous playback.
.DESCRIPTION
    Time is recorded in microseconds. Anonymous renderer observations must be uniquely
    bracketed by publication and coordinator acknowledgement of the same committed frame visit.
    DrawAckToPresentUs ends at coordinator acknowledgement. Schema v1 has no GPU fence or
    physical screen-present timestamp.
    PreviousCommitToReadyMs is signed: negative values mean preparation overlapped the
    preceding commit. Positive values can include decode, scheduling and other pending work.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string[]]$TracePath,
    [switch]$WholeTrace,
    [switch]$PassThru
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Get-StageSummary([System.Collections.Generic.List[double]]$Samples) {
    $values = $Samples.ToArray()
    [array]::Sort($values)
    $summary = [ordered]@{ Count = $values.Count }
    foreach ($q in 50, 90, 95, 99, 100) {
        $label = if ($q -eq 100) { 'Max' } else { "P$q" }
        $summary[$label] = if ($values.Count) {
            $values[[math]::Min([int][math]::Floor($values.Count * $q / 100), $values.Count - 1)]
        }
    }
    return [pscustomobject]$summary
}

function Get-Scope($r) {
    return "$($r.s)|$($r.e)|$($r.topo)|$($r.tl)|$($r.al)|$($r.gen)|$($r.dev)"
}

function Get-UniqueStage($events, $kind, $upper, $request) {
    if ($null -eq $upper) { return $null }
    $found = $null
    foreach ($event in $events) {
        if ($event.kind -ne $kind -or $event.index -ge $upper.index -or $event.t -gt $upper.t) { continue }
        if ($request -and $event.request -and $request -ne $event.request) { continue }
        if ($null -ne $found) { return $null }
        $found = $event
    }
    return $found
}

function Add-Hop($samples, $name, $from, $to, $divisor = 1) {
    if ($null -ne $from -and $null -ne $to) {
        $value = [double](($to.t - $from.t) / $divisor)
        $samples[$name].Add($value)
        return $value
    }
}

function Measure-Visit($events, $commit, $previous, $stats) {
    $ack = Get-UniqueStage $events 7 $commit $commit.request
    $publish = $null
    $ready = $null
    $draw = $null
    $submitted = $null
    if ($null -ne $ack) {
        $request = if ($ack.request) { $ack.request } else { $commit.request }
        $publish = Get-UniqueStage $events 6 $ack $request
        if ($null -ne $publish) {
            if (-not $request) { $request = $publish.request }
            $ready = Get-UniqueStage $events 4 $publish $request
            # An anonymous publication preceded solely by another request's ready cannot
            # establish a chain to this ACK. A capture can also lack ready events entirely.
            if (-not $publish.request -and $request -and $null -eq $ready -and
                @($events | Where-Object { $_.kind -eq 4 -and $_.index -lt $publish.index }).Count) {
                $publish = $null
            }
        }
        # ACK is observed on arrival, before the coordinator accepts or rejects it. An
        # untagged snapshot cannot confirm an ACK that conflicts with its only publication.
        if ($null -eq $publish -and -not $commit.request -and
            @($events | Where-Object { $_.kind -eq 6 -and $_.index -lt $ack.index }).Count) {
            $ack = $null
        }
    }
    if ($null -ne $publish -and @($events | Where-Object { $_.kind -eq 6 -and $_.index -lt $ack.index }).Count -eq 1) {
        # The renderer has no request id. Two in-flight publications of the same frame
        # make its ownership ambiguous even if the coordinator's request ids disambiguate.
        $observations = @($events | Where-Object {
            $_.index -gt $publish.index -and $_.t -ge $publish.t -and $_.index -lt $ack.index -and $_.t -le $ack.t
        })
        $submitted = Get-UniqueStage $observations 17 $ack 0
        $draw = Get-UniqueStage $observations 16 $ack 0
        if ($null -ne $submitted -and $null -ne $draw -and
            ($draw.index -gt $submitted.index -or $draw.t -gt $submitted.t)) {
            $draw = $null
            $submitted = $null
        }
    }
    $s = $stats.Samples
    $r2p = Add-Hop $s ReadyPublishUs $ready $publish
    $p2a = Add-Hop $s PublishAckUs $publish $ack
    $a2c = Add-Hop $s AckCommitUs $ack $commit
    $r2c = Add-Hop $s ReadyCommitMs $ready $commit 1000
    $null = Add-Hop $s PrepareToDrawStartUs $ready $draw
    $null = Add-Hop $s PublishedToDrawStartUs $publish $draw
    $null = Add-Hop $s DrawSubmitUs $draw $submitted
    $null = Add-Hop $s DrawAckToPresentUs $submitted $ack
    if ($null -ne $previous -and $commit.t -ge $previous.t) {
        $gap = Add-Hop $s CadenceGapMs $previous $commit 1000
        $null = Add-Hop $s PreviousCommitToReadyMs $previous $ready 1000
        if ($gap -gt 33.34) {
            $stats.Outliers.Add([pscustomobject]@{ Window = $stats.Windows; Frame = $commit.frame; GapMs = $gap
                ReadyPublishUs = $r2p; PublishAckUs = $p2a; AckCommitUs = $a2c; ReadyCommitMs = $r2c })
        }
    }
}

function Measure-Window($events, $start, $stop, $stats) {
    $stats.Windows++
    $visits = @{}
    $grabs = @{}
    $previous = $null
    $scope = if ($null -ne $start) { Get-Scope $start }
    $index = 0
    foreach ($r in $events) {
        $index++
        $kind = [int]$r.kind
        $frame = [uint64]$r.p
        $t = [decimal]$r.t
        if ($null -ne $start -and ($t -lt $start.t -or $t -gt $stop.t)) { continue }
        $observed = $kind -in 14, 15, 16, 17
        if ($null -ne $start -and $start.ContainsKey('run')) {
            if ($r.ContainsKey('run')) {
                if ($r.run -ne $start.run) { continue }
            } elseif (-not $observed) { continue }
        }
        if ($observed -and $r.s -and (Get-Scope $r) -ne $scope) { continue }
        if (-not $observed) {
            $live = Get-Scope $r
            if ($null -ne $start -and $live -ne $scope) { continue }
            if ($r.ContainsKey('ireq') -and
                ($r.is -ne $r.s -or $r.ie -ne $r.e -or $r.igen -ne $r.gen -or $r.idev -ne $r.dev -or
                    ($r.req -and $r.ireq -and $r.req -ne $r.ireq))) { continue }
            if ($live -ne $scope) {
                # WholeTrace mode, which has no run markers. Never bridge a version change.
                $visits.Clear()
                $grabs.Clear()
                $previous = $null
                $scope = $live
            }
        }
        $request = if ($r.ContainsKey('ireq') -and $r.ireq) { $r.ireq } else { $r.req }
        $event = [pscustomobject]@{ index = $index; kind = $kind; frame = $frame; t = $t; request = $request }
        if ($kind -in 14, 15) {
            if ($kind -eq 14) {
                $stats.GrabRequestCount++
                if ($grabs.ContainsKey($frame)) {
                    $grabs[$frame].Pending++
                    $grabs[$frame].Start = $null
                } else {
                    $grabs[$frame] = @{ Pending = 1; Start = $event }
                }
            } else {
                $stats.GrabCompletedCount++
                if ($grabs.ContainsKey($frame)) {
                    $grab = $grabs[$frame]
                    if ($null -ne $grab.Start -and $grab.Start.t -le $t) {
                        $null = Add-Hop $stats.Samples GrabSpanUs $grab.Start $event
                    }
                    $grab.Pending--
                    if (-not $grab.Pending) { $grabs.Remove($frame) }
                }
            }
            continue
        }
        if ($frame -eq [uint64]::MaxValue) {
            if ($kind -eq 8) { $visits.Clear(); $previous = $null }
            continue
        }
        if (-not $visits.ContainsKey($frame)) { $visits[$frame] = [System.Collections.Generic.List[object]]::new() }
        if ($kind -ne 8) {
            $visits[$frame].Add($event)
            switch ($kind) {
                4 { $stats.ReadyCount++ }
                6 { $stats.PublishedCount++ }
                7 { $stats.AckCount++ }
            }
        } else {
            if ($null -eq $previous -or $previous.frame -ne $frame) {
                Measure-Visit $visits[$frame] $event $previous $stats
                $stats.CommitCount++
                $previous = $event
            }
            $visits.Remove($frame)
        }
    }
}

foreach ($path in $TracePath) {
    $samples = [ordered]@{}
    foreach ($name in @('CadenceGapMs', 'ReadyPublishUs', 'PrepareToDrawStartUs', 'PublishedToDrawStartUs',
            'DrawSubmitUs', 'DrawAckToPresentUs', 'PublishAckUs', 'AckCommitUs', 'ReadyCommitMs',
            'PreviousCommitToReadyMs', 'GrabSpanUs')) {
        $samples[$name] = [System.Collections.Generic.List[double]]::new()
    }
    $stats = @{ Samples = $samples; Windows = 0; CommitCount = 0; ReadyCount = 0; PublishedCount = 0;
        AckCount = 0; GrabRequestCount = 0; GrabCompletedCount = 0; Outliers = [System.Collections.Generic.List[object]]::new() }
    $events = [System.Collections.Generic.List[object]]::new()
    $start = $null
    $marked = $false
    $eventCount = 0
    $first = $null
    $header = $false
    foreach ($line in [IO.File]::ReadLines((Resolve-Path -LiteralPath $path).ProviderPath)) {
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        $r = $line | ConvertFrom-Json -AsHashtable
        if (-not $header) {
            if ($r.traceVersion -ne 1) { throw "Expected a schema-v1 header in $path." }
            $header = $true
            continue
        }
        if ($r.ContainsKey('overflow')) { throw "Incomplete trace (overflow) in $path." }
        if ($null -eq $first) { $first = [decimal]$r.t }
        $last = [decimal]$r.t
        $eventCount++
        switch ([int]$r.kind) {
            18 {
                if ($null -ne $start) { throw "Overlapping playback windows in $path." }
                $marked = $true
                $start = $r
                $events.Clear()
            }
            19 {
                if ($null -eq $start -or $start.s -ne $r.s -or $start.e -ne $r.e -or
                    ($r.ContainsKey('run') -and $start.ContainsKey('run') -and $r.run -ne $start.run) -or $r.t -lt $start.t) {
                    throw "Unmatched playback stop in $path."
                }
                Measure-Window $events $start $r $stats
                $start = $null
                $events.Clear()
            }
            { $_ -in 4, 6, 7, 8, 14, 15, 16, 17 } {
                if ($null -ne $start -or ($WholeTrace -and -not $marked)) { $events.Add($r) }
            }
        }
    }
    if (-not $eventCount) { throw "Trace $path has no events." }
    if ($null -ne $start) { throw "Incomplete playback window in $path." }
    $mode = 'BoundedPlayback'
    if (-not $marked) {
        $mode = 'NoPlaybackWindows'
        if ($WholeTrace) { $mode = 'WholeTraceMixed'; Measure-Window $events $null $null $stats }
    }
    $gaps = $samples.CadenceGapMs
    $spanMs = 0.0
    $late = 0
    $hist = [ordered]@{ le_17 = 0; '17_34' = 0; '34_50' = 0; '50_84' = 0; gt_84 = 0 }
    foreach ($gap in $gaps) {
        $spanMs += $gap
        if ($gap -gt 17) { $late++ }
        $bucket = if ($gap -le 17) { 'le_17' } elseif ($gap -le 34) { '17_34' }
            elseif ($gap -le 50) { '34_50' } elseif ($gap -le 84) { '50_84' } else { 'gt_84' }
        $hist[$bucket]++
    }
    $report = [ordered]@{ Trace = $path; Scope = $mode; WindowCount = if ($marked) { $stats.Windows } else { 0 }; EventCount = $eventCount
        SpanSeconds = [double](($last - $first) / 1000000); CommitSpanSeconds = $spanMs / 1000
        CommitCount = $stats.CommitCount; ReadyCount = $stats.ReadyCount; PublishedCount = $stats.PublishedCount
        AckCount = $stats.AckCount; CommitRatePerSecond = if ($spanMs -gt 0) { 1000 * $gaps.Count / $spanMs }
        LateIntervalPercent = if ($gaps.Count) { 100.0 * $late / $gaps.Count }; IntervalHistogramMs = $hist
        GrabRequestCount = $stats.GrabRequestCount; GrabCompletedCount = $stats.GrabCompletedCount
        OutlierFrames = $stats.Outliers.ToArray() }
    foreach ($name in $samples.Keys) { $report[$name] = Get-StageSummary $samples[$name] }
    if ($PassThru) { [pscustomobject]$report; continue }
    Write-Output "=== $path"
    $rateText = if ($null -eq $report.CommitRatePerSecond) { 'n/a' } else { '{0:N2}' -f $report.CommitRatePerSecond }
    $lateText = if ($null -eq $report.LateIntervalPercent) { 'n/a' } else { '{0:N2}%' -f $report.LateIntervalPercent }
    Write-Output ("    scope={0} windows={1} events={2} commits={3} commit/s={4} late>17ms={5}" -f
        $mode, $report.WindowCount, $eventCount, $stats.CommitCount, $rateText, $lateText)
    Write-Output ("    interval histogram (ms): " + (($hist.Keys | ForEach-Object { "$_=$($hist[$_])" }) -join ' '))
    foreach ($name in $samples.Keys) {
        $summary = $report[$name]
        if (-not $summary.Count) { Write-Output "    $name no samples"; continue }
        Write-Output ("    {0,-22} n={1} p50={2:N2} p90={3:N2} p95={4:N2} p99={5:N2} max={6:N2}" -f
            $name, $summary.Count, $summary.P50, $summary.P90, $summary.P95, $summary.P99, $summary.Max)
    }
    if ($stats.GrabRequestCount) { Write-Output "    UI grabs: requested=$($stats.GrabRequestCount) completed=$($stats.GrabCompletedCount)" }
    Write-Output "    outliers (>33.34ms): $($stats.Outliers.Count)"
    foreach ($o in $stats.Outliers | Select-Object -First 25) {
        Write-Output ("      window={0} frame={1} gap_ms={2:N2} ready->pub_us={3} pub->ack_us={4} ack->commit_us={5} ready->commit_ms={6}" -f
            $o.Window, $o.Frame, $o.GapMs, $o.ReadyPublishUs, $o.PublishAckUs, $o.AckCommitUs, $o.ReadyCommitMs)
    }
}
