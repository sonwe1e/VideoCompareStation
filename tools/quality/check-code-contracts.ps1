#requires -Version 7.0
<#
.SYNOPSIS
Checks repository contracts and reports implementation choices that merit review.

.DESCRIPTION
Errors fail the check. Review hints identify patterns that need context to assess.
  1. Adapter header isolation (no FFmpeg/D3D11/DXGI/Win32 headers in core or public adapter APIs).
  2. Review thread ownership when thread types appear in multiple application files.
  3. Single metrics formula ID definition ("cpu-rgb-absolute-v1" only in ComparisonMetrics.h).
  4. Trace schema v1 cross-language max-kind sync (PlaybackTrace.h == PlaybackTraceGate.psm1).
  5. Review popup policies without an apparent Escape path.
  6. Suggest source, namespace, and QML test naming conventions.
  7. Transactional persistence writes (no raw std::ofstream / QFile WriteOnly in persistence_json).
  8. Four-way media extension consistency (MediaPaths, ExplorerCommandSupport, RegisterExplorerCommand, manifest).
  9. Third-party notices version sync (THIRD_PARTY_NOTICES.md == vcpkg.json overrides).
 10. Detect tabs in YAML indentation.
 11. Committed image/format fixture manifest SHA-256 and byte-size integrity (at most 50 KiB).

Run with -SelfTest to exercise accepted cases, review hints and failures.
#>
[CmdletBinding()]
param(
    [string] $RepositoryRoot,
    [switch] $SelfTest
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($RepositoryRoot)) {
    $RepositoryRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
}
if (-not (Test-Path -LiteralPath $RepositoryRoot -PathType Container)) {
    Write-Error "Repository root not found: $RepositoryRoot"
    exit 1
}

