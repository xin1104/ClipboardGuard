param(
    [switch]$RebuildIcon
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

if ($RebuildIcon -or -not (Test-Path "$root\Assets\app.ico")) {
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$root\Assets\GenerateIcon.ps1"
    if ($LASTEXITCODE -ne 0) { throw "Failed to generate app.ico" }
}

# 1. 自动定位 Visual Studio MSVC 工具链
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    throw "vswhere.exe not found. Please install Visual Studio 2022/2026 Build Tools (Desktop development with C++)."
}
$vsInstall = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
if (-not $vsInstall) {
    $vsInstall = (& $vswhere -latest -products * -property installationPath | Select-Object -First 1)
}
$msvcRoot = Get-ChildItem "$vsInstall\VC\Tools\MSVC" -Directory -ErrorAction SilentlyContinue | Sort-Object Name -Descending | Select-Object -First 1
if (-not $msvcRoot) {
    throw "MSVC compiler toolchain not found under $vsInstall"
}
$clExe = Join-Path $msvcRoot.FullName "bin\Hostx64\x64\cl.exe"
$msvcInc = Join-Path $msvcRoot.FullName "include"
$msvcLib = Join-Path $msvcRoot.FullName "lib\x64"

# 2. 自动定位 Windows 10/11 SDK（兼容 C:\ 或 D:\ 安装路径）
$kitsRoot = $null
foreach ($regPath in @(
    "HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows Kits\Installed Roots",
    "HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots"
)) {
    $val = (Get-ItemProperty $regPath -Name "KitsRoot10" -ErrorAction SilentlyContinue).KitsRoot10
    if ($val -and (Test-Path $val)) {
        $kitsRoot = $val.TrimEnd('\')
        break
    }
}
if (-not $kitsRoot) {
    throw "Windows 10/11 SDK (KitsRoot10) not found."
}

$sdkVerDir = Get-ChildItem "$kitsRoot\Include" -Directory -ErrorAction SilentlyContinue |
    Where-Object { Test-Path (Join-Path $_.FullName "um\windows.h") } |
    Sort-Object Name -Descending | Select-Object -First 1
if (-not $sdkVerDir) {
    throw "No valid Windows SDK version with windows.h found under $kitsRoot\Include"
}
$sdkVer = $sdkVerDir.Name
$rcExe = "$kitsRoot\bin\$sdkVer\x64\rc.exe"
if (-not (Test-Path $rcExe)) {
    $rcExe = (Get-ChildItem "$kitsRoot\bin" -Recurse -Filter "rc.exe" | Where-Object { $_.FullName -match '\\x64\\' } | Sort-Object FullName -Descending | Select-Object -First 1).FullName
}

$env:INCLUDE = @(
    $msvcInc,
    "$kitsRoot\Include\$sdkVer\ucrt",
    "$kitsRoot\Include\$sdkVer\um",
    "$kitsRoot\Include\$sdkVer\shared",
    "$kitsRoot\Include\$sdkVer\winrt",
    "$kitsRoot\Include\$sdkVer\cppwinrt"
) -join ";"

$env:LIB = @(
    $msvcLib,
    "$kitsRoot\Lib\$sdkVer\ucrt\x64",
    "$kitsRoot\Lib\$sdkVer\um\x64"
) -join ";"

$env:PATH = "$(Split-Path $clExe);$(Split-Path $rcExe);$env:PATH"

$buildDir = Join-Path $root "build"
$distDir = Join-Path $root "dist"
New-Item -ItemType Directory -Force -Path $buildDir, $distDir | Out-Null

Write-Host "Using MSVC $($msvcRoot.Name) + Windows SDK $sdkVer"
Write-Host "Compiling resources..."
& $rcExe /nologo /fo "$buildDir\app.res" "$root\src\app.rc"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$sources = Get-ChildItem "$root\src\*.cpp" | ForEach-Object { $_.FullName }
$outExe = Join-Path $distDir "ClipboardGuard.exe"

Write-Host "Compiling & linking native single-file ClipboardGuard.exe..."
$clArgs = @(
    "/nologo",
    "/std:c++20",
    "/utf-8",
    "/W4",
    "/O1",
    "/Os",
    "/GL",
    "/Gy",
    "/Gw",
    "/GR-",
    "/EHsc",
    "/MT",
    "/DNDEBUG",
    "/DUNICODE",
    "/D_UNICODE",
    "/Fo$buildDir\",
    "/Fe:$outExe"
) + $sources + @(
    "$buildDir\app.res",
    "/link",
    "/NOLOGO",
    "/LTCG",
    "/OPT:REF",
    "/OPT:ICF",
    "/SUBSYSTEM:WINDOWS",
    "user32.lib",
    "gdi32.lib",
    "gdiplus.lib",
    "shell32.lib",
    "advapi32.lib",
    "comctl32.lib",
    "dwmapi.lib",
    "ole32.lib",
    "psapi.lib"
)

& $clExe @clArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$fi = Get-Item $outExe
Write-Host ("Build succeeded: {0} ({1:N0} bytes / {2:N1} KB, Version {3})" -f $fi.FullName, $fi.Length, ($fi.Length / 1KB), $fi.VersionInfo.FileVersion)
