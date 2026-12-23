# Compiler discovery and invocation shared by setup\build.ps1, setup\check.ps1 and dev-tests\run-tests.ps1.
# Dot-source it:  . (Join-Path $PSScriptRoot 'toolchain.ps1')
#
# Two toolchains build the same sources:
#   llvm-mingw  x86_64-w64-mingw32-clang++.exe   from $env:LLVM_MINGW, PATH, or %USERPROFILE%\tools\llvm-mingw-*
#   msvc        cl.exe                           from a Developer shell (cl.exe on PATH), or the newest
#                                                Visual Studio / Build Tools with the C++ x64/x86 tools (vswhere)
# -Compiler auto picks llvm-mingw first, then MSVC, so machines that build today keep the same compiler.

# windowscodecs: WIC's IID_IWICImagingFactory (llvm-mingw also resolves it from its uuid library).
# ws2_32, bcrypt: the dashboard's loopback HTTP server and its random session token.
$script:FxLibs = @('user32', 'gdi32', 'psapi', 'winmm', 'shell32', 'ole32', 'windowscodecs', 'ws2_32', 'bcrypt')

# llvm-mingw's clang++ for the given architecture, or $null.
function Find-LlvmMingw([ValidateSet('x64', 'x86')][string]$Arch = 'x64') {
    $exeName = if ($Arch -eq 'x64') { 'x86_64-w64-mingw32-clang++.exe' } else { 'i686-w64-mingw32-clang++.exe' }
    if ($env:LLVM_MINGW) {
        $cand = Join-Path $env:LLVM_MINGW "bin\$exeName"
        if (Test-Path $cand) { return $cand }
    }
    $onPath = Get-Command $exeName -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }
    $toolsDir = Join-Path $env:USERPROFILE 'tools'
    if (Test-Path $toolsDir) {
        return Get-ChildItem $toolsDir -Directory -Filter 'llvm-mingw-*' -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending |
            ForEach-Object { Join-Path $_.FullName "bin\$exeName" } |
            Where-Object { Test-Path $_ } |
            Select-Object -First 1
    }
    return $null
}

# Visual Studio's vcvarsall.bat for the newest install with the C++ x64/x86 tools, or $null.
function Find-VcVarsAll {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { return $null }
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath 2>$null | Select-Object -First 1
    if (-not $vsPath) { return $null }
    $bat = Join-Path $vsPath 'VC\Auxiliary\Build\vcvarsall.bat'
    if (Test-Path $bat) { return $bat }
    return $null
}

