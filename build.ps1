# Builds switchkit.dll against the OBS Studio installed on this PC.
#   .\build.ps1            build (Release)
#   .\build.ps1 -Install   build, then copy into %ProgramData%\obs-studio\plugins\switchkit
#   .\build.ps1 -Package   build, then make dist\SwitchKit-<ver>-windows-x64.zip
param(
    [switch]$Install,
    [switch]$Package,
    [string]$ObsDir = "C:\Program Files\obs-studio"
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$deps = Join-Path $root "deps"

# --- toolchain -------------------------------------------------------------
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "Visual Studio 2022 (C++ build tools) not found." }
$msvc = Get-ChildItem "$vs\VC\Tools\MSVC" | Sort-Object Name -Descending | Select-Object -First 1
$bin = "$($msvc.FullName)\bin\Hostx64\x64"
$cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $cmake)) { $cmake = (Get-Command cmake -ErrorAction Stop).Source }

# --- OBS headers -----------------------------------------------------------
$obsExe = "$ObsDir\bin\64bit\obs64.exe"
$obsVer = (Get-Item $obsExe).VersionInfo.ProductVersion.Trim()
$src = Join-Path $deps "obs-studio"
if (-not (Test-Path "$src\libobs\obs.h")) {
    git clone --depth 1 --branch $obsVer --filter=blob:none --sparse https://github.com/obsproject/obs-studio.git $src
    git -C $src sparse-checkout set libobs frontend/api
}

# --- generated obsconfig.h -------------------------------------------------
$gen = Join-Path $deps "gen"
New-Item -ItemType Directory -Force $gen | Out-Null
@"
#pragma once
#define OBS_DATA_PATH "../../data"
#define OBS_PLUGIN_PATH "../../obs-plugins/64bit"
#define OBS_PLUGIN_DESTINATION "obs-plugins/64bit"
#define OBS_RELEASE_CANDIDATE 0
#define OBS_BETA 0
"@ | Set-Content -Encoding ascii "$gen\obsconfig.h"

# --- import libs from the installed DLLs -----------------------------------
$implib = Join-Path $deps "implib"
New-Item -ItemType Directory -Force $implib | Out-Null
foreach ($dll in "obs", "obs-frontend-api") {
    $path = "$ObsDir\bin\64bit\$dll.dll"
    $exports = & "$bin\dumpbin.exe" /nologo /exports $path |
        Where-Object { $_ -match '^\s+\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)' } |
        ForEach-Object { $Matches[1] }
    if (-not $exports) { throw "No exports read from $path" }
    $def = "$implib\$dll.def"
    (@("LIBRARY `"$dll.dll`"", "EXPORTS") + ($exports | ForEach-Object { "    $_" })) |
        Set-Content -Encoding ascii $def
    & "$bin\lib.exe" /nologo /def:$def /machine:x64 /out:"$implib\$dll.lib" | Out-Null
    if ($LASTEXITCODE) { throw "lib.exe failed for $dll" }
}

# --- Qt (official obs-deps build matching OBS) -----------------------------
$qt = Join-Path $deps "qt6"
if (-not (Test-Path "$qt\lib\cmake\Qt6")) {
    throw "Qt6 deps missing: extract windows-deps-qt6-<date>-x64.zip from github.com/obsproject/obs-deps/releases into $qt"
}

# --- build -----------------------------------------------------------------
$build = Join-Path $root "build"
& $cmake -S $root -B $build -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$qt"
if ($LASTEXITCODE) { throw "cmake configure failed" }
& $cmake --build $build --config Release
if ($LASTEXITCODE) { throw "build failed" }
$dllOut = "$build\Release\switchkit.dll"
Write-Host "Built $dllOut"

# --- layout: <plugin>\bin\64bit\switchkit.dll -------------------------------
$stage = Join-Path $root "dist\switchkit"
Remove-Item -Recurse -Force $stage -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$stage\bin\64bit", "$stage\data" | Out-Null
Copy-Item $dllOut "$stage\bin\64bit\"
Copy-Item "$root\README.md" "$stage\data\" -ErrorAction SilentlyContinue

if ($Install) {
    $dest = "$env:ProgramData\obs-studio\plugins\switchkit"
    New-Item -ItemType Directory -Force $dest | Out-Null
    Copy-Item -Recurse -Force "$stage\*" $dest
    Write-Host "Installed to $dest (restart OBS)"
}

if ($Package) {
    $ver = (Select-String -Path "$root\CMakeLists.txt" -Pattern 'VERSION (\d+\.\d+\.\d+) LANGUAGES').Matches[0].Groups[1].Value
    $zip = Join-Path $root "dist\SwitchKit-$ver-windows-x64.zip"
    Remove-Item $zip -ErrorAction SilentlyContinue
    Copy-Item "$root\install.ps1" "$root\dist\" -Force
    Compress-Archive -Path $stage, "$root\dist\install.ps1" -DestinationPath $zip
    Write-Host "Packaged $zip"
}
