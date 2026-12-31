param([string]$Assets = (Join-Path $PSScriptRoot '..\assets'), [switch]$PinProbeOnly)
$ErrorActionPreference='Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
$vs=& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -all -prerelease -products * -property installationPath | Where-Object { Test-Path "$_\VC\Tools\MSVC" } | Select-Object -First 1
if(!$vs){throw 'Install Visual Studio with Desktop development with C++.'}
$vc=(Get-ChildItem "$vs\VC\Tools\MSVC" -Directory | Where-Object {Test-Path "$($_.FullName)\bin\Hostx64\x64\cl.exe"} | Sort-Object Name -Descending | Select-Object -First 1).FullName
$kit=(Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots').KitsRoot10
$ver=(Get-ChildItem "$kit\Include" -Directory | Where-Object {Test-Path "$($_.FullName)\um\windows.h"} | Sort-Object Name -Descending | Select-Object -First 1).Name
$env:PATH="$vc\bin\Hostx64\x64;$kit\bin\$ver\x64;$env:PATH"
$env:INCLUDE="$vc\include;$kit\Include\$ver\ucrt;$kit\Include\$ver\shared;$kit\Include\$ver\um;$kit\Include\$ver\winrt"
$env:LIB="$vc\lib\x64;$kit\Lib\$ver\ucrt\x64;$kit\Lib\$ver\um\x64"
New-Item -ItemType Directory -Force -Path bin | Out-Null
$libs='user32.lib gdi32.lib kernel32.lib ole32.lib oleaut32.lib advapi32.lib shell32.lib shlwapi.lib comctl32.lib comdlg32.lib winhttp.lib winmm.lib bcrypt.lib d2d1.lib dwrite.lib windowscodecs.lib shcore.lib uiautomationcore.lib dwmapi.lib oleacc.lib'.Split(' ')
if ($PinProbeOnly) {
    cl.exe /nologo /utf-8 /bigobj /std:c++20 /Od /MT /EHsc /permissive- /W3 /Fobin\test_sidebar.obj /Febin\checkpins.exe test_sidebar.cpp bin\miniz.obj bin\miniz_tdef.obj bin\miniz_tinfl.obj bin\miniz_zip.obj bin\zstd.obj /link /MANIFEST:EMBED /SUBSYSTEM:CONSOLE $libs
    if ($LASTEXITCODE) {exit $LASTEXITCODE}
    return
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive=Join-Path $PSScriptRoot 'bin\creator.zip'
if(Test-Path -LiteralPath $archive){Remove-Item -LiteralPath $archive}
[IO.Compression.ZipFile]::CreateFromDirectory((Resolve-Path '..\creator-kit').Path,$archive)
rc.exe /nologo /i "$Assets" /fo bin\app.res app.rc
if($LASTEXITCODE){exit $LASTEXITCODE}
if (!(Test-Path bin\zstd.obj) -or (Get-Item vendor\zstddeclib.c).LastWriteTime -gt (Get-Item bin\zstd.obj).LastWriteTime) {
 cl.exe /nologo /c /MT /O2 /w /Fobin\zstd.obj vendor\zstddeclib.c
 if($LASTEXITCODE){exit $LASTEXITCODE}
}
cl.exe /nologo /c /MT /O2 /w /Fobin\ /DMINIZ_NO_ZLIB_APIS /DMINIZ_NO_STDIO vendor\miniz.c vendor\miniz_tdef.c vendor\miniz_tinfl.c vendor\miniz_zip.c
if($LASTEXITCODE){exit $LASTEXITCODE}
cl.exe /nologo /utf-8 /bigobj /std:c++20 /O2 /MT /EHsc /permissive- /W3 /Fobin\ /Febin\AIMonitor-win-x64.exe main.cpp bin\miniz.obj bin\miniz_tdef.obj bin\miniz_tinfl.obj bin\miniz_zip.obj bin\zstd.obj bin\app.res /link /MANIFEST:EMBED /MANIFESTINPUT:app.manifest /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT $libs
if($LASTEXITCODE){exit $LASTEXITCODE}
& dumpbin.exe /nologo /dependents bin\AIMonitor-win-x64.exe
Get-Item bin\AIMonitor-win-x64.exe | Format-List Length,FullName
} finally { Pop-Location }
