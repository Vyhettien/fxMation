# Build fxMation standard (direct-only) C++20 binaries into plugins/fxMation/bin/.
# Works on both Windows PowerShell 5.1 (powershell.exe) and PowerShell 7 (pwsh).
# Usage:
#   powershell.exe -NoProfile -ExecutionPolicy Bypass -File setup\build.ps1
#   ... -IfNeeded         skip compiling when bin\ is already present and newer than src\
#   ... -InstallCompiler  if neither llvm-mingw nor MSVC is installed, download portable llvm-mingw first
#   ... -Test             build + run <repo>\dev-tests (full repo only)
#   ... -Render           first redraw the face, parts & 20 LCD icons (src\render, all C++),
#                         embed them into face_data.h, then build; also builds bin\fxMation-inspect.exe
#   ... -Compiler auto|llvm-mingw|msvc
param(
    [switch]$Test,
    [switch]$Render,
    [switch]$IfNeeded,
    [switch]$InstallCompiler,
    [ValidateSet('auto', 'llvm-mingw', 'msvc')][string]$Compiler = 'auto'
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'toolchain.ps1')

$pluginRoot = Split-Path -Parent $PSScriptRoot
$srcRoot = Join-Path $pluginRoot 'src\mcp\fxMation'
$binOut = Join-Path $pluginRoot 'bin'
# MSVC object files (gitignored with the rest of src\mcp\fxMation\build).
$objRoot = Join-Path $srcRoot 'build\obj'

$skipCompile = $false
if ($IfNeeded -and (-not $Render)) {
    $status = Get-FxBinaryStatus $pluginRoot
    if ($status.Fresh) {
        if (-not $status.DashboardWebFresh) {
            & (Join-Path $binOut 'fxMation-dashboard.exe') --build-only --plugin $pluginRoot | Out-Null
            if ($LASTEXITCODE -ne 0) { throw 'fxMation-dashboard --build-only failed' }
            Write-Host 'refreshed dashboard\ web assets'
        }
        Write-Host 'binaries are up to date (skipped build)'
        $skipCompile = $true
    }
}

function Unlock-Target([string]$exe) {
    $old = "$exe.old"
    if (Test-Path $old) { Remove-Item $old -Force -ErrorAction SilentlyContinue }
    if (-not (Test-Path $exe)) { return }
    try {
        $fs = [System.IO.File]::OpenWrite($exe)
        $fs.Close()
    } catch {
        Move-Item $exe $old -Force
    }
}