# The environment vcvarsall.bat sets up for $Arch, as a hashtable (PATH, INCLUDE, LIB, LIBPATH, ...).
function Get-MsvcEnv([string]$VcVarsAll, [ValidateSet('x64', 'x86')][string]$Arch) {
    # Host is x64; 'x64' = native x64 tools, 'x64_x86' = x64-hosted tools targeting x86.
    $target = if ($Arch -eq 'x64') { 'x64' } else { 'x64_x86' }
    # A small .cmd file: PowerShell's quoting of a cmd.exe /c line with a quoted path breaks on spaces.
    $cmdFile = Join-Path ([IO.Path]::GetTempPath()) "fxmation-vcvars-$PID-$target.cmd"
    Set-Content -Path $cmdFile -Encoding ascii -Value "@call `"$VcVarsAll`" $target >nul 2>&1 && set"
    try {
        $lines = & cmd.exe /d /c $cmdFile
        $code = $LASTEXITCODE
    } finally {
        Remove-Item $cmdFile -Force -ErrorAction SilentlyContinue
    }
    if ($code -ne 0) { throw "vcvarsall.bat $target failed ($VcVarsAll)" }
    $vars = @{}
    foreach ($line in $lines) {
        if ($line -match '^([^=]+)=(.*)$') { $vars[$Matches[1]] = $Matches[2] }
    }
    if (-not $vars['VCToolsInstallDir']) { throw "vcvarsall.bat $target set up no MSVC environment ($VcVarsAll)" }
    return $vars
}

# MSVC for $Arch as @{ Path = cl.exe; Env = hashtable or $null (use the current environment) }, or $null.
function Find-Msvc([ValidateSet('x64', 'x86')][string]$Arch = 'x64') {
    # A Developer shell for the same architecture: use its environment as it is.
    $cl = Get-Command 'cl.exe' -ErrorAction SilentlyContinue
    if ($cl -and $env:VSCMD_ARG_TGT_ARCH -eq $Arch) { return @{ Path = $cl.Source; Env = $null } }
    $bat = Find-VcVarsAll
    if (-not $bat) { return $null }
    $vars = Get-MsvcEnv $bat $Arch
    $hostDir = if ($Arch -eq 'x64') { 'bin\Hostx64\x64' } else { 'bin\Hostx64\x86' }
    return @{ Path = (Join-Path $vars['VCToolsInstallDir'] "$hostDir\cl.exe"); Env = $vars }
}

# The compiler to use: @{ Kind = 'llvm-mingw'|'msvc'; Arch; Path; Env }. Throws when none is found.
function Resolve-Toolchain {
    param(
        [ValidateSet('auto', 'llvm-mingw', 'msvc')][string]$Compiler = 'auto',
        [ValidateSet('x64', 'x86')][string]$Arch = 'x64'
    )
    if ($Compiler -in 'auto', 'llvm-mingw') {
        $clang = Find-LlvmMingw $Arch
        if ($clang) { return @{ Kind = 'llvm-mingw'; Arch = $Arch; Path = $clang; Env = $null } }
        if ($Compiler -eq 'llvm-mingw') {
            throw "llvm-mingw not found (set `$env:LLVM_MINGW, add its bin folder to PATH, or install under %USERPROFILE%\tools\llvm-mingw-*)"
        }
    }
    $msvc = Find-Msvc $Arch
    if ($msvc) { return @{ Kind = 'msvc'; Arch = $Arch; Path = $msvc.Path; Env = $msvc.Env } }
    if ($Compiler -eq 'msvc') {
        throw 'MSVC not found (install Visual Studio or Build Tools with "Desktop development with C++", or run from a Developer PowerShell)'
    }
    throw 'no C++ compiler found: install llvm-mingw (%USERPROFILE%\tools\llvm-mingw-*) or Visual Studio Build Tools with "Desktop development with C++"'
}

