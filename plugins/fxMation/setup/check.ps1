# Check fxMation standard plugin prerequisites (read-only, no Administrator required).
# Works on both Windows PowerShell 5.1 (powershell.exe) and PowerShell 7 (pwsh).
$ErrorActionPreference = 'SilentlyContinue'
$pluginRoot = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'toolchain.ps1')

$mcpExe = Join-Path $pluginRoot 'bin\fxMation-mcp.exe'
$dashExe = Join-Path $pluginRoot 'bin\fxMation-dashboard.exe'
$binStatus = Get-FxBinaryStatus $pluginRoot

if (Test-Path -LiteralPath $mcpExe) {
    & $mcpExe --check
    $code = $LASTEXITCODE
    Write-Host "fxMation-dashboard   : $(if (Test-Path -LiteralPath $dashExe) { 'OK' } else { 'MISSING (run setup\build.ps1)' })"
    Write-Host "Binaries up to date  : $(if ($binStatus.Fresh) { 'OK' } else { 'OUTDATED (' + $binStatus.StaleReason + '; run setup\build.ps1)' })"
    exit $code
}

$capExe = Join-Path $pluginRoot 'bin\fxMation-capture.exe'
$emuDir = if ($env:FX_EMULATOR_DIR) { $env:FX_EMULATOR_DIR } else { 'C:\Program Files (x86)\CASIO\ClassWiz Emulator Subscription\fx-580VN X Emulator' }
$emuExe = Join-Path $emuDir 'fx-580VN X Emulator.exe'
$emuProc = Get-Process -Name 'fx-580VN X Emulator' -ErrorAction SilentlyContinue

$ffmpeg = $null
if ($env:FX_FFMPEG -and (Test-Path $env:FX_FFMPEG)) { $ffmpeg = $env:FX_FFMPEG }
if (-not $ffmpeg) { $ffmpeg = (Get-Command ffmpeg -ErrorAction SilentlyContinue).Source }
if (-not $ffmpeg -and (Test-Path "$env:USERPROFILE\tools")) {
    $ffmpeg = Get-ChildItem "$env:USERPROFILE\tools\ffmpeg-*" -Recurse -Filter 'ffmpeg.exe' -ErrorAction SilentlyContinue |
        Select-Object -First 1 -ExpandProperty FullName
}

# Compilers: only needed to build from source; either one is enough (setup\build.ps1 -InstallCompiler downloads llvm-mingw).
$cxx64 = Find-LlvmMingw
$vcvars = Find-VcVarsAll

Write-Host "fxMation-mcp.exe     : MISSING (run setup\build.ps1)"
Write-Host "fxMation-capture.exe : $(if (Test-Path -LiteralPath $capExe) { 'OK' } else { 'MISSING (run setup\build.ps1)' })"
Write-Host "fxMation-dashboard   : $(if (Test-Path -LiteralPath $dashExe) { 'OK' } else { 'MISSING (run setup\build.ps1)' })"
Write-Host "Binaries up to date  : MISSING ($($binStatus.StaleReason))"
Write-Host "Emulator installed   : $(if (Test-Path -LiteralPath $emuExe) { 'OK' } else { 'NOT FOUND at default path' })"
Write-Host "Emulator running     : $(if ($emuProc) { 'YES (PID ' + $emuProc.Id + ')' } else { 'NO (start Emulator or use --launch)' })"
Write-Host "ffmpeg (for MP4)     : $(if ($ffmpeg) { 'OK (' + $ffmpeg + ')' } else { 'NOT FOUND (optional; GIF/PNG still work)' })"
Write-Host "llvm-mingw (builder) : $(if ($cxx64) { 'OK (' + $cxx64 + ')' } else { 'NOT FOUND (run setup\build.ps1 -InstallCompiler to auto-install)' })"
Write-Host "MSVC (builder)       : $(if ($vcvars) { 'OK (' + (Split-Path (Split-Path (Split-Path (Split-Path $vcvars)))) + ')' } else { 'NOT FOUND (optional; llvm-mingw or MSVC is enough)' })"
