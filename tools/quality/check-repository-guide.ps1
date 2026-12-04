#requires -Version 7.0
<#
.SYNOPSIS
Validates repository guide hygiene, relative Markdown links, and executable code contracts.

.DESCRIPTION
Replaces brittle prose-token matching in AGENTS.md with structural enforcement:
  1. AGENTS.md exists, is non-empty, has no legacy repository name, and has no hardcoded machine paths.
  2. Every relative Markdown link in AGENTS.md, README.md, and docs/**/*.md resolves to an existing file.
  3. All executable architecture, naming, sync, and integrity contracts pass (with counterexamples)
     via tools/quality/check-code-contracts.ps1 -SelfTest.
#>
[CmdletBinding()]
param(
    [string]$GuidePath
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
if ([string]::IsNullOrWhiteSpace($GuidePath)) {
    $GuidePath = Join-Path $repoRoot 'AGENTS.md'
}

if (-not (Test-Path -LiteralPath $GuidePath -PathType Leaf)) {
    Write-Error "Repository guide not found: $GuidePath"
    exit 1
}

$content = Get-Content -LiteralPath $GuidePath -Raw
$errors = [System.Collections.Generic.List[string]]::new()

if ([string]::IsNullOrWhiteSpace($content)) {
    $errors.Add('AGENTS.md must not be empty.')
}

$forbiddenRepositoryName = 'DualVideo' + 'Tool'
if ($content.IndexOf($forbiddenRepositoryName, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) {
    $errors.Add('AGENTS.md references the legacy repository name.')
}

$machinePathPattern = '[A-Za-z]:[\\/](Work' + 'spaces|Work' + 'Stations|Us' + 'ers|GitHub' + 'Actions)[\\/]'
if ([regex]::IsMatch($content, $machinePathPattern)) {
    $errors.Add('AGENTS.md contains a hardcoded machine-specific path.')
}

# Verify every relative markdown file link across AGENTS.md, README.md, and docs/**/*.md resolves.
$markdownFiles = [System.Collections.Generic.List[string]]::new()
$markdownFiles.Add($GuidePath)
$readmePath = Join-Path $repoRoot 'README.md'
if (Test-Path -LiteralPath $readmePath -PathType Leaf) {
    $markdownFiles.Add($readmePath)
}
$docsRoot = Join-Path $repoRoot 'docs'
if (Test-Path -LiteralPath $docsRoot -PathType Container) {
    foreach ($md in Get-ChildItem -LiteralPath $docsRoot -Recurse -File -Filter '*.md') {
        $rel = $md.FullName.Substring($repoRoot.Length + 1).Replace('\', '/')
        if ($rel.StartsWith('docs/releases/', [System.StringComparison]::OrdinalIgnoreCase)) {
            continue
        }
        $markdownFiles.Add($md.FullName)
    }
}

$checkedLinks = 0
$linkRegex = [regex]'\[[^\]]*\]\(([^)]+)\)'
$codeBlockRegex = [regex]'(?s)```.*?```'
foreach ($mdPath in $markdownFiles) {
    $raw = [System.IO.File]::ReadAllText($mdPath)
    $stripped = $codeBlockRegex.Replace($raw, '')
    $mdDir = [System.IO.Path]::GetDirectoryName($mdPath)
    foreach ($match in $linkRegex.Matches($stripped)) {
        $target = $match.Groups[1].Value.Trim()
        if ($target -match '^(https?://|mailto:|#|file://)') {
            continue
        }
        $pathPart = ($target -split '#', 2)[0]
        if ([string]::IsNullOrWhiteSpace($pathPart)) {
            continue
        }
        $checkedLinks++
        $resolved = [System.IO.Path]::GetFullPath((Join-Path $mdDir $pathPart))
        if (-not (Test-Path -LiteralPath $resolved)) {
            $relMd = $mdPath.Substring($repoRoot.Length + 1).Replace('\', '/')
            $errors.Add("Broken relative Markdown link in ${relMd}: '$target'")
        }
    }
}

if ($markdownFiles.Count -lt 2) {
    throw "Self-count guard failed: scanned only $($markdownFiles.Count) markdown files."
}

if ($errors.Count -gt 0) {
    foreach ($message in $errors) {
        Write-Error $message -ErrorAction Continue
    }
    exit 1
}

& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'check-code-contracts.ps1') -RepositoryRoot $repoRoot -SelfTest
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

Write-Host (
    "Repository guide & doc-link checks passed ($($markdownFiles.Count) markdown files, " +
    "$checkedLinks relative links verified)."
)
