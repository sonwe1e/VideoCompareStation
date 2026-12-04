#requires -Version 7.0
<#
.SYNOPSIS
Enforces repository architecture, naming, sync, and integrity contracts directly on code and data.

.DESCRIPTION
Replaces prose-only rules from AGENTS.md and engineering docs with executable static checks:
  1. Adapter header isolation (no FFmpeg/D3D11/DXGI/Win32 headers in core or public adapter APIs).
  2. Single coordinator loop (no extra threads in src/application/ outside PlaybackCoordinator.cpp).
  3. Single metrics formula ID definition ("cpu-rgb-absolute-v1" only in ComparisonMetrics.h).
  4. Trace schema v1 cross-language max-kind sync (PlaybackTrace.h == PlaybackTraceGate.psm1).
  5. QML Popup CloseOnEscape contract (explicit allowlist for IssueNoteDialog.qml only).
  6. C++, QML, namespace, and QML test naming conventions.
  7. Transactional persistence writes (no raw std::ofstream / QFile WriteOnly in persistence_json).
  8. Four-way media extension consistency (MediaPaths, ExplorerCommandSupport, RegisterExplorerCommand, manifest).
  9. Third-party notices version sync (THIRD_PARTY_NOTICES.md == vcpkg.json overrides).
 10. JSON/YAML tab-free indentation hygiene.
 11. Committed image/format fixture manifest SHA-256 and byte-size integrity (<50 KiB).

