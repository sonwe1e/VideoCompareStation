#requires -Version 7.0
# Generates the performance-gate video fixtures that were previously hand-provisioned: the
# 1080p60 and 1080p120 one/two/three-source clips, the rotation-metadata clip, and the diff pair
# (through the existing contract-carrying generator). Every clip is verified with ffprobe before
# the script reports success, because a wrong extent or frame rate turns the gate into a different
# measurement while still "passing".
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateNotNullOrEmpty()]
    [string]$Ffmpeg,

    [ValidateNotNullOrEmpty()]
    [string]$Ffprobe = (Join-Path (Split-Path -Parent $Ffmpeg) 'ffprobe.exe'),

    [string]$FixtureRoot = $env:DVS_PERFORMANCE_FIXTURE_ROOT,

    # Gate default is 300 s; a short duration is useful for smoke-running this script itself.
    [ValidateRange(1, 3600)]
    [int]$DurationSeconds = 300,

    # The gate fails with playback-ended-before-duration when the clip's last frame presents before
    # its own timer reaches the requested duration, so the fixtures have to outlast the run. A clip
    # that is exactly as long as the measurement is a one-frame race.
    [ValidateRange(0, 60)]
    [int]$MarginSeconds = 5,

    # x264 quality. CRF 20 is near-lossless for this synthetic source (~11 Mbps at 1080p60), which
    # is a stress ceiling rather than typical review footage; CRF 26 lands near 4.6 Mbps and is the
    # set the gate's 0.5% drop budget should be measured on.
    [ValidateRange(0, 51)]
    [int]$Crf = 20,

    [switch]$SkipDiffPair
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if (-not (Test-Path -LiteralPath $Ffmpeg -PathType Leaf)) {
    throw "FFmpeg executable was not found: $Ffmpeg"
}
if (-not (Test-Path -LiteralPath $Ffprobe -PathType Leaf)) {
    throw "ffprobe executable was not found: $Ffprobe"
}
if (-not $FixtureRoot) {
    throw 'Set FixtureRoot or DVS_PERFORMANCE_FIXTURE_ROOT.'
}
if (-not (Test-Path -LiteralPath $FixtureRoot -PathType Container)) {
    New-Item -ItemType Directory -Path $FixtureRoot -Force | Out-Null
}
$resolvedFixtureRoot = (Resolve-Path -LiteralPath $FixtureRoot).Path

# Content differs per source so a comparison has something to compare: motion + colour bars + a
# synthetic pattern with a moving element. Encoders are fixed so two machines with the same FFmpeg
# build produce the same bytes; the recorded hashes describe the local build either way.
$content = @{
    a = 'testsrc2=size=1920x1080:rate={0}:duration={1}'
    b = 'testsrc=size=1920x1080:rate={0}:duration={1}'
    c = 'smptebars=size=1920x1080:rate={0}:duration={1}'
}
$checks = 0
$manifest = [System.Collections.Generic.List[object]]::new()

