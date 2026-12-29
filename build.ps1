$ErrorActionPreference = "Stop"

$Root    = Split-Path -Parent $MyInvocation.MyCommand.Path
$DistDir = Join-Path $Root "dist"
$ObjDir  = Join-Path $Root "build_obj"
$ModsDir = Join-Path $env:LOCALAPPDATA "VODKA\mods"

New-Item -ItemType Directory -Force -Path $DistDir | Out-Null
New-Item -ItemType Directory -Force -Path $ObjDir  | Out-Null

$Vcvars = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if (-not (Test-Path $Vcvars)) {
    throw "vcvars64.bat not found at $Vcvars"
}

$SrcMain = Join-Path $Root "src\hd_main.cpp"
$OutAsi  = Join-Path $DistDir "horizon_drift.asi"
$OutToml = Join-Path $DistDir "horizon_drift.toml"

Write-Host "[Horizon Drift] Compiling x64 C++20 .asi..." -ForegroundColor Cyan

$cmd = "`"$Vcvars`" >nul && cl.exe /nologo /O2 /MT /std:c++20 /EHsc /W4 /wd4100 /wd4201 /DUNICODE /D_UNICODE /LD `"$SrcMain`" /Fo`"$ObjDir\\`" /Fe:`"$OutAsi`" /link /OPT:REF /OPT:ICF user32.lib psapi.lib d2d1.lib dwrite.lib windowscodecs.lib ole32.lib winmm.lib"
cmd.exe /c $cmd
if ($LASTEXITCODE -ne 0) {
    throw "Compilation failed with exit code $LASTEXITCODE"
}

Copy-Item -Force (Join-Path $Root "horizon_drift.toml") $OutToml

Write-Host "[Horizon Drift] Built: $OutAsi" -ForegroundColor Green
if (Test-Path $ModsDir) {
    Copy-Item -Force $OutAsi  (Join-Path $ModsDir "horizon_drift.asi")
    Copy-Item -Force $OutToml (Join-Path $ModsDir "horizon_drift.toml")
    Write-Host "[Horizon Drift] Deployed to $ModsDir" -ForegroundColor Green
}
