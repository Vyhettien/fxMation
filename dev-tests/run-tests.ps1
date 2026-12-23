# Build the fxMation plugin binaries, then compile and run all C++ tests in dev-tests/tests.
# Tests live here (not in the plugin) so the distributed plugin ships no test code.
# Usage:
#   pwsh -NoProfile -File dev-tests\run-tests.ps1             build plugin + run all tests
#   pwsh -NoProfile -File dev-tests\run-tests.ps1 -SkipBuild  reuse existing plugins\fxMation\bin
#   -Compiler auto|llvm-mingw|msvc                           compiler for the plugin and the tests (default auto)
param([switch]$SkipBuild, [ValidateSet('auto', 'llvm-mingw', 'msvc')][string]$Compiler = 'auto')
$ErrorActionPreference = 'Stop'

$repoRoot   = Split-Path -Parent $PSScriptRoot
$pluginRoot = Join-Path $repoRoot 'plugins\fxMation'
$srcRoot    = Join-Path $pluginRoot 'src\mcp\fxMation'
$binDir     = Join-Path $pluginRoot 'bin'
$testOut    = Join-Path $PSScriptRoot 'build'

# Same compiler discovery and invocation as the plugin's build.ps1.
. (Join-Path $pluginRoot 'setup\toolchain.ps1')

if (-not $SkipBuild) {
    & pwsh -NoProfile -File (Join-Path $pluginRoot 'setup\build.ps1') -Compiler $Compiler
    if ($LASTEXITCODE -ne 0) { throw 'plugin build failed' }
}

$toolchain = Resolve-Toolchain -Compiler $Compiler
Write-Host "compiler: $($toolchain.Kind) ($($toolchain.Path))"
New-Item -ItemType Directory -Force $testOut | Out-Null

# "tests/check.h" resolves via -I dev-tests; plugin headers via -I src.
$includes = @("$srcRoot\src", $srcRoot, "$srcRoot\third_party", $PSScriptRoot)

$common  = @(Get-ChildItem "$srcRoot\src\common\*.cpp"  | Sort-Object Name | ForEach-Object FullName)
$mcpLib  = @(Get-ChildItem "$srcRoot\src\mcp\*.cpp"     | Where-Object Name -ne 'main.cpp' | Sort-Object Name | ForEach-Object FullName)
$capture = @(Get-ChildItem "$srcRoot\src\capture\*.cpp" | Where-Object Name -ne 'cli.cpp'  | Sort-Object Name | ForEach-Object FullName)
# Face & icon generator (src\render\src) without its two programs; linked into test_render only.
$renderSrc = Join-Path $pluginRoot 'src\render\src'
$render  = @(Get-ChildItem "$renderSrc\*.cpp" | Where-Object Name -notin 'main.cpp', 'inspect_face.cpp' | Sort-Object Name | ForEach-Object FullName)
# Dashboard (src\dashboard: gallery builder, HTTP server, auth, state, routes) without its program;
# linked into test_dashboard* and test_http.
$dashSrc = Join-Path $pluginRoot 'src\dashboard'
$dash    = @(Get-ChildItem "$dashSrc\*.cpp" | Where-Object Name -ne 'main.cpp' | Sort-Object Name | ForEach-Object FullName)

$prevBinDir = $env:FXMATION_BIN_DIR
$env:FXMATION_BIN_DIR = $binDir
$failed = 0
try {
    foreach ($t in (Get-ChildItem "$PSScriptRoot\tests\test_*.cpp" | Sort-Object Name)) {
        $exe = Join-Path $testOut "$($t.BaseName).exe"
        Write-Host "build $($t.BaseName).exe"
        $extra = if ($t.BaseName -eq 'test_render') { @{ Inc = @($renderSrc); Src = $render } }
            elseif ($t.BaseName -like 'test_dashboard*' -or $t.BaseName -eq 'test_http') { @{ Inc = @($dashSrc); Src = $dash } }
            else { @{ Inc = @(); Src = @() } }
        Invoke-CxxBuild -Toolchain $toolchain -Output $exe -Includes ($includes + $extra.Inc) `
            -Sources ($common + $mcpLib + $capture + $extra.Src + $t.FullName) -ObjDir (Join-Path $testOut "obj\$($t.BaseName)")
        Write-Host "run   $($t.BaseName)"
        # Tests read tests/fixtures/... relative to the working directory.
        Push-Location $PSScriptRoot
        try { & $exe; $code = $LASTEXITCODE } finally { Pop-Location }
        if ($code -ne 0) { $failed++; Write-Host "FAIL  $($t.BaseName) (exit $code)" -ForegroundColor Red }
    }
} finally {
    $env:FXMATION_BIN_DIR = $prevBinDir
}
$parity = Join-Path $PSScriptRoot 'tests\parity_check.py'
if ((Test-Path $parity) -and (Get-Command python -ErrorAction SilentlyContinue)) {
    Write-Host 'run   parity_check'
    & python $parity
    if ($LASTEXITCODE -ne 0) { $failed++; Write-Host "FAIL  parity_check (exit $LASTEXITCODE)" -ForegroundColor Red }
}
if ($failed) { Write-Host "$failed test(s) failed" -ForegroundColor Red; exit 1 }
Write-Host 'all tests passed' -ForegroundColor Green