function Get-RelPath {
    param([string] $Root, [string] $FullPath)
    return $FullPath.Substring($Root.Length + 1).Replace('\', '/')
}

function Invoke-CodeContractChecks {
    param([string] $Root)

    $errors = [System.Collections.Generic.List[string]]::new()
    $hints = [System.Collections.Generic.List[string]]::new()
    $checksExecuted = 0

    # --- Check 1: Adapter header isolation ---
    $checksExecuted++
    $headerLeakPattern = '#\s*include\s*[<"](libav[^">]+|d3d11[^">]*\.h|dxgi[^">]*\.h|windows\.h)[">]'
    $isolatedRoots = @(
        'src/domain',
        'src/application',
        'src/presentation_contract',
        'src/ui_qml/include',
        'src/media_ffmpeg/include',
        'src/persistence_json/include'
    )
    $isolatedFilesScanned = 0
    foreach ($sub in $isolatedRoots) {
        $dir = Join-Path $Root $sub
        if (-not (Test-Path -LiteralPath $dir -PathType Container)) { continue }
        foreach ($file in Get-ChildItem -LiteralPath $dir -Recurse -File) {
            if ($file.Extension -notin @('.h', '.hpp', '.cpp')) { continue }
            $isolatedFilesScanned++
            $text = [System.IO.File]::ReadAllText($file.FullName)
            if ([regex]::IsMatch($text, $headerLeakPattern, [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)) {
                $errors.Add("Adapter/native header leak in $(Get-RelPath $Root $file.FullName)")
            }
        }
    }
    if ($isolatedFilesScanned -lt 1) {
        $errors.Add('Adapter header isolation scanned 0 files.')
    }

    # Thread references cannot establish whether two workers compete for the playback clock.
    $checksExecuted++
    $appDir = Join-Path $Root 'src/application'
    $threadFiles = [System.Collections.Generic.List[string]]::new()
    if (Test-Path -LiteralPath $appDir -PathType Container) {
        foreach ($file in Get-ChildItem -LiteralPath $appDir -Recurse -File) {
            if ($file.Extension -notin @('.h', '.hpp', '.cpp')) { continue }
            $text = [System.IO.File]::ReadAllText($file.FullName)
            if ($text -cmatch '\b(std::j?thread|QThread)\b(?!\s*::)') {
                $threadFiles.Add((Get-RelPath $Root $file.FullName))
            }
        }
    }
    if ($threadFiles.Count -gt 1) {
        $hints.Add("Review playback clock ownership, cancellation and shutdown across $($threadFiles -join ', ').")
    }

    # --- Check 3: Single metrics formula ID definition (ADR 0005) ---
    $checksExecuted++
    $metricsHeader = Join-Path $Root 'src/application/include/dvs/application/ComparisonMetrics.h'
    if (Test-Path -LiteralPath $metricsHeader -PathType Leaf) {
        $srcRoot = Join-Path $Root 'src'
        foreach ($file in Get-ChildItem -LiteralPath $srcRoot -Recurse -File) {
            if ($file.FullName -match '\\(third_party|onnxruntime)\\') { continue }
            if ($file.Extension -notin @('.h', '.cpp', '.qml', '.js')) { continue }
            if ($file.FullName -eq $metricsHeader) { continue }
            $text = [System.IO.File]::ReadAllText($file.FullName)
            if ([regex]::IsMatch($text, '"cpu-rgb-absolute-v1"')) {
                $errors.Add("Duplicate metrics formula literal in $(Get-RelPath $Root $file.FullName); reuse dvs::application::kRgbAbsoluteMetricId.")
            }
        }
    } else {
        $errors.Add('Missing ComparisonMetrics.h for formula ID check.')
    }

    # --- Check 4: Trace schema v1 cross-language max-kind sync ---
    $checksExecuted++
    $traceHeaderPath = Join-Path $Root 'src/application/include/dvs/application/PlaybackTrace.h'
    $traceGatePath = Join-Path $Root 'tools/testing/PlaybackTraceGate.psm1'
    if ((Test-Path -LiteralPath $traceHeaderPath) -and (Test-Path -LiteralPath $traceGatePath)) {
        $traceHeader = [System.IO.File]::ReadAllText($traceHeaderPath)
        $traceGate = [System.IO.File]::ReadAllText($traceGatePath)
        $maxEnumMatch = [regex]::Match($traceHeader, 'kSchemaV1MaxTraceEventKind\s*=\s*static_cast<std::uint8_t>\(TraceEventKind::([A-Za-z0-9_]+)\)')
        $gateMatch = [regex]::Match($traceGate, '\$script:SchemaV1MaxKind\s*=\s*(\d+)')
        if (-not $maxEnumMatch.Success -or -not $gateMatch.Success) {
            $errors.Add('Could not parse kSchemaV1MaxTraceEventKind or $script:SchemaV1MaxKind.')
        } else {
            $enumName = $maxEnumMatch.Groups[1].Value
            $enumValMatch = [regex]::Match($traceHeader, "\b$enumName\s*=\s*(\d+)\b")
            if (-not $enumValMatch.Success) {
                $errors.Add("Could not resolve numeric value of TraceEventKind::$enumName.")
            } elseif ([int]$enumValMatch.Groups[1].Value -ne [int]$gateMatch.Groups[1].Value) {
                $errors.Add("Trace schema max kind mismatch: PlaybackTrace.h=$enumName($($enumValMatch.Groups[1].Value)) vs PlaybackTraceGate.psm1=$($gateMatch.Groups[1].Value).")
            }
        }
    } else {
        $errors.Add('Missing PlaybackTrace.h or PlaybackTraceGate.psm1.')
    }

    # A focused child can handle Escape even when the popup disables automatic dismissal.
    $checksExecuted++
    $qmlDir = Join-Path $Root 'src/ui_qml/qml'
    if (Test-Path -LiteralPath $qmlDir -PathType Container) {
        foreach ($file in Get-ChildItem -LiteralPath $qmlDir -Recurse -File -Filter '*.qml') {
            $text = [System.IO.File]::ReadAllText($file.FullName)
            if ($text -cmatch '(?m)^\s*closePolicy\s*:(?![^\r\n]*\bCloseOnEscape\b)' -and
                $text -cnotmatch '(?m)^\s*Keys\.onEscapePressed\s*:') {
                $hints.Add("Check Escape handling with keyboard focus in $(Get-RelPath $Root $file.FullName).")
            }
        }
    }

    # --- Check 6: C++, QML, namespace, and QML test naming ---
    $checksExecuted++
    $srcNamingScanned = 0
    $srcPath = Join-Path $Root 'src'
    if (Test-Path -LiteralPath $srcPath -PathType Container) {
        foreach ($file in Get-ChildItem -LiteralPath $srcPath -Recurse -File) {
            if ($file.FullName -match '\\(third_party|onnxruntime)\\') { continue }
            if ($file.Extension -in @('.h', '.cpp', '.qml')) {
                $srcNamingScanned++
                if ($file.BaseName -cnotmatch '^[A-Z][A-Za-z0-9]*$') {
                    $hints.Add("Consider PascalCase for $(Get-RelPath $Root $file.FullName).")
                }
                if ($file.Extension -eq '.h' -and $file.FullName -match '[/\\]include[/\\]dvs[/\\]') {
                    $text = [System.IO.File]::ReadAllText($file.FullName)
                    if ($text -notmatch 'namespace\s+dvs(::|\s*\{)') {
                        $hints.Add("Review public namespace in $(Get-RelPath $Root $file.FullName).")
                    }
                }
            }
        }
    }
    if ($srcNamingScanned -lt 1) {
        $errors.Add('Source naming check scanned 0 files.')
    }
    $testsDir = Join-Path $Root 'tests'
    if (Test-Path -LiteralPath $testsDir -PathType Container) {
        foreach ($file in Get-ChildItem -LiteralPath $testsDir -Recurse -File -Filter '*.qml') {
            if ($file.Name -cnotmatch '^tst_[a-z0-9_]+\.qml$' -and
                [System.IO.File]::ReadAllText($file.FullName) -cmatch '\bTestCase\s*\{') {
                $hints.Add("Confirm QML test discovery for $(Get-RelPath $Root $file.FullName). The convention is tst_<snake_case>.qml.")
            }
        }
    }

    # --- Check 7: Transactional persistence writes ---
    $checksExecuted++
    $persistenceDir = Join-Path $Root 'src/persistence_json'
    $persistenceScanned = 0
    if (Test-Path -LiteralPath $persistenceDir -PathType Container) {
        foreach ($file in Get-ChildItem -LiteralPath $persistenceDir -Recurse -File) {
            if ($file.Extension -notin @('.h', '.cpp')) { continue }
            $persistenceScanned++
            $text = [System.IO.File]::ReadAllText($file.FullName)
            if ([regex]::IsMatch($text, '\b(std::ofstream|QIODevice::WriteOnly)\b')) {
                $errors.Add("Non-transactional direct write in $(Get-RelPath $Root $file.FullName); use AtomicFilePublisher.")
            }
        }
    }
    if ($persistenceScanned -lt 1) {
        $errors.Add('Transactional persistence check scanned 0 files.')
    }

    # --- Check 8: Four-way media extension consistency ---
    $checksExecuted++
    $mediaPathsFile = Join-Path $Root 'src/application/src/MediaPaths.cpp'
    $shellSupportFile = Join-Path $Root 'src/shell_windows/ExplorerCommandSupport.cpp'
    $registerScriptFile = Join-Path $Root 'tools/shell/RegisterExplorerCommand.ps1'
    $formatsManifestFile = Join-Path $Root 'tests/fixtures/images/formats/manifest.json'
    if ((Test-Path -LiteralPath $mediaPathsFile) -and (Test-Path -LiteralPath $shellSupportFile) -and
        (Test-Path -LiteralPath $registerScriptFile) -and (Test-Path -LiteralPath $formatsManifestFile)) {
        $extractCppArray = {
            param([string]$text, [string]$varName)
            $m = [regex]::Match($text, "(?s)$varName\s*\{(.*?)\}")
            if (-not $m.Success) { return @() }
            return @([regex]::Matches($m.Groups[1].Value, 'L"(\.[a-z0-9]+)"') | ForEach-Object { $_.Groups[1].Value } | Sort-Object)
        }
        $mediaText = [System.IO.File]::ReadAllText($mediaPathsFile)
        $shellText = [System.IO.File]::ReadAllText($shellSupportFile)
        $regText = [System.IO.File]::ReadAllText($registerScriptFile)
        $fmtJson = Get-Content -LiteralPath $formatsManifestFile -Raw | ConvertFrom-Json

        $mediaVid = & $extractCppArray $mediaText 'kVideoExtensions'
        $mediaImg = & $extractCppArray $mediaText 'kStillImageExtensions'
        $shellVid = & $extractCppArray $shellText 'kSupportedVideoExtensions'
        $shellImg = & $extractCppArray $shellText 'kSupportedImageExtensions'
        $regMatch = [regex]::Match($regText, '(?s)\$Extensions\s*=\s*@\((.*?)\)')
        $regAll = if ($regMatch.Success) {
            @([regex]::Matches($regMatch.Groups[1].Value, "'(\.[a-z0-9]+)'") | ForEach-Object { $_.Groups[1].Value } | Sort-Object)
        } else { @() }
        $manifestVid = @($fmtJson.extensionContract.videoExtensions | Sort-Object)
        $manifestImg = @($fmtJson.extensionContract.stillImageExtensions | Sort-Object)
        $mediaAll = @(@($mediaVid) + @($mediaImg) | Sort-Object)

        if (($mediaVid -join ',') -cne ($shellVid -join ',')) {
            $errors.Add("Video extension drift: MediaPaths=[$($mediaVid -join ',')] vs ExplorerCommandSupport=[$($shellVid -join ',')]")
        }
        if (($mediaImg -join ',') -cne ($shellImg -join ',')) {
            $errors.Add("Image extension drift: MediaPaths=[$($mediaImg -join ',')] vs ExplorerCommandSupport=[$($shellImg -join ',')]")
        }
        if (($mediaVid -join ',') -cne ($manifestVid -join ',') -or ($mediaImg -join ',') -cne ($manifestImg -join ',')) {
            $errors.Add('Extension contract drift between MediaPaths.cpp and tests/fixtures/images/formats/manifest.json.')
        }
        if (($mediaAll -join ',') -cne ($regAll -join ',')) {
            $errors.Add("Extension drift in RegisterExplorerCommand.ps1: [$($regAll -join ',')] vs MediaPaths [$($mediaAll -join ',')]")
        }
    } else {
        $errors.Add('Missing one of the four media-extension source files.')
    }

    # --- Check 9: THIRD_PARTY_NOTICES.md version sync with vcpkg.json ---
    $checksExecuted++
    $noticesPath = Join-Path $Root 'licenses/THIRD_PARTY_NOTICES.md'
    $vcpkgPath = Join-Path $Root 'vcpkg.json'
    if ((Test-Path -LiteralPath $noticesPath) -and (Test-Path -LiteralPath $vcpkgPath)) {
        $notices = [System.IO.File]::ReadAllText($noticesPath)
        $vcpkg = Get-Content -LiteralPath $vcpkgPath -Raw | ConvertFrom-Json
        $ffmpegVer = ($vcpkg.overrides | Where-Object { $_.name -ceq 'ffmpeg' } | Select-Object -First 1).version
        $qtVer = ($vcpkg.overrides | Where-Object { $_.name -ceq 'qtbase' } | Select-Object -First 1).version
        if (-not $ffmpegVer -or -not $qtVer) {
            $errors.Add('Could not read ffmpeg/qtbase versions from vcpkg.json overrides.')
        } else {
            if ($notices.IndexOf("FFmpeg $ffmpegVer", [System.StringComparison]::Ordinal) -lt 0) {
                $errors.Add("licenses/THIRD_PARTY_NOTICES.md does not match vcpkg.json FFmpeg $ffmpegVer.")
            }
            if ($notices.IndexOf("Qt $qtVer", [System.StringComparison]::Ordinal) -lt 0) {
                $errors.Add("licenses/THIRD_PARTY_NOTICES.md does not match vcpkg.json Qt $qtVer.")
            }
        }
    } else {
        $errors.Add('Missing THIRD_PARTY_NOTICES.md or vcpkg.json.')
    }

    # JSON allows tab whitespace. YAML indentation forbids it, but quoted values may use it.
    $checksExecuted++
    $ghDir = Join-Path $Root '.github'
    $yaml = @(Get-ChildItem -LiteralPath $ghDir -Recurse -File -Include '*.yml', '*.yaml')
    if ($yaml.Count -eq 0) { $errors.Add('No workflow or action YAML found.') }
    foreach ($file in $yaml) {
        if ([System.IO.File]::ReadAllText($file.FullName) -match '(?m)^ *\t') {
            $errors.Add("Tab in YAML indentation in $(Get-RelPath $Root $file.FullName).")
        }
    }

    # --- Check 11: Committed fixture manifest SHA-256 & size integrity ---
    $checksExecuted++
    $fixtureManifests = @(
        'tests/fixtures/images/color/manifest.json',
        'tests/fixtures/images/formats/manifest.json'
    )
    $fixturesVerified = 0
    foreach ($relManifest in $fixtureManifests) {
        $manifestFile = Join-Path $Root $relManifest
        if (-not (Test-Path -LiteralPath $manifestFile -PathType Leaf)) {
            $errors.Add("Missing fixture manifest: $relManifest")
            continue
        }
        $manifest = Get-Content -LiteralPath $manifestFile -Raw | ConvertFrom-Json
        foreach ($entry in $manifest.fixtures) {
            $fixtureFile = Join-Path $Root $entry.path
            if (-not (Test-Path -LiteralPath $fixtureFile -PathType Leaf)) {
                $errors.Add("Missing fixture referenced by ${relManifest}: $($entry.path)")
                continue
            }
            $info = Get-Item -LiteralPath $fixtureFile
            if ($info.Length -ne [long]$entry.bytes) {
                $errors.Add("Fixture byte count drift for $($entry.path): disk=$($info.Length) manifest=$($entry.bytes)")
            }
            if ($info.Length -gt 50KB) {
                $errors.Add("Fixture exceeds 50 KiB cap: $($entry.path) ($($info.Length) bytes)")
            }
            $hash = (Get-FileHash -LiteralPath $fixtureFile -Algorithm SHA256).Hash.ToLowerInvariant()
            if ($hash -cne $entry.sha256.ToLowerInvariant()) {
                $errors.Add("Fixture SHA-256 mismatch for $($entry.path): disk=$hash manifest=$($entry.sha256)")
            }
            $fixturesVerified++
        }
    }
    if ($fixturesVerified -lt 1) {
        $errors.Add('Fixture manifest integrity check verified 0 fixtures.')
    }

    if ($checksExecuted -ne 11) {
        throw "Expected 11 code-contract check groups, executed $checksExecuted."
    }

    return [PSCustomObject]@{
        ChecksExecuted = $checksExecuted
        FixturesVerified = $fixturesVerified
        Errors = $errors
        Hints = $hints
    }
}

$live = Invoke-CodeContractChecks -Root $RepositoryRoot
foreach ($hint in $live.Hints) { Write-Warning $hint }
if ($live.Errors.Count -gt 0) {
    foreach ($message in $live.Errors) {
        Write-Error $message -ErrorAction Continue
    }
    exit 1
}

$casesPassed = 0
if ($SelfTest) {
    $tempBase = Join-Path ([System.IO.Path]::GetTempPath()) ("dvs-code-contracts-" + [guid]::NewGuid().ToString('N'))
    try {
        function New-SyntheticRepo {
            param([string]$Dir, [int]$SampleBytes)
            $write = {
                param([string]$Rel, [string]$Body)
                $full = [System.IO.Path]::Combine($Dir, $Rel)
                [void][System.IO.Directory]::CreateDirectory([System.IO.Path]::GetDirectoryName($full))
                [System.IO.File]::WriteAllText($full, $Body)
            }
            & $write 'src/domain/include/dvs/domain/GoodType.h' "namespace dvs::domain { struct GoodType {}; }`n"
            & $write 'src/application/include/dvs/application/ComparisonMetrics.h' "namespace dvs::application { inline constexpr auto kId = `"cpu-rgb-absolute-v1`"; }`n"
            & $write 'src/application/include/dvs/application/PlaybackTrace.h' "namespace dvs::application { enum class TraceEventKind { SourceDecodeCompleted = 24 }; inline constexpr std::uint8_t kSchemaV1MaxTraceEventKind = static_cast<std::uint8_t>(TraceEventKind::SourceDecodeCompleted); }`n"
            & $write 'src/application/src/PlaybackWorker.cpp' "std::thread worker_;`n"
            & $write 'src/application/src/Capacity.cpp' 'auto capacity = std::thread::hardware_concurrency();'
            & $write 'src/application/src/MediaPaths.cpp' "constexpr std::array kStillImageExtensions{ L`".png`" }; constexpr std::array kVideoExtensions{ L`".mp4`" };`n"
            & $write 'src/shell_windows/ExplorerCommandSupport.cpp' "constexpr std::array kSupportedVideoExtensions{ L`".mp4`" }; constexpr std::array kSupportedImageExtensions{ L`".png`" };`n"
            & $write 'src/persistence_json/src/SettingsStore.cpp' "namespace dvs::persistence {}`n"
            & $write 'src/ui_qml/qml/GoodDialog.qml' "Popup {`n    closePolicy: Popup.CloseOnEscape`n}`n"
            & $write 'src/ui_qml/qml/CustomDialog.qml' "Popup {`n    closePolicy: Popup.NoAutoClose`n    Keys.onEscapePressed: close()`n}"
            & $write 'tests/component/ui/qml/tst_good.qml' 'TestCase {}'
            & $write 'tests/component/ui/qml/Helper.qml' 'Item {}'
            & $write 'tools/testing/PlaybackTraceGate.psm1' "`$script:SchemaV1MaxKind = 24`n"
            & $write 'tools/shell/RegisterExplorerCommand.ps1' "param([string[]] `$Extensions = @('.mp4', '.png'))`n"
            & $write 'licenses/THIRD_PARTY_NOTICES.md' "FFmpeg 8.1.2 and Qt 6.11.1`n"
            & $write 'vcpkg.json' "{`"overrides`":[{`"name`":`"ffmpeg`",`"version`":`"8.1.2`"},{`"name`":`"qtbase`",`"version`":`"6.11.1`"}]}`n"
            & $write '.github/workflows/ci.yml' "name: 'ci`tcheck'`n"
            # The generators and verifier both accept exactly 50 KiB.
            & $write 'tests/fixtures/images/color/sample.png' ('x' * $SampleBytes)
            $sampleHash = (Get-FileHash -LiteralPath (Join-Path $Dir 'tests/fixtures/images/color/sample.png') -Algorithm SHA256).Hash.ToLowerInvariant()
            & $write 'tests/fixtures/images/color/manifest.json' "{`"fixtures`":[{`"path`":`"tests/fixtures/images/color/sample.png`",`"bytes`":$SampleBytes,`"sha256`":`"$sampleHash`"}]}`n"
            & $write 'tests/fixtures/images/formats/manifest.json' "{`"extensionContract`":{`"videoExtensions`":[`".mp4`"],`"stillImageExtensions`":[`".png`"]},`"fixtures`":[{`"path`":`"tests/fixtures/images/color/sample.png`",`"bytes`":$SampleBytes,`"sha256`":`"$sampleHash`"}]}`n"
        }

        # Each case must report only its intended diagnostic. A different error is a failure.
        $cases = @(
            @{ name = 'valid-baseline' }
            @{ name = 'adapter-header-leak'; error = 'Adapter/native header leak'
               path = 'src/domain/include/dvs/domain/GoodType.h'; body = "#include <d3d11.h>`nnamespace dvs::domain {}" }
            @{ name = 'other-worker'; hint = 'Review playback clock ownership'
               path = 'src/application/src/Analysis.cpp'; body = 'std::jthread worker;' }
            @{ name = 'duplicate-formula-id'; error = 'Duplicate metrics formula literal'
               path = 'src/ui_qml/qml/GoodDialog.qml'; body = 'Popup { property string x: "cpu-rgb-absolute-v1" }' }
            @{ name = 'trace-max-kind-drift'; error = 'Trace schema max kind mismatch'
               path = 'tools/testing/PlaybackTraceGate.psm1'; body = '$script:SchemaV1MaxKind = 25' }
            @{ name = 'popup-missing-escape'; hint = 'Check Escape handling'
               path = 'src/ui_qml/qml/GoodDialog.qml'; body = "Popup {`n    closePolicy: Popup.NoAutoClose`n}" }
            @{ name = 'qml-test-name'; hint = 'Confirm QML test discovery'
               path = 'tests/component/ui/qml/Alternate.qml'; body = 'TestCase {}' }
            @{ name = 'source-name'; hint = 'Consider PascalCase'
               path = 'src/application/src/codec_bridge.cpp'; body = 'namespace dvs::application {}' }
            @{ name = 'namespace'; hint = 'Review public namespace'
               path = 'src/domain/include/dvs/domain/GoodType.h'; body = 'struct GoodType {};' }
            @{ name = 'raw-persistence-write'; error = 'Non-transactional direct write'
               path = 'src/persistence_json/src/SettingsStore.cpp'; body = 'std::ofstream out;' }
            @{ name = 'extension-drift'; error = 'Extension drift in RegisterExplorerCommand'
               path = 'tools/shell/RegisterExplorerCommand.ps1'; body = "param([string[]] `$Extensions = @('.mp4'))" }
            @{ name = 'third-party-notice-drift'; error = 'licenses/THIRD_PARTY_NOTICES.md does not match'
               path = 'licenses/THIRD_PARTY_NOTICES.md'; body = 'FFmpeg 7.0.0 and Qt 6.11.1' }
            @{ name = 'yaml-tab-indent'; error = 'Tab in YAML indentation'
               path = '.github/workflows/ci.yml'; body = "`tname: ci" }
            @{ name = 'fixture-tampered'; error = 'Fixture SHA-256 mismatch'
               path = 'tests/fixtures/images/color/sample.png'; body = 'y' * 50KB }
            @{ name = 'fixture-oversize'; error = 'Fixture exceeds 50 KiB cap'; bytes = 50KB + 1 }
        )

        foreach ($case in $cases) {
            $dir = Join-Path $tempBase $case.name
            New-SyntheticRepo -Dir $dir -SampleBytes ($case['bytes'] ?? 50KB)
            if ($case['path']) {
                [System.IO.File]::WriteAllText((Join-Path $dir $case.path), $case.body)
            }
            $result = Invoke-CodeContractChecks -Root $dir
            foreach ($kind in 'Error', 'Hint') {
                $expected = $case[$kind]
                $messages = $result."${kind}s"
                if (($messages.Count -gt 0) -ne [bool]$expected -or ($messages -notlike "$expected*")) {
                    throw "$($case.name) expected $kind '$expected', got [$($messages -join ' | ')]"
                }
            }
            $casesPassed++
        }
        if ($casesPassed -ne $cases.Count -or $casesPassed -eq 0) {
            throw "Incomplete contract self-test ($casesPassed of $($cases.Count))."
        }
    } finally {
        if (Test-Path -LiteralPath $tempBase) {
            Remove-Item -LiteralPath $tempBase -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}

Write-Host ("Code contract checks passed ($($live.ChecksExecuted) checks, $($live.FixturesVerified) fixtures verified" +
    $(if ($SelfTest) { ", $casesPassed contract cases" } else { '' }) + ').')
