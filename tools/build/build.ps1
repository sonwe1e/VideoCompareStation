#requires -Version 7.0
# Unified entry point; can be invoked from any directory. Output streams in real time.
#   pwsh tools/build/build.ps1 -Preset dev -Doctor
#   pwsh tools/build/build.ps1 -Preset dev -Fresh -Test
#   pwsh tools/build/build.ps1 -Preset dev -Target format-check
#   pwsh tools/build/build.ps1 -Preset dev -Target lint
#   pwsh tools/build/build.ps1 -Preset dev -Test -TestRegex 'ui.ImageReviewControllerTests'
#   pwsh tools/build/build.ps1 -Preset dev -Test -TestRegex 'ui.ImageWorkspaceManual' -TestFunction 'ImageWorkspaceManual::test_arrow_keys_pan_a_magnified_picture_and_report_the_edge'
#   pwsh tools/build/build.ps1 -Preset dev -Test -TestJobs 2
#   pwsh tools/build/build.ps1 -Preset dev -Test -TestGroup Sidebar -TestJobs 2
[CmdletBinding()]
param(
    [string]$Preset = 'dev',
    [switch]$Configure,
    [switch]$Fresh,
    [switch]$Doctor,
    [switch]$UseInstalledDependencies,
    [string[]]$Target = @(),
    [switch]$Test,
    [string]$TestRegex = '',
    # Bounded wait for the build locks instead of failing fast when another build is
    # running; 0 (the default) keeps the historical immediate refusal.
    [ValidateRange(0, 3600)]
    [int]$LockWaitSeconds = 0,
    # Named development routes use one representative UI style/DPI by default.
    # An unfiltered -Test still runs the complete preset, including the UI matrix.
    [ValidateSet('Core', 'Media', 'Images', 'Playback', 'Sidebar', 'Ui', 'Build', 'Shell')]
    [string]$TestGroup = '',
    [switch]$FullMatrix,
    # -1 (the default) is "auto": a SELECTOR run (-TestRegex or -TestGroup) gets
    # min(2, bounded CPUs) jobs, because the affected-suite loop is where the wall time
    # goes; an unfiltered -Test keeps the preset's CTEST_PARALLEL_LEVEL (CI stays at 1
    # for low CPU impact). 0 forces the preset value, N forces N. CTest still runs
    # real-window RUN_SERIAL suites alone; independent unit and component tests can
    # overlap under this local override.
    [ValidateRange(-1, 64)]
    [int]$TestJobs = -1,
    # One named function inside the selected QML suite instead of the whole suite, so a
    # 20-second suite does not have to run for a 0.5-second check. The value is the test
    # host's own selector ('TestSuite::test_function', no parentheses). The suite is still
    # chosen with -TestRegex/-TestGroup: command line, working directory and environment
    # come from CTest metadata, never from a table that could drift.
    [string]$TestFunction = '',
    [switch]$TestOnly,
    [string]$VcpkgRoot = '',
    [string]$VcvarsAll = '',
    [string]$CMakeExecutable = '',
    [string]$NinjaExecutable = '',
    # Extra `-D` definitions for the configure step, e.g. -Define 'DVS_UI_TESTS_PARALLEL=ON'.
    # This exists so a cache option can be measured without hand-running cmake and losing the
    # wrapper's process bound and vcvars setup.
    [string[]]$Define = @(),
    # A single release build also serves the hardware, performance, package and soak test presets.
    [string]$TestPreset = $Preset
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$PSNativeCommandUseErrorActionPreference = $false
$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$presets = Get-Content -LiteralPath (Join-Path $repoRoot 'CMakePresets.json') -Raw |
    ConvertFrom-Json
$configurePreset = $presets.configurePresets | Where-Object name -CEQ $Preset
if (-not $configurePreset -or
    ($configurePreset.PSObject.Properties['hidden'] -and $configurePreset.hidden) -or
    -not ($presets.buildPresets | Where-Object name -CEQ $Preset)) {
    throw "Unknown build preset '$Preset'. Use a non-hidden preset from CMakePresets.json."
}
if ($TestGroup -and $TestRegex) {
    throw 'Use either -TestGroup or -TestRegex, not both.'
}
if ($PSBoundParameters.ContainsKey('TestPreset')) {
    if (-not ($Test -or $TestOnly)) {
        throw '-TestPreset requires -Test or -TestOnly.'
    }
    $selected = $presets.testPresets | Where-Object name -CEQ $TestPreset
    if (-not $selected -or $selected.configurePreset -cne $Preset) {
        throw "Test preset '$TestPreset' must use build directory '$Preset'."
    }
}
if (($TestGroup -or $FullMatrix -or $PSBoundParameters.ContainsKey('TestJobs')) -and -not ($Test -or $TestOnly)) {
    throw 'Test selection and parallelism options require -Test or -TestOnly.'
}
if ($FullMatrix -and -not $TestGroup) {
    throw '-FullMatrix is only needed with -TestGroup; other test runs already keep the matrix.'
}
if ($TestFunction) {
    if (-not ($Test -or $TestOnly)) {
        throw '-TestFunction requires -Test or -TestOnly.'
    }
    if (-not $TestRegex -and -not $TestGroup) {
        throw '-TestFunction needs -TestRegex or -TestGroup to select the QML suite it runs in.'
    }
    if ($TestFunction -notmatch '^[A-Za-z_][A-Za-z0-9_]*::[A-Za-z_][A-Za-z0-9_]*$') {
        throw "-TestFunction must be 'TestSuite::test_function' without trailing parentheses: $TestFunction"
    }
    if ($PSBoundParameters.ContainsKey('TestJobs')) {
        throw '-TestFunction runs one function and does not accept -TestJobs.'
    }
}
$testGroups = @{
    Core = '^(domain|application|presentation)[.]'
    Media = '^(media|platform)[.]'
    Images = '^(media[.]StillImageDecoderTests[.]|ui[.](Image|MainQmlContractTests[.](Image|FolderSidebar)))'
    Playback = '^(application[.]|media[.](SoftwareDecoderTests|SourceDecodeActorTests|MultiSourceFrameProviderTests)[.]|ui[.](Jog|ReviewControllerTests[.]|PreviewThumbnailControllerTests[.]|player_osc$|timeline_tracks$|timeline_thumbnail_cache$|ReviewActions$|MainQmlContractTests[.](Transport|Startup|.*(Scrub|Jog|Range|Playback))))'
    Sidebar = '^ui[.](VideoFolderModelTests[.]|video_file_sidebar[.]|ReviewControllerTests[.].*(History|Recent|Folder|Browser)|MainQmlContractTests[.].*(Sidebar|Recent|History|VideoFolder|NonBrowser|AutoBrowse))'
    Ui = '^ui[.]'
    Build = '^(quality|package)[.]'
    Shell = '^(shell_windows|app)[.]'
    Persistence = '^persistence_json[.]'
    Hardware = '^(hardware|performance|metrics-performance)[.]'
}
if ($TestGroup) { $TestRegex = $testGroups[$TestGroup] }
if ($TestOnly -and (-not $TestRegex -or $Fresh -or $Configure -or $UseInstalledDependencies -or $Target.Count -gt 0)) {
    throw '-TestOnly requires -TestRegex or -TestGroup and cannot combine with configure/build options.'
}

$binaryDir = Join-Path $repoRoot "out/build/$Preset"
$cacheFile = Join-Path $binaryDir 'CMakeCache.txt'
$originalEnvironment = [Environment]::GetEnvironmentVariables('Process')
. (Join-Path $PSScriptRoot 'resource-policy.ps1')
$resourceState = $null
try {
$resourceState = Enter-BuildResourcePolicy
# A purely inheriting preset (for example dev2) defines no cacheVariables of its own, so
# the raw JSON read must tolerate the property's absence instead of throwing under
# StrictMode. Inheritance itself is resolved by CMake, not by this script.
$presetCacheVariables = if ($configurePreset.PSObject.Properties['cacheVariables']) {
    $configurePreset.cacheVariables
} else {
    $null
}
$qualityTools = -not ($presetCacheVariables -and
    $presetCacheVariables.PSObject.Properties['DVS_ENABLE_QUALITY_TOOLS'] -and
    $presetCacheVariables.DVS_ENABLE_QUALITY_TOOLS -eq $false)
. (Join-Path $PSScriptRoot 'env.ps1') -VcpkgRoot $VcpkgRoot -VcvarsAll $VcvarsAll -CMakeExecutable $CMakeExecutable -NinjaExecutable $NinjaExecutable -BuildDirectory $binaryDir -QualityTools:$qualityTools

# The compiler cache daemon adopts its environment at first start, so pin the cache to the
# checkout (bounded, no roaming profile) before any compile can launch it.
if ($env:SCCACHE_BIN) {
    if (-not $env:SCCACHE_DIR) { $env:SCCACHE_DIR = Join-Path $repoRoot 'out/sccache' }
    if (-not $env:SCCACHE_CACHE_SIZE) { $env:SCCACHE_CACHE_SIZE = '10G' }
}

function Invoke-BuildTool {
    param([string]$Executable, [string[]]$ToolArguments)
    & $Executable @ToolArguments
    if ($LASTEXITCODE -ne 0) {
        throw "Command failed (exit $LASTEXITCODE): $Executable $($ToolArguments -join ' ')"
    }
}

# -TestFunction: one named QML test function instead of the whole suite. The suite's
# command, working directory and environment come from CTest's own metadata
# (--show-only=json-v1) instead of a maintainable-by-hand table, so a renamed binary or a
# moved .qml file cannot leave a stale invocation behind. The function is checked against
# the host's own -functions list first: a typo must fail here, loudly, instead of looking
# like a product failure in the host's exit code.
function Invoke-SingleTestFunction {
    param([string]$Selector, [string]$FunctionName)
    $metadataText = & $env:CTEST_EXECUTABLE --preset $TestPreset --show-only=json-v1 -R $Selector 2>$null
    if ($LASTEXITCODE -ne 0) {
        throw "ctest could not list the selected test (exit $LASTEXITCODE): $Selector"
    }
    $firstJsonLine = 0
    while ($firstJsonLine -lt $metadataText.Count -and
        -not ([string]$metadataText[$firstJsonLine]).TrimStart().StartsWith('{')) {
        $firstJsonLine += 1
    }
    if ($firstJsonLine -ge $metadataText.Count) {
        throw "ctest did not report test metadata for '$Selector'."
    }
    $metadata = ($metadataText[$firstJsonLine..($metadataText.Count - 1)] -join "`n") | ConvertFrom-Json
    $tests = if ($metadata.PSObject.Properties['tests']) { @($metadata.tests | Where-Object { $_ }) } else { @() }
    if ($tests.Count -ne 1) {
        throw "-TestFunction needs exactly one selected test; '$Selector' matched $($tests.Count)."
    }
    $test = $tests[0]
    $command = @($test.command | ForEach-Object { [string]$_ })
    $inputIndex = [Array]::IndexOf($command, '-input')
    if ($inputIndex -lt 1 -or $inputIndex -ge $command.Count - 1) {
        throw "The selected test '$($test.name)' does not run a QML file; use -TestRegex 'ui.<Suite>.<Case>' for C++ cases."
    }
    $environment = @{}
    $workingDirectory = ''
    foreach ($property in @($test.properties | Where-Object { $_ })) {
        if ($property.name -eq 'WORKING_DIRECTORY') {
            $workingDirectory = [string]$property.value
        } elseif ($property.name -eq 'ENVIRONMENT') {
            foreach ($entry in @($property.value | Where-Object { $_ })) {
                $pair = ([string]$entry) -split '=', 2
                if ($pair.Count -eq 2) { $environment[$pair[0]] = $pair[1] }
            }
        }
    }
    if (-not $workingDirectory) {
        $workingDirectory = Split-Path -Parent $command[0]
    }
    $previousEnvironment = @{}
    $exitCode = 0
    try {
        Push-Location -LiteralPath $workingDirectory
        foreach ($name in $environment.Keys) {
            $previousEnvironment[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
            [Environment]::SetEnvironmentVariable($name, $environment[$name], 'Process')
        }
        # Qt Quick Test writes the -functions list to stderr, so both streams are captured;
        # only lines carrying the '::' selector shape are kept (the list is one name per
        # line, with a trailing '()' that the selector argument must not carry).
        $functionOutput = & $command[0] '-input' $command[$inputIndex + 1] '-functions' 2>&1
        $functionExit = $LASTEXITCODE
        if ($functionExit -ne 0) {
            throw "The test host could not list its functions (exit $functionExit): $($test.name)"
        }
        $knownFunctions = @($functionOutput |
            Where-Object { ([string]$_) -match '::' } |
            ForEach-Object { ([string]$_) -replace '\(\)\s*$', '' })
        if ($knownFunctions -notcontains $FunctionName) {
            throw "-TestFunction '$FunctionName' is not a function of '$($test.name)'."
        }
        Write-Host "single test function: $($test.name) -> $FunctionName"
        $runArguments = @($command[1..($command.Count - 1)]) + @($FunctionName)
        & $command[0] @runArguments
        $exitCode = $LASTEXITCODE
    } finally {
        foreach ($name in $previousEnvironment.Keys) {
            [Environment]::SetEnvironmentVariable($name, $previousEnvironment[$name], 'Process')
        }
        Pop-Location
    }
    if ($exitCode -ne 0) {
        throw "Test function failed (exit $exitCode): $FunctionName"
    }
}

function Get-ProcessEnvironmentSnapshot {
    $snapshot = @{}
    foreach ($name in [Environment]::GetEnvironmentVariables('Process').Keys) {
        $snapshot[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
    }
    return $snapshot
}

# What the vcvarsall environment is a function of: the batch file itself, the MSVC toolset
# version directory and the Windows SDK version directory it selects, and the vcpkg root
# whose paths land in the result. A toolchain update moves one of these; nothing else does.
function Get-VcEnvironmentFingerprint {
    $parts = @("vcvarsall=$env:VCVARSALL_PATH")
    try {
        $parts += "vcvarsallMtime=$((Get-Item -LiteralPath $env:VCVARSALL_PATH).LastWriteTimeUtc.Ticks)"
    } catch {
        return $null
    }
    $msvcRoot = Join-Path $buildVcRoot 'Tools/MSVC'
    if (Test-Path -LiteralPath $msvcRoot -PathType Container) {
        $newest = Get-ChildItem -LiteralPath $msvcRoot -Directory -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending | Select-Object -First 1
        if ($newest) { $parts += "msvcTools=$($newest.Name)@$($newest.LastWriteTimeUtc.Ticks)" }
    }
    $programFilesX86 = [Environment]::GetEnvironmentVariable('ProgramFiles(x86)')
    $sdkInclude = Join-Path $programFilesX86 'Windows Kits/10/Include'
    if (Test-Path -LiteralPath $sdkInclude -PathType Container) {
        $newest = Get-ChildItem -LiteralPath $sdkInclude -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^10\.' } | Sort-Object Name -Descending | Select-Object -First 1
        if ($newest) { $parts += "winSdk=$($newest.Name)@$($newest.LastWriteTimeUtc.Ticks)" }
    }
    $parts += "vcpkg=$env:VCPKG_ROOT"
    # The cached environment is also a function of the script that produced it: a mutated
    # or updated wrapper must never read a cache written by a different one. This is what
    # keeps the build-scripts contract test's PATH-repair mutation observable - with a
    # stale cache the restored PATH would mask the missing repair.
    try {
        $scriptHash = (Get-FileHash -LiteralPath $PSCommandPath -Algorithm SHA256).Hash
        $parts += "script=$scriptHash"
    } catch {
        return $null
    }
    return ($parts -join '|')
}

# Shared tail of the vcvarsall import: the language pin, the vcpkg-root preservation and
# the post-vcvars PATH repair. Both the fresh-import path and the cache-restore path go
# through here, so Set-ResolvedBuildPath keeps exactly one call site (the build-scripts
# contract test anchors on that uniqueness to prove the PATH repair cannot be dropped).
function Complete-VcEnvironmentImport {
    param([string]$SelectedVcpkgRoot)
    $env:VSLANG = '1033'
    # VS may inject its own bundled vcpkg; preserve the resolver/user selection.
    $env:VCPKG_ROOT = $SelectedVcpkgRoot
    Set-ResolvedBuildPath
}

function Import-VcEnvironment {
    # Only vcvarsall runs in cmd. Build arguments and test regex go directly to native argv.
    $selectedVcpkgRoot = $env:VCPKG_ROOT
    if ($env:VCVARSALL_PATH -match '[%"\r\n]') {
        throw 'vcvarsall.bat path cannot contain %, quotes, or newlines.'
    }
    # BP-03: the vcvarsall environment is a pure function of the toolchain files, so it is
    # cached beside the build directory and restored while the fingerprint holds. This is
    # the single largest fixed cost of every wrapper invocation (about 1.6 s of the 1.8 s
    # the audit measured). The environment checks still run on every invocation and the
    # fingerprint covers the toolchain files, so an update re-runs vcvarsall instead of
    # silently building with a stale environment. DVS_DISABLE_VC_CACHE=1 opts out.
    $vcCacheFile = Join-Path $binaryDir 'toolchain-env.cache'
    $vcFingerprint = Get-VcEnvironmentFingerprint
    if (-not $env:DVS_DISABLE_VC_CACHE -and $vcFingerprint -and (Test-Path -LiteralPath $vcCacheFile)) {
        $restored = $false
        try {
            $cached = Get-Content -LiteralPath $vcCacheFile -Raw | ConvertFrom-Json
            if ($cached.fingerprint -eq $vcFingerprint -and $cached.environment) {
                foreach ($entry in $cached.environment.PSObject.Properties) {
                    [Environment]::SetEnvironmentVariable($entry.Name, [string]$entry.Value, 'Process')
                }
                $restored = $true
            }
        } catch {
            $restored = $false
        }
        if ($restored) {
            Write-Host 'build env: vcvarsall restored from cache (fingerprint match)'
            Complete-VcEnvironmentImport $selectedVcpkgRoot
            return
        }
    }
    $vcBefore = Get-ProcessEnvironmentSnapshot
    $vcStart = [System.Diagnostics.ProcessStartInfo]::new()
    $vcStart.FileName = $env:ComSpec
    $vcStart.UseShellExecute = $false
    $vcStart.CreateNoWindow = $true
    $vcStart.RedirectStandardOutput = $true
    $vcStart.RedirectStandardError = $true
    # cmd has its own quoting rules; ArgumentList would add C-runtime backslash escapes.
    $vcStart.Arguments = '/d /s /c "call "{0}" x64 >nul && set"' -f $env:VCVARSALL_PATH
    $vcProcess = [System.Diagnostics.Process]::Start($vcStart)
    try {
        $vcErrorTask = $vcProcess.StandardError.ReadToEndAsync()
        $vcOutput = $vcProcess.StandardOutput.ReadToEnd()
        $vcProcess.WaitForExit()
        $vcErrors = $vcErrorTask.GetAwaiter().GetResult()
        if ($vcProcess.ExitCode -ne 0) {
            throw "vcvarsall.bat failed (exit $($vcProcess.ExitCode)): $vcErrors"
        }
        foreach ($line in ($vcOutput -split '\r?\n')) {
            if ($line -match '^([^=]+)=(.*)$') {
                [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
            }
        }
    } finally {
        $vcProcess.Dispose()
    }
    Complete-VcEnvironmentImport $selectedVcpkgRoot
    # BP-03: persist what vcvarsall produced, as the diff against the pre-call environment.
    # The fingerprint is stored with it so a restore can prove the toolchain is unchanged.
    if (-not $env:DVS_DISABLE_VC_CACHE -and $vcFingerprint) {
        $vcDiff = @{}
        $vcAfter = Get-ProcessEnvironmentSnapshot
        foreach ($name in $vcAfter.Keys) {
            if (-not $vcBefore.ContainsKey($name) -or $vcBefore[$name] -ne $vcAfter[$name]) {
                $vcDiff[$name] = $vcAfter[$name]
            }
        }
        try {
            $payload = @{ fingerprint = $vcFingerprint; environment = $vcDiff }
            $payload | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $vcCacheFile -Encoding utf8
            Write-Host 'build env: vcvarsall environment cached for this build directory'
        } catch {
            # A cache that cannot be written is never a build failure; the next call just
            # pays the vcvarsall cost again.
        }
    }
}

function Get-CacheProblems {
    if (-not (Test-Path -LiteralPath $cacheFile)) { return }
    $cache = @{}
    foreach ($line in (Get-Content -LiteralPath $cacheFile)) {
        if ($line -match '^([^#/:][^:]*):[^=]+=(.*)$') { $cache[$Matches[1]] = $Matches[2] }
    }
    $expected = @{
        CMAKE_HOME_DIRECTORY = $repoRoot
        CMAKE_TOOLCHAIN_FILE = Join-Path $env:VCPKG_ROOT 'scripts/buildsystems/vcpkg.cmake'
        CMAKE_MAKE_PROGRAM = $env:NINJA_BIN
    }
    $msvcDirectory = Get-MsvcToolDirectory
    if ($msvcDirectory) {
        $expected['CMAKE_CXX_COMPILER'] = Join-Path $msvcDirectory 'cl.exe'
        $expected['CMAKE_AR'] = Join-Path $msvcDirectory 'lib.exe'
    }
    foreach ($key in $buildQualityPaths.Keys) { $expected[$key] = $buildQualityPaths[$key] }
    if ($cache['VCPKG_INSTALLED_DIR']) {
        $qtTools = Join-Path $cache['VCPKG_INSTALLED_DIR'] 'x64-windows/tools/Qt6/bin'
        $expected['QMLFORMAT_EXECUTABLE'] = Join-Path $qtTools 'qmlformat.exe'
        $expected['QMLLINT_EXECUTABLE'] = Join-Path $qtTools 'qmllint.exe'
    }
    foreach ($key in $expected.Keys) {
        if (-not $cache.ContainsKey($key)) { continue }
        if ([string]::IsNullOrWhiteSpace($cache[$key])) {
            # A configure that failed midway can leave an empty value behind; treat that
            # cache as stale instead of crashing on GetFullPath('').
            [pscustomobject]@{ Kind = 'stale'; Message = "$key is empty; the cache is from a failed configure." }
            continue
        }
        if ([System.IO.Path]::GetFullPath($cache[$key]) -ine
            [System.IO.Path]::GetFullPath($expected[$key])) {
            if ($key -eq 'CMAKE_TOOLCHAIN_FILE') {
                $cachedRoot = Get-VcpkgRootFromToolchain $cache[$key]
                if (Test-VcpkgCmakeEquivalent $cachedRoot $env:VCPKG_ROOT) { continue }
                if ($cachedRoot -and
                    (Test-Path -LiteralPath (Join-Path $cachedRoot 'scripts/buildsystems/vcpkg.cmake') -PathType Leaf) -and
                    (-not (Test-Path -LiteralPath (Join-Path $cachedRoot 'versions/baseline.json') -PathType Leaf))) {
                    # A different toolchain path is not stale-cache evidence when the cached
                    # vcpkg cannot resolve versions at all: the cache stays usable as long as
                    # dependency installation is off, which is not what -Fresh changes.
                    [pscustomobject]@{
                        Kind = 'incomplete-vcpkg'
                        Message = ("CMAKE_TOOLCHAIN_FILE uses '$cachedRoot', which ships no" +
                            ' versions/baseline.json and therefore cannot resolve the manifest.')
                    }
                    continue
                }
            }
            [pscustomobject]@{
                Kind = 'stale'
                Message = "$key is '$($cache[$key])'; selected '$($expected[$key])'."
            }
        }
    }
    foreach ($key in @('CMAKE_CXX_COMPILER', 'CMAKE_AR', 'CLANG_FORMAT_EXECUTABLE',
            'CLANG_TIDY_EXECUTABLE', 'QMLFORMAT_EXECUTABLE', 'QMLLINT_EXECUTABLE')) {
        if ($cache.ContainsKey($key) -and
            -not (Test-Path -LiteralPath $cache[$key] -PathType Leaf)) {
            [pscustomobject]@{
                Kind = 'stale'
                Message = "$key points to an unavailable tool: '$($cache[$key])'."
            }
        }
    }
}

function Test-HeaderDependencies {
    $dependencyObject = Join-Path $binaryDir 'src/domain/CMakeFiles/dvs_domain.dir/src/ComparisonSelection.cpp.obj'
    if (Test-Path -LiteralPath $dependencyObject -PathType Leaf) {
        Invoke-BuildTool $env:CMAKE_EXECUTABLE @(
            "-DDVS_BINARY_DIR=$binaryDir", "-DDVS_SOURCE_DIR=$repoRoot",
            "-DDVS_NINJA_EXECUTABLE=$env:NINJA_BIN", '-P',
            (Join-Path $repoRoot 'cmake/CheckMsvcDependencies.cmake'))
    }
}

function Assert-BuildEnvironment {
    # Turns environment defects that used to surface as a red quality gate, a deep vcpkg error,
    # or an avoidable full rebuild into one explicit verdict with the exact remedy. Checks are
    # read-only, so this runs before the lock is meaningful and before anything is written.
    param([bool]$FatalErrors)
    $findings = @(Invoke-BuildEnvironmentChecks $binaryDir)
    Show-BuildEnvironmentFindings $findings
    $errors = @($findings | Where-Object { $_.Level -eq 'error' })
    if ($errors.Count -eq 0) { return }
    $separator = [Environment]::NewLine
    $detail = (($errors | ForEach-Object { $_.Message }) -join $separator) + $separator +
        (($errors | Where-Object { $_.Fix } | ForEach-Object { $_.Fix } |
            Select-Object -Unique | ForEach-Object { "Fix: $_" }) -join $separator)
    if ($FatalErrors) {
        throw "The build environment cannot produce correct incremental builds.$separator$detail"
    }
    Write-Warning "The build environment has problems that affect incremental builds.$separator$detail"
}

$buildLock = $null
$repositoryLock = $null
if (-not $Doctor) {
    $lockDirectory = Join-Path $repoRoot 'out/build'
    New-Item -ItemType Directory -Path $lockDirectory -Force | Out-Null
    # The repository-wide lock guards state shared beyond one build directory: a configure
    # (the vcpkg manifest writes out/vcpkg and refreshes the toolchain cache) and the
    # -Fresh dependency rebuild. Plain build and test runs touch only their own preset
    # directory, so two presets (for example dev and dev2) may build and test concurrently
    # while configures still serialize.
    $willConfigure = $Fresh -or $Configure -or $UseInstalledDependencies -or
        -not (Test-Path -LiteralPath $cacheFile)
    $lockDeadline = [DateTime]::UtcNow.AddSeconds($LockWaitSeconds)
    while ($true) {
        try {
            if ($willConfigure) {
                $repositoryLock = [IO.File]::Open((Join-Path $lockDirectory '.build.lock'),
                    [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
            }
            $buildLock = [IO.File]::Open((Join-Path $lockDirectory ".$Preset.lock"),
                [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
            break
        } catch [IO.IOException] {
            if ($null -ne $repositoryLock) { $repositoryLock.Dispose(); $repositoryLock = $null }
            if ($null -ne $buildLock) { $buildLock.Dispose(); $buildLock = $null }
            if ([DateTime]::UtcNow -ge $lockDeadline) {
                $scope = if ($willConfigure) { 'repository (a configure is running) or preset' } else { "preset '$Preset'" }
                throw "Another build or test is using this $scope (requested preset '$Preset'). Wait for it to finish, pass -LockWaitSeconds, or use the second preset (dev2)."
            }
            Start-Sleep -Milliseconds 500
        }
    }
}
Push-Location -LiteralPath $repoRoot
try {
    Import-VcEnvironment
    $cacheProblems = @(Get-CacheProblems)
    if ($cacheProblems.Count -gt 0) {
        $separator = [Environment]::NewLine
        $staleProblems = @($cacheProblems | Where-Object { $_.Kind -eq 'stale' })
        # A cached vcpkg root that cannot resolve versions is a capability problem, not a
        # stale cache: dependency installation has to stay off, which -Fresh does not do.
        $incompleteProblems = @($cacheProblems | Where-Object { $_.Kind -eq 'incomplete-vcpkg' })
        $messages = @($cacheProblems | ForEach-Object { $_.Message })
        if ($staleProblems.Count -gt 0) {
            $messages += "Run build.ps1 -Preset $Preset -Fresh to reconfigure and rebuild generated outputs."
        }
        if ($incompleteProblems.Count -gt 0) {
            $messages += ("Reconfigure with -Preset $Preset -UseInstalledDependencies so the existing" +
                ' out/vcpkg install tree is reused instead of resolving the manifest.')
            $messages += ("The resolved vcpkg root '$env:VCPKG_ROOT' has no .git either, so manifest" +
                ' resolution is unavailable on this machine and dependency installation stays off.')
        }
        $diagnostic = $messages -join $separator
        $blocked = ($staleProblems.Count -gt 0) -or
            ($incompleteProblems.Count -gt 0 -and -not $UseInstalledDependencies)
        if ($blocked -and (-not $Fresh -or $Doctor -or
                ($incompleteProblems.Count -gt 0 -and $staleProblems.Count -eq 0))) {
            throw $diagnostic
        }
        Write-Warning $diagnostic
    }
    if ($Doctor) {
        Invoke-BuildTool $env:CMAKE_EXECUTABLE @('--version')
        Invoke-BuildTool $env:CTEST_EXECUTABLE @('--version')
        Invoke-BuildTool $env:NINJA_BIN @('--version')
        # A broken environment is what -Doctor exists to find, so it fails here.
        Assert-BuildEnvironment -FatalErrors $true
        Test-HeaderDependencies
        Write-Host "Build environment OK: preset=$Preset; repository=$repoRoot"
        return
    }
    if ($TestOnly -and -not (Test-Path -LiteralPath $cacheFile)) {
        throw 'No configured build exists. Run with -Test to build before testing.'
    }
    # Outside -Doctor the findings are advisory: the build and the post-build header
    # dependency gate remain the authority, and failing early would misreport a recoverable
    # machine state as a source problem.
    Assert-BuildEnvironment -FatalErrors $false
    # BP-13: one header-dependency pass per invocation. The post-build check is the authority;
    # the pre-build pass only earns its second 0.74 s when this invocation will not reach that
    # check (test-only) or is about to rebuild the state it inspects (configure/fresh/missing).
    if ($TestOnly -or $Fresh -or $Configure -or $UseInstalledDependencies -or
        -not (Test-Path -LiteralPath $cacheFile)) {
        Test-HeaderDependencies
    }
    if (-not $TestOnly) {
        if ($Fresh -or $Configure -or $UseInstalledDependencies -or -not (Test-Path -LiteralPath $cacheFile)) {
            $configureArgs = @('--preset', $Preset, "-DCMAKE_MAKE_PROGRAM=$env:NINJA_BIN")
            $msvcDirectory = Get-MsvcToolDirectory
            if ($msvcDirectory) {
                $configureArgs += "-DCMAKE_CXX_COMPILER=$(Join-Path $msvcDirectory 'cl.exe')"
            }
            foreach ($key in $buildQualityPaths.Keys) {
                $configureArgs += "-D${key}:FILEPATH=$($buildQualityPaths[$key])"
            }
            if ($env:SCCACHE_BIN) {
                # Launcher + /Z7 (embedded debug info): cached compiles stay reusable and
                # PDB contention cannot leak into the cache key. Machines without sccache
                # configure exactly as before; these variables only land when it was found.
                $configureArgs += @(
                    "-DCMAKE_C_COMPILER_LAUNCHER=$env:SCCACHE_BIN",
                    "-DCMAKE_CXX_COMPILER_LAUNCHER=$env:SCCACHE_BIN",
                    '-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT:STRING=Embedded'
                )
                Write-Host "compiler cache: sccache enabled (SCCACHE_DIR=$env:SCCACHE_DIR)"
            }
            if ($Fresh) { $configureArgs += '--fresh' }
            foreach ($definition in $Define) {
                $configureArgs += "-D$definition"
            }
            if ($UseInstalledDependencies) {
                $configureArgs += '-DVCPKG_MANIFEST_INSTALL=OFF'
                Write-Host 'Using preinstalled dependencies; CMake will validate required packages.'
            }
            Invoke-BuildTool $env:CMAKE_EXECUTABLE $configureArgs
        }
        if ($Fresh -and (Test-Path -LiteralPath (Join-Path $binaryDir 'build.ninja'))) {
            # Regenerate paths first, then clean objects whose header dependencies were lost.
            # Never ask a relocated cache to clean outputs in its previous workspace.
            Invoke-BuildTool $env:NINJA_BIN @('-C', $binaryDir, '-t', 'clean')
        }
        $buildArgs = @('--build', '--preset', $Preset, '--parallel', [string]$resourceState.Jobs)
        if ($Target.Count -gt 0) { $buildArgs += @('--target') + $Target }
        Invoke-BuildTool $env:CMAKE_EXECUTABLE $buildArgs
        if ($env:SCCACHE_BIN) {
            # Best-effort cache report; a not-yet-started daemon just prints nothing.
            $null = & $env:SCCACHE_BIN --show-stats 2>$null
        }
        Test-HeaderDependencies
    }
    if ($Test -or $TestOnly) {
        $testArgs = @('--preset', $TestPreset, '--output-on-failure', '--no-tests=error')
        if ($TestRegex) { $testArgs += @('-R', $TestRegex) }
        if ($TestGroup -and -not $FullMatrix) {
            # Keep Basic/100% once per QML suite. Name exclusion composes with the
            # preset's label exclusions (hardware/performance/packaged/soak).
            $testArgs += @('-E', '^ui[.].*([.]Windows([.]|$)|[.]scale-(1_25|1_5|2)$)')
            Write-Host "Development group: $TestGroup; UI matrix: representative (use -FullMatrix for all variants)."
        }
        # BP-01: auto parallelism. A selector run is the daily loop and used to pay
        # the preset's serial price; two jobs on the already-bounded CPU set cut that wall
        # time without touching CI (which never passes a selector through this wrapper's
        # auto path) or the unfiltered full-suite run.
        if (-not $TestFunction) {
            $effectiveTestJobs = $TestJobs
            if ($effectiveTestJobs -lt 0) {
                $effectiveTestJobs = if ($TestPreset -ceq $Preset -and ($TestRegex -or $TestGroup)) {
                    [math]::Min(2, $resourceState.CpuCount)
                } else { 0 }
            }
            if ($effectiveTestJobs -gt 0) {
                $testArgs += @('-j', $effectiveTestJobs)
                Write-Host "test parallelism: -j $effectiveTestJobs (selector auto; -TestJobs 0 keeps the preset value)"
            }
        }
        # Keep timed UI/shutdown tests schedulable without releasing the CPU budget.
        # BelowNormal is useful for compilers but can consume an application's deadline
        # through scheduler starvation rather than expose a product defect.
        $buildResourceProfile = $env:DVS_GATE_RESOURCE_PROFILE
        try {
            $resourceState.Process.PriorityClass = [Diagnostics.ProcessPriorityClass]::Normal
            $env:DVS_GATE_RESOURCE_PROFILE = "bounded-test-$($resourceState.CpuCount)-cpu"
            Write-Host "test resources: CPUs=$($resourceState.CpuCount); priority=Normal; affinity remains bounded"
            if ($TestFunction) {
                Invoke-SingleTestFunction -Selector $TestRegex -FunctionName $TestFunction
            } else {
                Invoke-BuildTool $env:CTEST_EXECUTABLE $testArgs
            }
        } finally {
            $resourceState.Process.PriorityClass = [Diagnostics.ProcessPriorityClass]::BelowNormal
            $env:DVS_GATE_RESOURCE_PROFILE = $buildResourceProfile
        }
    }
    Write-Host "Done: preset=$Preset"
} finally {
    Pop-Location
    if ($null -ne $buildLock) { $buildLock.Dispose() }
    if ($null -ne $repositoryLock) { $repositoryLock.Dispose() }
}
} finally {
    Exit-BuildResourcePolicy $resourceState
    # Calling & build.ps1 from an existing pwsh must not leave a different PATH/toolchain.
    foreach ($name in @([Environment]::GetEnvironmentVariables('Process').Keys)) {
        if (-not $originalEnvironment.Contains($name)) {
            [Environment]::SetEnvironmentVariable($name, $null, 'Process')
        }
    }
    foreach ($name in $originalEnvironment.Keys) {
        [Environment]::SetEnvironmentVariable($name, $originalEnvironment[$name], 'Process')
    }
}
