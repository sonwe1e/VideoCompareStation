#requires -Version 7.0
<#
.SYNOPSIS
Fails when a release package was built before the newest product source change.

.DESCRIPTION
QML is compiled into CompareStation.exe through the resource system, so a package that looks
complete can still carry an older interface: the only honest signal is the timestamp of the
executable inside the zip against the newest commit that touched product source. This was checked
by hand several times in one session and nearly shipped a stale package once, so it is a script.

The script reads the timestamp of the exe entry *inside* the zip, not the zip's own file time: a
rebuild that copies an old exe into a new archive would otherwise pass. It also asserts that it
actually compared something, so a renamed entry cannot turn the check into a silent pass.

.PARAMETER ZipPath
Package to inspect. Defaults to the release preset's zip.

.PARAMETER RepositoryRoot
Checkout to read the commit history from. Defaults to the script's own repository.

.PARAMETER SinceRef
Commit to compare against. Defaults to HEAD.
#>
param(
    [string] $ZipPath = '',
    [string] $RepositoryRoot = '',
    [string] $SinceRef = 'HEAD'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem

if ([string]::IsNullOrWhiteSpace($RepositoryRoot)) {
    $RepositoryRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
}
if ([string]::IsNullOrWhiteSpace($ZipPath)) {
    $ZipPath = Join-Path $RepositoryRoot 'out/build/release/CompareStation-2.7.0-windows-x64.zip'
}

if (-not (Test-Path -LiteralPath $ZipPath)) {
    throw "package not found: $ZipPath"
}

# The newest commit that touched anything that ends up inside the executable.
$sourcePaths = @('src', 'cmake', 'CMakeLists.txt', 'resources')
$sourceCommitSeconds = & git -C $RepositoryRoot log -1 --format=%ct $SinceRef -- @sourcePaths
if ($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace($sourceCommitSeconds)) {
    throw "cannot read the newest product source commit from $RepositoryRoot"
}
$sourceCommitIso = & git -C $RepositoryRoot log -1 --format=%cI $SinceRef -- @sourcePaths
$sourceCommitSubject = & git -C $RepositoryRoot log -1 --format='%h %s' $SinceRef -- @sourcePaths
$sourceTime = [DateTimeOffset]::FromUnixTimeSeconds([long]$sourceCommitSeconds.Trim())

$zip = [System.IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $ZipPath))
try {
    $entries = @($zip.Entries | Where-Object { $_.FullName -match '(^|/)CompareStation\.exe$' })
    if ($entries.Count -eq 0) {
        throw "no CompareStation.exe entry inside $ZipPath"
    }
    $executable = $entries[0]
    $executableTime = $executable.LastWriteTime
    $entryCount = $zip.Entries.Count
}
finally {
    $zip.Dispose()
}

$checks = 3
"package=$ZipPath"
"entries=$entryCount exe_time=$($executableTime.ToString('yyyy-MM-dd HH:mm:ss'))"
"source_commit=$($sourceCommitSubject.Trim()) at $($sourceCommitIso.Trim())"

$failures = [System.Collections.Generic.List[string]]::new()
if ($executableTime -lt $sourceTime.LocalDateTime) {
    $failures.Add(
        "the packaged executable is older than the newest product source commit " +
        "($($executableTime.ToString('yyyy-MM-dd HH:mm:ss')) < $($sourceTime.LocalDateTime.ToString('yyyy-MM-dd HH:mm:ss'))); repackage before shipping")
}
if ($executableTime -gt [DateTime]::Now.AddMinutes(10)) {
    $failures.Add("the packaged executable claims a future timestamp ($($executableTime.ToString('yyyy-MM-dd HH:mm:ss')))")
}
if ($entryCount -lt 100) {
    $failures.Add("the package holds only $entryCount entries, which is too few to be a runtime payload")
}

"checks=$checks failures=$($failures.Count)"
if ($failures.Count -gt 0) {
    $failures | ForEach-Object { "FAIL $_" }
    exit 1
}

"PASS  the package is not older than $($sourceCommitSubject.Trim())"
exit 0
