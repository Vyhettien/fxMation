# Download and unpack portable llvm-mingw (ucrt-x86_64) into %USERPROFILE%\tools\.
# No Administrator rights, no PATH or registry changes. Works on Windows PowerShell 5.1 and PowerShell 7.
# Usage:
#   powershell.exe -NoProfile -ExecutionPolicy Bypass -File setup\install-compiler.ps1
#   powershell.exe -NoProfile -ExecutionPolicy Bypass -File setup\install-compiler.ps1 -DryRun
param(
    [string]$InstallDir = (Join-Path $env:USERPROFILE 'tools'),
    [switch]$DryRun,
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'toolchain.ps1')

if (-not $Force) {
    $existing = Find-LlvmMingw 'x64'
    if ($existing) {
        Write-Host "llvm-mingw already installed: $existing"
        exit 0
    }
}

# Windows PowerShell 5.1 defaults to TLS 1.0 unless TLS 1.2 is enabled explicitly.
try {
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
} catch {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
}

function Resolve-LlvmMingwRelease {
    $headers = @{ 'User-Agent' = 'fxMation-setup' }
    # Primary: GitHub Releases API for the exact ucrt-x86_64.zip asset.
    try {
        $rel = Invoke-RestMethod -Uri 'https://api.github.com/repos/mstorsjo/llvm-mingw/releases/latest' -Headers $headers -TimeoutSec 20
        if ($rel -and $rel.assets) {
            $asset = $rel.assets | Where-Object { $_.name -match '^llvm-mingw-.*-ucrt-x86_64\.zip$' } | Select-Object -First 1
            if ($asset) {
                return @{
                    Tag  = [string]$rel.tag_name
                    Name = [string]$asset.name
                    Url  = [string]$asset.browser_download_url
                }
            }
        }
    } catch {
        # Fall back to the /releases/latest redirect (avoids unauthenticated GitHub API rate limits).
    }

    $req = [System.Net.HttpWebRequest]::Create('https://github.com/mstorsjo/llvm-mingw/releases/latest')
    $req.UserAgent = 'fxMation-setup'
    $req.Timeout = 20000
    $req.AllowAutoRedirect = $false
    $resp = $req.GetResponse()
    try {
        $loc = $resp.Headers['Location']
    } finally {
        $resp.Close()
    }
    if ($loc -match '/tag/([^/?#]+)$') {
        $tag = $Matches[1]
        $name = "llvm-mingw-$tag-ucrt-x86_64.zip"
        return @{
            Tag  = $tag
            Name = $name
            Url  = "https://github.com/mstorsjo/llvm-mingw/releases/download/$tag/$name"
        }
    }
    throw 'could not determine the latest llvm-mingw release URL from GitHub (check internet access)'
}

$release = Resolve-LlvmMingwRelease
$folderName = [IO.Path]::GetFileNameWithoutExtension($release.Name)
$targetDir = Join-Path $InstallDir $folderName
$clangExe = Join-Path $targetDir 'bin\x86_64-w64-mingw32-clang++.exe'

if ($DryRun) {
    Write-Host "release : $($release.Tag)"
    Write-Host "asset   : $($release.Name)"
    Write-Host "url     : $($release.Url)"
    Write-Host "target  : $targetDir"
    exit 0
}

if ((-not $Force) -and (Test-Path -LiteralPath $clangExe)) {
    Write-Host "llvm-mingw already unpacked: $clangExe"
    exit 0
}

New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
$zipPath = Join-Path ([IO.Path]::GetTempPath()) "fxmation-$($release.Name)-$PID.zip"
$stageDir = Join-Path $InstallDir ".fxmation-stage-$PID"

try {
    Write-Host "Downloading $($release.Name)..."
    $prevProgress = $ProgressPreference
    $ProgressPreference = 'SilentlyContinue'
    try {
        Invoke-WebRequest -Uri $release.Url -OutFile $zipPath -Headers @{ 'User-Agent' = 'fxMation-setup' } -UseBasicParsing
    } finally {
        $ProgressPreference = $prevProgress
    }
    if (-not (Test-Path -LiteralPath $zipPath) -or (Get-Item -LiteralPath $zipPath).Length -lt 1048576) {
        throw "downloaded archive is missing or too small: $zipPath"
    }

    Write-Host "Extracting into $InstallDir..."
    if (Test-Path -LiteralPath $stageDir) { Remove-Item -LiteralPath $stageDir -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $stageDir | Out-Null
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::ExtractToDirectory($zipPath, $stageDir)

    $unpacked = Get-ChildItem -LiteralPath $stageDir -Directory | Select-Object -First 1
    if (-not $unpacked) { throw "archive contained no top-level folder: $($release.Name)" }
    $finalDir = Join-Path $InstallDir $unpacked.Name
    if (Test-Path -LiteralPath $finalDir) { Remove-Item -LiteralPath $finalDir -Recurse -Force }
    Move-Item -LiteralPath $unpacked.FullName -Destination $finalDir

    $installedClang = Join-Path $finalDir 'bin\x86_64-w64-mingw32-clang++.exe'
    if (-not (Test-Path -LiteralPath $installedClang)) {
        throw "compiler not found after extraction: $installedClang"
    }
    $ver = (& $installedClang --version | Select-Object -First 1)
    Write-Host "Installed llvm-mingw: $installedClang ($ver)"
} finally {
    Remove-Item -LiteralPath $zipPath -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stageDir -Recurse -Force -ErrorAction SilentlyContinue
}