$toolchain = $null
if (-not $skipCompile) {
    if ($InstallCompiler -and $Compiler -in 'auto', 'llvm-mingw') {
        $hasLlvm = Find-LlvmMingw 'x64'
        $hasMsvc = ($Compiler -eq 'auto') -and ((Find-VcVarsAll) -or (Get-Command 'cl.exe' -ErrorAction SilentlyContinue))
        if ((-not $hasLlvm) -and (-not $hasMsvc)) {
            Write-Host 'No C++ compiler found; installing portable llvm-mingw...'
            & (Join-Path $PSScriptRoot 'install-compiler.ps1')
            if ($LASTEXITCODE -ne 0) { throw 'install-compiler.ps1 failed' }
        }
    }

    $toolchain = Resolve-Toolchain -Compiler $Compiler
    Write-Host "compiler: $($toolchain.Kind) ($($toolchain.Path))"
    New-Item -ItemType Directory -Force $binOut | Out-Null

    $includes = @("$srcRoot\src", $srcRoot, "$srcRoot\third_party")

    function Build-Exe([string]$outDir, [string]$name, [string[]]$sources) {
        $exe = Join-Path $outDir "$name.exe"
        Unlock-Target $exe
        Write-Host "build $name.exe"
        Invoke-CxxBuild -Toolchain $toolchain -Output $exe -Sources $sources -Includes $includes -ObjDir (Join-Path $objRoot $name)
    }

    $common  = @(Get-ChildItem "$srcRoot\src\common\*.cpp"  | Sort-Object Name | ForEach-Object FullName)
    $mcpLib  = @(Get-ChildItem "$srcRoot\src\mcp\*.cpp"     | Where-Object Name -ne 'main.cpp' | Sort-Object Name | ForEach-Object FullName)
    $capture = @(Get-ChildItem "$srcRoot\src\capture\*.cpp" | Where-Object Name -ne 'cli.cpp'  | Sort-Object Name | ForEach-Object FullName)
    $renderSrc = Join-Path $pluginRoot 'src\render\src'

    if ($Render) {
        # The generator is standalone C++ (own TrueType reader, rasterizer and PNG encoder): it writes
        # src\render\img\..., src\render\iconsPreview.* and src\mcp\fxMation\src\capture\face_data.h.
        $gen = @(Get-ChildItem "$renderSrc\*.cpp" | Where-Object Name -ne 'inspect_face.cpp' | Sort-Object Name | ForEach-Object FullName)
        Build-Exe $binOut 'fxMation-render' $gen
        & (Join-Path $binOut 'fxMation-render.exe') --plugin $pluginRoot | Out-Null
        if ($LASTEXITCODE -ne 0) { throw 'fxMation-render failed' }
        Write-Host 'rendered face & icons, embedded into face_data.h'
    }

    Build-Exe $binOut 'fxMation-mcp'     ($common + $mcpLib + $capture + "$srcRoot\src\mcp\main.cpp")
    Build-Exe $binOut 'fxMation-capture' ($common + "$srcRoot\src\mcp\backend_direct.cpp" + "$srcRoot\src\mcp\config.cpp" + "$srcRoot\src\mcp\emulator_lock.cpp" + "$srcRoot\src\mcp\headless.cpp" + $capture + "$srcRoot\src\capture\cli.cpp")

    # Dashboard: rebuilds dashboard\ (render gallery + app page) and serves it as a local control panel
    # on 127.0.0.1. Links the whole core (Emulator tools, capture) plus src\dashboard.
    $dashSrc = Join-Path $pluginRoot 'src\dashboard'
    $dash    = @(Get-ChildItem "$dashSrc\*.cpp" | Sort-Object Name | ForEach-Object FullName)
    Build-Exe $binOut 'fxMation-dashboard' ($common + $mcpLib + $capture + $dash)

    # Windowless GUI launcher in dashboard\ (with the fxMation icon) so users can double-click it directly
    # instead of hunting inside bin\.
    $dashOut = Join-Path $pluginRoot 'dashboard'
    New-Item -ItemType Directory -Force $dashOut | Out-Null
    $launcherSrc = Join-Path $dashSrc 'launcher'
    $launcherExe = Join-Path $dashOut 'fxMationDashboard.exe'
    Unlock-Target $launcherExe
    Write-Host 'build dashboard\fxMationDashboard.exe'
    Invoke-CxxBuild -Toolchain $toolchain -Output $launcherExe `
        -Sources @((Join-Path $launcherSrc 'main.cpp')) `
        -Libs @('user32') `
        -ObjDir (Join-Path $objRoot 'fxMationDashboard') `
        -Gui -RcFile (Join-Path $launcherSrc 'launcher.rc')

    if ($Render) {
        # Built after embedding, so it inspects the new face: bin\fxMation-inspect.exe <vram.bin> <outdir>
        Build-Exe $binOut 'fxMation-inspect' ($common + $capture + "$renderSrc\png_encode.cpp" + "$renderSrc\inspect_face.cpp")
    }

    # Always keep dashboard\ web assets and render gallery in sync with src\dashboard\web\.
    $postStatus = Get-FxBinaryStatus $pluginRoot
    if ($Render -or (-not $postStatus.DashboardWebFresh)) {
        & (Join-Path $binOut 'fxMation-dashboard.exe') --build-only --plugin $pluginRoot | Out-Null
        if ($LASTEXITCODE -ne 0) { throw 'fxMation-dashboard --build-only failed' }
        Write-Host 'refreshed dashboard\ files'
    }
}

if ($Test) {
    # Tests are not part of the plugin; they live in <repo>\dev-tests.
    $runner = Join-Path (Split-Path -Parent (Split-Path -Parent $pluginRoot)) 'dev-tests\run-tests.ps1'
    if (-not (Test-Path $runner)) { throw "dev-tests not found ($runner); tests are only available in the full repository" }
    $shellExe = if ($PSVersionTable.PSEdition -eq 'Core') { 'pwsh' } else { 'powershell.exe' }
    $compArg = if ($toolchain) { $toolchain.Kind } else { $Compiler }
    & $shellExe -NoProfile -ExecutionPolicy Bypass -File $runner -SkipBuild -Compiler $compArg
    exit $LASTEXITCODE
}