function Invoke-Ffmpeg {
    param([Parameter(Mandatory)][string[]]$Arguments, [Parameter(Mandatory)][string]$What)

    $output = & $Ffmpeg -hide_banner -loglevel error -y @Arguments 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "ffmpeg failed for $What (exit $LASTEXITCODE):`n$($output -join "`n")"
    }
}

function New-FixtureClip {
    param(
        [Parameter(Mandatory)][string]$Name,
        [Parameter(Mandatory)][int]$Rate,
        [Parameter(Mandatory)][string]$Letter
    )

    $path = Join-Path $resolvedFixtureRoot $Name
    $source = ($content[$Letter] -f $Rate, ($DurationSeconds + $MarginSeconds))
    $gop = 2 * $Rate
    Invoke-Ffmpeg -What $Name -Arguments @(
        '-f', 'lavfi', '-i', $source,
        '-c:v', 'libx264', '-preset', 'veryfast', '-crf', "$Crf", '-pix_fmt', 'yuv420p',
        '-g', "$gop", '-keyint_min', "$gop", '-sc_threshold', '0', '-an',
        $path
    )
    return $path
}

function Get-VideoProbe {
    param([Parameter(Mandatory)][string]$Path)

    $raw = & $Ffprobe -v error -select_streams 'v:0' `
        -show_entries 'stream=width,height,r_frame_rate,nb_frames,duration:stream_tags=rotate:stream_side_data=rotation' `
        -of 'json' $Path 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "ffprobe failed for $Path (exit $LASTEXITCODE): $($raw -join ' ')"
    }
    $stream = @((($raw -join "`n") | ConvertFrom-Json).streams)[0]
    if ($null -eq $stream) {
        throw "ffprobe returned no video stream for $Path"
    }
    $rotation = ''
    $tagsProperty = $stream.PSObject.Properties['tags']
    if ($null -ne $tagsProperty -and $null -ne $tagsProperty.Value) {
        $rotateProperty = $tagsProperty.Value.PSObject.Properties['rotate']
        if ($null -ne $rotateProperty) {
            $rotation = [string]$rotateProperty.Value
        }
    }
    $sideDataProperty = $stream.PSObject.Properties['side_data_list']
    if ($null -ne $sideDataProperty) {
        foreach ($sideData in @($sideDataProperty.Value)) {
            $rotationProperty = $sideData.PSObject.Properties['rotation']
            if ($null -ne $rotationProperty) {
                $rotation = [string]$rotationProperty.Value
            }
        }
    }
    return [pscustomobject]@{
        Width    = [int]$stream.width
        Height   = [int]$stream.height
        Rate     = [string]$stream.r_frame_rate
        Frames   = [int]$stream.nb_frames
        Rotation = $rotation
    }
}

function AssertFixture {
    param(
        [Parameter(Mandatory)][string]$Path,
        [Parameter(Mandatory)][int]$Rate,
        [Parameter(Mandatory)][int]$Width,
        [Parameter(Mandatory)][int]$Height,
        [string]$RequiredRotation = ''
    )

    $probe = Get-VideoProbe -Path $Path
    $script:checks++
    if ($probe.Width -ne $Width -or $probe.Height -ne $Height) {
        throw "$([System.IO.Path]::GetFileName($Path)) has extent $($probe.Width)x$($probe.Height), expected ${Width}x${Height}"
    }
    $script:checks++
    if ($probe.Rate -ne "$Rate/1") {
        throw "$([System.IO.Path]::GetFileName($Path)) runs at $($probe.Rate), expected $Rate/1"
    }
    $script:checks++
    $expectedFrames = $Rate * ($DurationSeconds + $MarginSeconds)
    if ([Math]::Abs($probe.Frames - $expectedFrames) -gt $Rate) {
        throw "$([System.IO.Path]::GetFileName($Path)) has $($probe.Frames) frames, expected about $expectedFrames"
    }
    if ($RequiredRotation) {
        $script:checks++
        if (-not ($probe.Rotation -eq $RequiredRotation -or $probe.Rotation -eq "-$RequiredRotation")) {
            throw "$([System.IO.Path]::GetFileName($Path)) carries rotation '$($probe.Rotation)', expected $RequiredRotation"
        }
    }
    $script:manifest.Add([pscustomobject]@{
            file      = [System.IO.Path]::GetFileName($Path)
            bytes     = (Get-Item -LiteralPath $Path).Length
            sha256    = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
            frames    = $probe.Frames
            rate      = $probe.Rate
            extent    = "$($probe.Width)x$($probe.Height)"
            rotation  = $probe.Rotation
            seconds   = $DurationSeconds + $MarginSeconds
            gateSeconds = $DurationSeconds
        })
}

$generated = [System.Collections.Generic.List[string]]::new()
foreach ($spec in @(
        @{ Name = 'gate-1080p60-a.mp4'; Rate = 60; Letter = 'a' },
        @{ Name = 'gate-1080p60-b.mp4'; Rate = 60; Letter = 'b' },
        @{ Name = 'gate-1080p60-c.mp4'; Rate = 60; Letter = 'c' },
        @{ Name = 'gate-1080p120-a.mp4'; Rate = 120; Letter = 'a' },
        @{ Name = 'gate-1080p120-b.mp4'; Rate = 120; Letter = 'b' },
        @{ Name = 'gate-1080p120-c.mp4'; Rate = 120; Letter = 'c' })) {
    $path = New-FixtureClip -Name $spec.Name -Rate $spec.Rate -Letter $spec.Letter
    AssertFixture -Path $path -Rate $spec.Rate -Width 1920 -Height 1080
    $generated.Add($path)
    Write-Output "generated $($spec.Name) ($DurationSeconds s, $($spec.Rate) fps)"
}

