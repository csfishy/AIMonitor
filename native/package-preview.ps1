# Run after native/build.ps1. PreviewDir is an optional --self-test output directory.
param([string]$PreviewDir, [switch]$Gallery)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem

$bin = Join-Path $PSScriptRoot 'bin'
$name = 'AIMonitor-win-x64.exe'
$source = Get-Item -LiteralPath (Join-Path $bin $name)
$guide = if ($Gallery) { 'GALLERY.md' } else { 'TOKENBAR.zh-TW.md' }
$docs = Get-Item -LiteralPath (Join-Path $PSScriptRoot $guide)
$out = [IO.Directory]::CreateDirectory((Join-Path $bin 'preview'))
if ($out.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Expected a local preview directory.' }
$exe = Join-Path $out.FullName $name
$zip = Join-Path $out.FullName 'AIMonitor-win-x64.zip'

# Only package the allowlisted images from this test run.
$images = @()
if ($PreviewDir) {
    $allowed = 'desktop','document','editor','glass','glass-en','inspect','live','rail','scroll','focus','focus-document','cache','quota','quota-rail','quota-hover','quota-hover-en','sleep'
    $files = @($allowed | ForEach-Object { "bar-$_.png" })
    $files += 'settings.png','settings-en.png','bar-settings.png','bar-settings-en.png','packs-zh.png','packs.png'
    $files += 'creator-dark.png','creator-light.png','reference-dark.png','reference-light.png','tour-dark.png'
    $files += 'claude-missing.png','claude-idle.png','claude-cached.png'
    $files += 'usage-compact.png','usage-weekly.png','usage-weekly-light.png'
    $files += 'usage-glass.png','usage-document.png','usage-light.png','history-glass.png'
    $files += 'settings-glass.png','settings-bar-glass.png','modules-glass.png','creator-glass.png'
    $files += 'settings-light.png','settings-document.png','settings-editor.png'
    if ($Gallery) { $files = @('gallery-en.png', 'motion-en.png', 'update-en.png', 'confirm-en.png', 'community-en.png', 'community-install-en.png', 'submission-en.png', 'submission-review-en.png', 'review-en.png', 'review-confirm-en.png', 'review-closed-en.png', 'review-sheets-en.png', 'review-frames-en.png', 'review-audio-en.png', 'submission-files-en.png') }
    if ($Gallery) { $files += @('cloud-feedback-en.png','cloud-feedback-zh.png','cloud-practice-zh.png','cloud-queue-zh.png','cloud-review-zh.png','cloud-confirm-zh.png','cloud-approved-zh.png','cloud-publish-zh.png','cloud-delist-zh.png','cloud-publish-en.png','cloud-delist-en.png') }
    $files += 'pet-menu.png','pet-menu-focus.png','pet-menu-en.png','task-image.png','task-zoom.png','result-live.png','result-pinned.png','result-compact.png','result-wide.png','result-find.png','task-links.png','integrated-chat.png','integrated-question.png','codex-answer.png','settings-glass.png'
    $files += 'result-actions.png','result-actions-compact.png'
    $files += 'result-actions-en.png','result-find-en.png','result-live-en.png','usage-compact-en.png'
    $files += 'work-navigator.png','health-actions.png','ai-general.png','review-scan.png','review-book.png'
    $files += 'bar-popup.png','bar-popup-focus.png','bar-popup-en.png','bar-sync.png','bar-sync-en.png'
    $files += 'bar-quota-rail.png','bar-quota-hover-en.png','bar-quota-low.png','bar-quota-offline.png','bar-quota-offline-en.png','bar-quota-weekly.png'
    $files += 'tide-weekly-32.png','tide-mixed-32.png','tide-dual-32.png','tide-blocked-32.png','tide-codex-32.png','tide-claude-32.png','tide-low-32.png','tide-edges-32.png','tide-offline-32.png'
    $images = Get-ChildItem -LiteralPath $PreviewDir -File | Where-Object {
        $_.Name -in $files -and !($_.Attributes -band [IO.FileAttributes]::ReparsePoint)
    }
}

$stage = Join-Path $bin ('.preview-' + [guid]::NewGuid().ToString('N'))
$lock = [IO.FileStream]::new((Join-Path $bin '.preview.lock'), 'CreateNew', 'Write', 'None', 4096, [IO.FileOptions]::DeleteOnClose)
try {
    if ([IO.File]::Exists($exe)) {
        if (Get-Process -Name 'AIMonitor-win-x64' -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }) {
            throw "Close the running preview before packaging $exe."
        }
        try { [IO.File]::Open($exe, 'Open', 'ReadWrite', 'None').Dispose() }
        catch { throw "Close the running preview or unlock $exe before packaging." }
    }
    [IO.File]::Copy($source.FullName, "$stage.exe")
    $hash = (Get-FileHash -LiteralPath "$stage.exe" -Algorithm SHA256).Hash
    $archive = [IO.Compression.ZipFile]::Open("$stage.zip", 'Create')
    try {
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, "$stage.exe", $name)
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $docs.FullName, $docs.Name)
        if ($Gallery) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, (Join-Path $PSScriptRoot 'TOKENBAR.zh-TW.md'), 'TOKENBAR.zh-TW.md')
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, (Join-Path $PSScriptRoot 'START-HERE.md'), 'START-HERE.md')
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, (Join-Path $PSScriptRoot 'CLOUD.zh-TW.md'), 'CLOUD.zh-TW.md')
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, (Join-Path $PSScriptRoot '../cloud/AUTH.md'), 'Cloud-Sign-In.md')
            $writer = [IO.StreamWriter]::new($archive.CreateEntry('Try-Gallery.cmd').Open(), [Text.Encoding]::ASCII)
            try {
                $writer.WriteLine('@echo off')
                $writer.WriteLine('start "" "%~dp0AIMonitor-win-x64.exe" --demo-gallery')
            } finally { $writer.Dispose() }
            $writer = [IO.StreamWriter]::new($archive.CreateEntry('Try-Community.cmd').Open(), [Text.Encoding]::ASCII)
            try {
                $writer.WriteLine('@echo off')
                $writer.WriteLine('start "" "%~dp0AIMonitor-win-x64.exe" --demo-community')
            } finally { $writer.Dispose() }
            $writer = [IO.StreamWriter]::new($archive.CreateEntry('Try-Submission.cmd').Open(), [Text.Encoding]::ASCII)
            try {
                $writer.WriteLine('@echo off')
                $writer.WriteLine('start "" "%~dp0AIMonitor-win-x64.exe" --demo-submission')
            } finally { $writer.Dispose() }
            foreach ($launcher in @(
                @{ Name = 'Try-Task-Results.cmd'; Mode = '--demo' }
                @{ Name = 'Try-Cloud.cmd'; Mode = '--demo-cloud' }
                @{ Name = 'Try-Review.cmd'; Mode = '--demo-review' }
                @{ Name = 'Review-Community.cmd'; Mode = '--review-center' }
            )) {
                $writer = [IO.StreamWriter]::new($archive.CreateEntry($launcher.Name).Open(), [Text.Encoding]::ASCII)
                try {
                    $writer.WriteLine('@echo off')
                    $writer.WriteLine('start "" "%~dp0AIMonitor-win-x64.exe" ' + $launcher.Mode)
                } finally { $writer.Dispose() }
            }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, (Join-Path $PSScriptRoot 'Publish-Community.ps1'), 'Publish-Community.ps1')
            $writer = [IO.StreamWriter]::new($archive.CreateEntry('Try-Update.cmd').Open(), [Text.Encoding]::ASCII)
            try {
                $writer.WriteLine('@echo off')
                $writer.WriteLine('start "" "%~dp0AIMonitor-win-x64.exe" --demo-gallery-update')
            } finally { $writer.Dispose() }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, (Join-Path $PSScriptRoot '../LICENSE'), 'LICENSE')
            foreach ($license in @('json-LICENSE','miniz-LICENSE','zstd-LICENSE')) {
                [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, (Join-Path $PSScriptRoot "vendor/$license"), "Licenses/$license.txt")
            }
        }
        foreach ($image in $images) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $image.FullName, "Preview/$($image.Name)")
        }
        $writer = [IO.StreamWriter]::new($archive.CreateEntry('SHA256SUMS.txt').Open(), [Text.Encoding]::ASCII)
        try { $writer.WriteLine("$hash  $name") } finally { $writer.Dispose() }
    } finally { $archive.Dispose() }

    $archive = [IO.Compression.ZipFile]::OpenRead("$stage.zip")
    try {
        $stream = $archive.GetEntry($name).Open()
        try { $actual = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash } finally { $stream.Dispose() }
        if ($actual -ne $hash) { throw 'ZIP executable checksum mismatch.' }
    } finally { $archive.Dispose() }

    # Keep the previous archive for rollback if Windows locks the executable during packaging.
    $hadZip = [IO.File]::Exists($zip)
    if ($hadZip) { [IO.File]::Replace("$stage.zip", $zip, "$stage.old.zip") }
    else { [IO.File]::Move("$stage.zip", $zip) }
    try {
        if ([IO.File]::Exists($exe)) { [IO.File]::Replace("$stage.exe", $exe, "$stage.old.exe") }
        else { [IO.File]::Move("$stage.exe", $exe) }
    } catch {
        if ($hadZip) { [IO.File]::Replace("$stage.old.zip", $zip, "$stage.zip") }
        else { [IO.File]::Move($zip, "$stage.zip") }
        throw
    }
    [IO.File]::Delete("$stage.old.zip")
    [IO.File]::Delete("$stage.old.exe")
    [pscustomobject]@{ Executable = $exe; Archive = $zip; SHA256 = $hash }
} finally {
    $lock.Dispose()
    [IO.File]::Delete("$stage.exe")
    [IO.File]::Delete("$stage.zip")
}