Run with -SelfTest to also exercise counterexamples proving every rule catches violations.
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

    # --- Check 2: Single coordinator loop (ADR 0002) ---
    $checksExecuted++
    $appDir = Join-Path $Root 'src/application'
    $appFilesScanned = 0
    if (Test-Path -LiteralPath $appDir -PathType Container) {
        foreach ($file in Get-ChildItem -LiteralPath $appDir -Recurse -File) {
            if ($file.Extension -notin @('.h', '.cpp')) { continue }
            $appFilesScanned++
            if ($file.Name -ceq 'PlaybackCoordinator.cpp') { continue }
            $text = [System.IO.File]::ReadAllText($file.FullName)
            if ([regex]::IsMatch($text, '\b(std::j?thread|QThread)\b')) {
                $errors.Add("Unexpected thread type outside PlaybackCoordinator.cpp in $(Get-RelPath $Root $file.FullName)")
            }
        }
    }
    if ($appFilesScanned -lt 1) {
        $errors.Add('Single coordinator check scanned 0 files in src/application.')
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

    # --- Check 5: QML Popup CloseOnEscape contract ---
    $checksExecuted++
    $qmlDir = Join-Path $Root 'src/ui_qml/qml'
    $closePolicyChecked = 0
    $closePolicyAllowlist = @('IssueNoteDialog.qml')
    if (Test-Path -LiteralPath $qmlDir -PathType Container) {
        foreach ($file in Get-ChildItem -LiteralPath $qmlDir -Recurse -File -Filter '*.qml') {
            $lines = [System.IO.File]::ReadAllLines($file.FullName)
            for ($i = 0; $i -lt $lines.Length; $i++) {
                if ($lines[$i] -match '^\s*closePolicy\s*:\s*(.+)$') {
                    $closePolicyChecked++
                    $value = $Matches[1]
                    if ($closePolicyAllowlist -ccontains $file.Name) {
                        if ($value -notmatch 'NoAutoClose') {
                            $errors.Add("Allowlisted popup $($file.Name) no longer uses NoAutoClose; remove from allowlist.")
                        }
                    } elseif ($value -notmatch 'CloseOnEscape') {
                        $errors.Add("Popup in $(Get-RelPath $Root $file.FullName):$($i + 1) omits CloseOnEscape: $value")
                    }
                }
            }
        }
    }
    if ($closePolicyChecked -lt 1) {
        $errors.Add('Popup closePolicy check inspected 0 declarations.')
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
                    $errors.Add("Non-PascalCase source file: $(Get-RelPath $Root $file.FullName)")
                }
                if ($file.Extension -eq '.h' -and $file.FullName -match '\\include\\dvs\\') {
                    $text = [System.IO.File]::ReadAllText($file.FullName)
                    if ($text -notmatch 'namespace\s+dvs(::|\s*\{)') {
                        $errors.Add("Public header missing namespace dvs: $(Get-RelPath $Root $file.FullName)")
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
            if ($file.Name -cnotmatch '^tst_[a-z0-9_]+\.qml$') {
                $errors.Add("QML test must be named tst_<snake_case>.qml: $(Get-RelPath $Root $file.FullName)")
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

    # --- Check 10: JSON/YAML tab-free indentation hygiene ---
    $checksExecuted++
    $structuredFiles = [System.Collections.Generic.List[string]]::new()
    foreach ($fixed in @('vcpkg.json', 'CMakePresets.json')) {
        $p = Join-Path $Root $fixed
        if (Test-Path -LiteralPath $p) { $structuredFiles.Add($p) }
    }
    $ghDir = Join-Path $Root '.github'
    if (Test-Path -LiteralPath $ghDir -PathType Container) {
        foreach ($f in Get-ChildItem -LiteralPath $ghDir -Recurse -File | Where-Object { $_.Extension -in @('.yml', '.yaml') }) {
            $structuredFiles.Add($f.FullName)
        }
    }
    if ($structuredFiles.Count -lt 1) {
        $errors.Add('Structured JSON/YAML hygiene scanned 0 files.')
    }
    foreach ($sf in $structuredFiles) {
        $text = [System.IO.File]::ReadAllText($sf)
        if ($text.Contains("`t")) {
            $errors.Add("Tab character found in $(Get-RelPath $Root $sf); JSON/YAML must use 2-space indentation.")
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
            if ($info.Length -ge 51200) {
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
    }
}

$live = Invoke-CodeContractChecks -Root $RepositoryRoot
if ($live.Errors.Count -gt 0) {
    foreach ($message in $live.Errors) {
        Write-Error $message -ErrorAction Continue
    }
    exit 1
}

$counterexamplesPassed = 0
if ($SelfTest) {
    $tempBase = Join-Path ([System.IO.Path]::GetTempPath()) ("dvs-code-contracts-" + [guid]::NewGuid().ToString('N'))
    try {
        function New-SyntheticRepo {
            param([string]$Dir)
            New-Item -ItemType Directory -Force -Path $Dir | Out-Null
            $write = {
                param([string]$Rel, [string]$Body)
                $full = Join-Path $Dir $Rel
                New-Item -ItemType Directory -Force -Path (Split-Path $full -Parent) | Out-Null
                [System.IO.File]::WriteAllText($full, $Body, [System.Text.UTF8Encoding]::new($false))
            }
            & $write 'src/domain/include/dvs/domain/GoodType.h' "namespace dvs::domain { struct GoodType {}; }`n"
            & $write 'src/application/include/dvs/application/ComparisonMetrics.h' "namespace dvs::application { inline constexpr auto kId = `"cpu-rgb-absolute-v1`"; }`n"
            & $write 'src/application/include/dvs/application/PlaybackTrace.h' "namespace dvs::application { enum class TraceEventKind { SourceDecodeCompleted = 24 }; inline constexpr std::uint8_t kSchemaV1MaxTraceEventKind = static_cast<std::uint8_t>(TraceEventKind::SourceDecodeCompleted); }`n"
            & $write 'src/application/src/PlaybackCoordinator.cpp' "std::thread worker_;`n"
            & $write 'src/application/src/MediaPaths.cpp' "constexpr std::array kStillImageExtensions{ L`".png`" }; constexpr std::array kVideoExtensions{ L`".mp4`" };`n"
            & $write 'src/shell_windows/ExplorerCommandSupport.cpp' "constexpr std::array kSupportedVideoExtensions{ L`".mp4`" }; constexpr std::array kSupportedImageExtensions{ L`".png`" };`n"
            & $write 'src/persistence_json/src/SettingsStore.cpp' "namespace dvs::persistence {}`n"
            & $write 'src/ui_qml/qml/GoodDialog.qml' "Popup {`n    closePolicy: Popup.CloseOnEscape`n}`n"
            & $write 'tests/component/ui/qml/tst_good.qml' "Item {}`n"
            & $write 'tools/testing/PlaybackTraceGate.psm1' "`$script:SchemaV1MaxKind = 24`n"
            & $write 'tools/shell/RegisterExplorerCommand.ps1' "param([string[]] `$Extensions = @('.mp4', '.png'))`n"
            & $write 'licenses/THIRD_PARTY_NOTICES.md' "FFmpeg 8.1.2 and Qt 6.11.1`n"
            & $write 'vcpkg.json' "{`"overrides`":[{`"name`":`"ffmpeg`",`"version`":`"8.1.2`"},{`"name`":`"qtbase`",`"version`":`"6.11.1`"}]}`n"
            & $write '.github/workflows/ci.yml' "name: ci`n"
            & $write 'tests/fixtures/images/color/sample.png' 'abc'
            $sampleHash = (Get-FileHash -LiteralPath (Join-Path $Dir 'tests/fixtures/images/color/sample.png') -Algorithm SHA256).Hash.ToLowerInvariant()
            & $write 'tests/fixtures/images/color/manifest.json' "{`"fixtures`":[{`"path`":`"tests/fixtures/images/color/sample.png`",`"bytes`":3,`"sha256`":`"$sampleHash`"}]}`n"
            & $write 'tests/fixtures/images/formats/manifest.json' "{`"extensionContract`":{`"videoExtensions`":[`".mp4`"],`"stillImageExtensions`":[`".png`"]},`"fixtures`":[{`"path`":`"tests/fixtures/images/color/sample.png`",`"bytes`":3,`"sha256`":`"$sampleHash`"}]}`n"
        }

        $baselineDir = Join-Path $tempBase 'baseline'
        New-SyntheticRepo -Dir $baselineDir
        $baseResult = Invoke-CodeContractChecks -Root $baselineDir
        if ($baseResult.Errors.Count -ne 0) {
            throw "Synthetic baseline failed unexpectedly: $($baseResult.Errors -join '; ')"
        }

        $mutations = @(
            @{ name = 'adapter-header-leak'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'src/domain/include/dvs/domain/GoodType.h'), "#include <d3d11.h>`nnamespace dvs::domain {}`n") } },
            @{ name = 'extra-app-thread'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'src/application/src/Rogue.cpp'), "std::thread t;`n") } },
            @{ name = 'duplicate-formula-id'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'src/ui_qml/qml/GoodDialog.qml'), "Popup {`n    closePolicy: Popup.CloseOnEscape`n    property string x: `"cpu-rgb-absolute-v1`"`n}`n") } },
            @{ name = 'trace-max-kind-drift'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'tools/testing/PlaybackTraceGate.psm1'), "`$script:SchemaV1MaxKind = 25`n") } },
            @{ name = 'popup-missing-escape'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'src/ui_qml/qml/GoodDialog.qml'), "Popup {`n    closePolicy: Popup.NoAutoClose`n}`n") } },
            @{ name = 'bad-qml-test-name'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'tests/component/ui/qml/BadName.qml'), "Item {}`n") } },
            @{ name = 'raw-persistence-write'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'src/persistence_json/src/SettingsStore.cpp'), "std::ofstream out;`n") } },
            @{ name = 'extension-drift'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'tools/shell/RegisterExplorerCommand.ps1'), "param([string[]] `$Extensions = @('.mp4'))`n") } },
            @{ name = 'third-party-notice-drift'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'licenses/THIRD_PARTY_NOTICES.md'), "FFmpeg 7.0.0 and Qt 6.11.1`n") } },
            @{ name = 'yaml-tab-indent'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d '.github/workflows/ci.yml'), "`tname: ci`n") } },
            @{ name = 'fixture-tampered'; apply = { param($d) [System.IO.File]::WriteAllText((Join-Path $d 'tests/fixtures/images/color/sample.png'), 'xyz') } }
        )

        foreach ($m in $mutations) {
            $mutDir = Join-Path $tempBase $m.name
            New-SyntheticRepo -Dir $mutDir
            & $m.apply $mutDir
            $res = Invoke-CodeContractChecks -Root $mutDir
            if ($res.Errors.Count -eq 0) {
                throw "Counterexample '$($m.name)' was silently accepted."
            }
            $counterexamplesPassed++
        }
        if ($counterexamplesPassed -ne 11) {
            throw "Expected 11 counterexamples, ran $counterexamplesPassed."
        }
    } finally {
        if (Test-Path -LiteralPath $tempBase) {
            Remove-Item -LiteralPath $tempBase -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}

Write-Host ("Code contract checks passed ($($live.ChecksExecuted) checks, $($live.FixturesVerified) fixtures verified" +
    $(if ($SelfTest) { ", $counterexamplesPassed counterexamples" } else { '' }) + ').')