# The rotated profile exercises the container's rotation metadata, not a pixel rotation: the file
# must keep the same coded extent and only differ in the display matrix the decoder reports.
$baseClip = Join-Path $resolvedFixtureRoot 'gate-1080p60-a.mp4'
$rotatedPath = Join-Path $resolvedFixtureRoot 'gate-1080p60-rot90-a.mp4'
Invoke-Ffmpeg -What 'gate-1080p60-rot90-a.mp4' -Arguments @(
    '-display_rotation', '90', '-i', $baseClip, '-c', 'copy', $rotatedPath
)
AssertFixture -Path $rotatedPath -Rate 60 -Width 1920 -Height 1080 -RequiredRotation '90'
$generated.Add($rotatedPath)
Write-Output 'generated gate-1080p60-rot90-a.mp4 (rotation metadata)'

if (-not $SkipDiffPair) {
    $diffGenerator = Join-Path $PSScriptRoot 'generate-performance-diff-fixture.ps1'
    & $diffGenerator -Ffmpeg $Ffmpeg -Ffprobe $Ffprobe -FixtureRoot $resolvedFixtureRoot
    $contractPath = Join-Path $resolvedFixtureRoot 'gate-1080p60-diff-b.contract.json'
    $script:checks++
    if (-not (Test-Path -LiteralPath $contractPath -PathType Leaf)) {
        throw "The diff-pair contract was not written: $contractPath"
    }
    $script:checks++
    $contract = Get-Content -LiteralPath $contractPath -Raw | ConvertFrom-Json
    if (-not $contract.sourceFileSha256 -or -not $contract.fixtureFileSha256) {
        throw 'The diff-pair contract is missing its file hashes.'
    }
    $script:manifest.Add([pscustomobject]@{
            file     = 'gate-1080p60-diff-b.mp4'
            bytes    = (Get-Item -LiteralPath (Join-Path $resolvedFixtureRoot 'gate-1080p60-diff-b.mp4')).Length
            sha256   = (Get-FileHash -LiteralPath (Join-Path $resolvedFixtureRoot 'gate-1080p60-diff-b.mp4') -Algorithm SHA256).Hash.ToLowerInvariant()
            frames   = ''
            rate     = '60/1'
            extent   = '1920x1080'
            rotation = ''
            seconds  = [Math]::Round(((Get-VideoProbe -Path (Join-Path $resolvedFixtureRoot 'gate-1080p60-diff-b.mp4')).Frames) / 60.0, 3)
        })
    Write-Output 'generated gate-1080p60-diff-b.mp4 with its hash contract'
}

# A generator that checked nothing would report success on an empty directory.
if ($script:checks -le 0) {
    throw 'The fixture generator performed no checks; refusing to report success.'
}
if (-not $SkipDiffPair -and $script:checks -le 7 * 3) {
    throw "The fixture generator performed only $script:checks checks; expected the base clips and the diff pair."
}

$manifestPath = Join-Path $resolvedFixtureRoot 'fixtures.manifest.json'
$document = [pscustomobject]@{
    generator     = 'tools/testing/generate-performance-fixtures.ps1'
    ffmpeg        = (& $Ffmpeg -hide_banner -version | Select-Object -First 1)
    durationSeconds = $DurationSeconds
    marginSeconds = $MarginSeconds
    crf = $Crf
    note          = 'Hashes describe this local FFmpeg build; regenerate on the runner that measures.'
    fixtures      = $script:manifest
}
$document | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifestPath -Encoding utf8
Write-Output "manifest: $manifestPath"
Write-Output "DVS_PERFORMANCE_FIXTURES_READY checks=$($script:checks) files=$($script:manifest.Count)"
