# Run after native/build.ps1. PreviewDir is an optional --self-test output directory.
param([string]$PreviewDir)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem

$bin = Join-Path $PSScriptRoot 'bin'
$name = 'AIMonitor-win-x64.exe'
$source = Get-Item -LiteralPath (Join-Path $bin $name)
$docs = Get-Item -LiteralPath (Join-Path $PSScriptRoot 'TOKENBAR.zh-TW.md')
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
