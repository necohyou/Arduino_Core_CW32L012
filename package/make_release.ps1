<#
  make_release.ps1 — build dist/WHXY-CW32L012-<version>.zip from a working tree.

  Usage:
      powershell -NoProfile -File package\make_release.ps1 -Version 0.0.2

  Stages exactly the files an Arduino platform needs, zips the staging root so
  the only top-level directory is CW32L012/, then prints size and SHA-256.
  Paste both into package_whxy_index.json and package/PACKAGING.md.
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Version
)

$ErrorActionPreference = 'Stop'

$root  = Split-Path -Parent $PSScriptRoot          # repository root
$stage = Join-Path $env:TEMP "cw32_release_$Version"
$inner = Join-Path $stage 'CW32L012'
$zip   = Join-Path $root "dist\WHXY-CW32L012-$Version.zip"

if (Test-Path $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
New-Item -ItemType Directory -Path $inner -Force | Out-Null

$items = @(
    'boards.txt', 'platform.txt', 'programmers.txt',
    'README.md', 'CHANGELOG.md', 'LICENSE', 'THIRD_PARTY_NOTICES.md',
    'LICENSES', 'docs', 'cores', 'mcu', 'variants', 'libraries'
)

foreach ($item in $items) {
    $src = Join-Path $root $item
    if (Test-Path -LiteralPath $src) {
        Copy-Item -LiteralPath $src -Destination $inner -Recurse -Force
    } else {
        Write-Warning "missing: $item"
    }
}

# A working tree can carry build leftovers; boards never need them.
Get-ChildItem $inner -Recurse -File -Force |
    Where-Object {
        $_.Name -in '.DS_Store', 'Thumbs.db' -or
        $_.Extension -in '.o', '.d', '.a', '.elf', '.bin', '.hex'
    } |
    Remove-Item -Force

if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
New-Item -ItemType Directory -Path (Split-Path -Parent $zip) -Force | Out-Null

# ZipFile.CreateFromDirectory on Windows PowerShell writes backslashes and
# drops the root folder, which Arduino's index does not accept.  Build the
# entries by hand: forward slashes, CW32L012/ as the only top-level folder.
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zipStream = [IO.File]::Open($zip, [IO.FileMode]::Create)
$archive   = New-Object IO.Compression.ZipArchive($zipStream, [IO.Compression.ZipArchiveMode]::Create)
$files = Get-ChildItem -LiteralPath $stage -Recurse -File -Force
foreach ($f in $files) {
    $rel = $f.FullName.Substring($stage.Length + 1).Replace('\', '/')
    $entry = $archive.CreateEntry($rel, [IO.Compression.CompressionLevel]::Optimal)
    $entry.LastWriteTime = $f.LastWriteTime
    $es = $entry.Open()
    $fs = [IO.File]::OpenRead($f.FullName)
    $fs.CopyTo($es)
    $fs.Dispose()
    $es.Dispose()
}
$archive.Dispose()
$zipStream.Dispose()

$hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLower()
$len  = (Get-Item -LiteralPath $zip).Length
$count = ([IO.Compression.ZipFile]::OpenRead($zip).Entries).Count

Write-Host ""
Write-Host "archive : $zip"
Write-Host "entries : $count"
Write-Host "size    : $len"
Write-Host "sha256  : $hash"