# Compile and link $Sources into $Output (an .exe, or a .dll with -Dll).
#   Includes  include folders          Libs     Windows import libraries by bare name (default: $script:FxLibs)
#   ObjDir    MSVC object files go here (one folder per output, so same-named sources never collide)
#   DefFile   module-definition file for a DLL's exports
function Invoke-CxxBuild {
    param(
        [Parameter(Mandatory)][hashtable]$Toolchain,
        [Parameter(Mandatory)][string]$Output,
        [Parameter(Mandatory)][string[]]$Sources,
        [string[]]$Includes = @(),
        [string[]]$Libs = $script:FxLibs,
        [string]$ObjDir,
        [switch]$Dll,
        [switch]$Gui,
        [string]$RcFile,
        [string]$DefFile
    )
    if ($Toolchain.Kind -eq 'llvm-mingw') {
        $flags = @('-std=c++20', '-O2', '-Wall', '-Wextra', '-static', '-DUNICODE', '-D_UNICODE') +
            @($Includes | ForEach-Object { "-I$_" })
        if ($Dll) { $flags += '-shared' }
        if ($Gui) { $flags += @('-mwindows', '-municode') }
        $resObj = $null
        if ($RcFile) {
            $windresName = if ($Toolchain.Arch -eq 'x64') { 'x86_64-w64-mingw32-windres.exe' } else { 'i686-w64-mingw32-windres.exe' }
            $windres = Join-Path (Split-Path -Parent $Toolchain.Path) $windresName
            if (-not (Test-Path $windres)) { throw "windres not found: $windres" }
            if (-not $ObjDir) { $ObjDir = Join-Path ([IO.Path]::GetTempPath()) "fxmation-rc-$PID" }
            New-Item -ItemType Directory -Force $ObjDir | Out-Null
            $resObj = Join-Path $ObjDir ([IO.Path]::GetFileNameWithoutExtension($RcFile) + '.res.o')
            & $windres -I (Split-Path -Parent $RcFile) $RcFile -O coff -o $resObj
            if ($LASTEXITCODE -ne 0) { throw "windres failed: $(Split-Path -Leaf $RcFile)" }
        }
        $inputs = @($Sources) + @($resObj | Where-Object { $_ }) + @($DefFile | Where-Object { $_ })
        # --kill-at: stdcall exports keep their plain names (as the .def file lists them).
        $linkFlags = @($Libs | ForEach-Object { "-l$_" }) + @(if ($Dll) { '-Wl,--kill-at' })
        & $Toolchain.Path @flags @inputs -o $Output @linkFlags
        if ($LASTEXITCODE -ne 0) { throw "compile failed: $(Split-Path -Leaf $Output)" }
        return
    }

    # MSVC: objects go to their own folder, so two sources with one file name would overwrite each other.
    $dupes = @($Sources | Group-Object { [IO.Path]::GetFileNameWithoutExtension($_) } | Where-Object Count -gt 1)
    if ($dupes) { throw "MSVC build of $(Split-Path -Leaf $Output): same-named sources $($dupes.Name -join ', ')" }
    if (-not $ObjDir) { throw 'Invoke-CxxBuild: -ObjDir is required for MSVC' }
    New-Item -ItemType Directory -Force $ObjDir | Out-Null
    # /MT: static C runtime (like -static), so the binaries run on machines without the VC++ redistributable.
    # /utf-8: sources hold UTF-8 text. _CRT_SECURE_NO_WARNINGS: the code uses the standard C functions on purpose.
    # NOMINMAX: MSVC's windows.h otherwise defines min/max macros that break std::min/std::max.
    $flags = @('/nologo', '/std:c++20', '/O2', '/W4', '/EHsc', '/utf-8', '/MT', '/permissive-', '/Zc:__cplusplus',
        '/DUNICODE', '/D_UNICODE', '/DNOMINMAX', '/D_CRT_SECURE_NO_WARNINGS') +
        @($Includes | ForEach-Object { "/I$_" }) +
        @("/Fo$ObjDir\", "/Fe$Output")
    if ($Dll) { $flags += '/LD' }
    $linkFlags = @('/link', '/NOLOGO') + @($Libs | ForEach-Object { "$_.lib" })
    if ($Gui) { $linkFlags += @('/SUBSYSTEM:WINDOWS', '/ENTRY:wWinMainCRTStartup') }
    if ($DefFile) { $linkFlags += "/DEF:$DefFile" }
    # Keep the import library and export file of a DLL out of the output folder.
    if ($Dll) { $linkFlags += "/IMPLIB:$(Join-Path $ObjDir ([IO.Path]::GetFileNameWithoutExtension($Output) + '.lib'))" }

    # Run cl.exe (and rc.exe if -RcFile is set) with the vcvarsall environment, then put the caller's environment back.
    $saved = @{}
    if ($Toolchain.Env) {
        foreach ($k in $Toolchain.Env.Keys) {
            $saved[$k] = [Environment]::GetEnvironmentVariable($k)
            [Environment]::SetEnvironmentVariable($k, $Toolchain.Env[$k])
        }
    }
    try {
        $inputs = @($Sources)
        if ($RcFile) {
            $resFile = Join-Path $ObjDir ([IO.Path]::GetFileNameWithoutExtension($RcFile) + '.res')
            & rc.exe /nologo /i (Split-Path -Parent $RcFile) /fo $resFile $RcFile
            if ($LASTEXITCODE -ne 0) { throw "rc.exe failed: $(Split-Path -Leaf $RcFile)" }
            $inputs += $resFile
        }
        & $Toolchain.Path @flags @inputs @linkFlags
        $code = $LASTEXITCODE
    } finally {
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
    if ($code -ne 0) { throw "compile failed: $(Split-Path -Leaf $Output)" }
}


# Inspect whether all 4 compiled binaries exist and are at least as new as the C++ sources,
# and whether dashboard\ web assets are up to date with src\dashboard\web\.
function Get-FxBinaryStatus([string]$PluginRoot) {
    $required = @(
        'bin\fxMation-mcp.exe',
        'bin\fxMation-capture.exe',
        'bin\fxMation-dashboard.exe',
        'dashboard\fxMationDashboard.exe'
    )
    $missing = @()
    $oldestBin = [DateTime]::MaxValue
    foreach ($rel in $required) {
        $full = Join-Path $PluginRoot $rel
        if (-not (Test-Path -LiteralPath $full)) {
            $missing += $rel
        } else {
            $t = (Get-Item -LiteralPath $full).LastWriteTimeUtc
            if ($t -lt $oldestBin) { $oldestBin = $t }
        }
    }

    $newestSrc = [DateTime]::MinValue
    $newestSrcPath = ''
    $srcDirs = @(
        (Join-Path $PluginRoot 'src\mcp\fxMation\src'),
        (Join-Path $PluginRoot 'src\dashboard')
    )
    foreach ($dir in $srcDirs) {
        if (-not (Test-Path -LiteralPath $dir)) { continue }
        $files = Get-ChildItem -LiteralPath $dir -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object {
                ($_.Extension -in '.cpp', '.h', '.inc', '.rc') -and
                ($_.FullName -notmatch '\\src\\dashboard\\web\\')
            }
        foreach ($f in $files) {
            if ($f.LastWriteTimeUtc -gt $newestSrc) {
                $newestSrc = $f.LastWriteTimeUtc
                $newestSrcPath = $f.FullName
            }
        }
    }

    $allPresent = ($missing.Count -eq 0)
    $staleReason = ''
    $fresh = $false
    if (-not $allPresent) {
        $staleReason = 'missing: ' + ($missing -join ', ')
    } elseif ($newestSrc -gt $oldestBin.AddSeconds(2)) {
        $relSrc = $newestSrcPath.Substring($PluginRoot.Length).TrimStart('\')
        $staleReason = "$relSrc is newer than built binaries"
    } else {
        $fresh = $true
    }

    # Check dashboard\ static web assets against src\dashboard\web\
    $dashApp = Join-Path $PluginRoot 'dashboard\app.html'
    $dashIdx = Join-Path $PluginRoot 'dashboard\index.html'
    $webFresh = $false
    if ((Test-Path -LiteralPath $dashApp) -and (Test-Path -LiteralPath $dashIdx)) {
        $dashTime = (Get-Item -LiteralPath $dashApp).LastWriteTimeUtc
        $webDir = Join-Path $PluginRoot 'src\dashboard\web'
        $newestWeb = [DateTime]::MinValue
        if (Test-Path -LiteralPath $webDir) {
            foreach ($wf in (Get-ChildItem -LiteralPath $webDir -Recurse -File -ErrorAction SilentlyContinue)) {
                if ($wf.LastWriteTimeUtc -gt $newestWeb) { $newestWeb = $wf.LastWriteTimeUtc }
            }
        }
        $webFresh = ($newestWeb -le $dashTime.AddSeconds(2))
    }

    return @{
        AllPresent        = $allPresent
        Missing           = $missing
        Fresh             = $fresh
        StaleReason       = $staleReason
        DashboardWebFresh = $webFresh
    }
}
