# fxMation session-start hook.
#
# Runs with Windows PowerShell 5.1 (no extra runtime needed).
# Checks whether bin\fxMation-{mcp,capture,dashboard}.exe exist and are up to date with src\:
#   - present & fresh: prints nothing (Antigravity: empty JSON object {});
#   - missing or outdated: prints one short reminder so the agent guides the user through fx-setup.
# Keep this file strict ASCII: Windows PowerShell 5.1 reads scripts without a BOM as ANSI.
param(
    [ValidateSet('text', 'antigravity')][string]$Format = 'text',
    [string]$PluginRoot = ''
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false)

$pluginDir = if ($PluginRoot) { $PluginRoot } else { Split-Path -Parent $PSScriptRoot }
$required = @(
    'bin\fxMation-mcp.exe',
    'bin\fxMation-capture.exe',
    'bin\fxMation-dashboard.exe'
)

$missing = @()
$oldestBin = [DateTime]::MaxValue
foreach ($rel in $required) {
    $full = Join-Path $pluginDir $rel
    if (-not (Test-Path -LiteralPath $full)) {
        $missing += $rel
    } else {
        $t = (Get-Item -LiteralPath $full).LastWriteTimeUtc
        if ($t -lt $oldestBin) { $oldestBin = $t }
    }
}

$stale = $false
if ($missing.Count -eq 0) {
    $srcDirs = @(
        (Join-Path $pluginDir 'src\mcp\fxMation\src'),
        (Join-Path $pluginDir 'src\dashboard')
    )
    foreach ($dir in $srcDirs) {
        if (-not (Test-Path -LiteralPath $dir)) { continue }
        $files = Get-ChildItem -LiteralPath $dir -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object {
                ($_.Extension -in '.cpp', '.h', '.inc', '.rc') -and
                ($_.FullName -notmatch '\\src\\dashboard\\web\\')
            }
        foreach ($f in $files) {
            if ($f.LastWriteTimeUtc -gt $oldestBin.AddSeconds(2)) {
                $stale = $true
                break
            }
        }
        if ($stale) { break }
    }
}

if (($missing.Count -eq 0) -and (-not $stale)) {
    if ($Format -eq 'antigravity') { Write-Output '{}' }
    exit 0
}

$pluginSlash = $pluginDir -replace '\\', '/'
$skillFile = "$pluginSlash/skills/fx-setup/SKILL.md"
if ($missing.Count -gt 0) {
    $reminder = ("fxMation is installed, but its Windows binaries in bin/ are not built yet (" + ($missing -join ', ') + "). " +
        "In your first reply, before running calculator tools, start the fx-setup skill of the fxMation plugin " +
        "(if you cannot load it, read `"$skillFile`" and follow it). " +
        "It checks the machine, asks the user once, and runs setup/build.ps1 -InstallCompiler if needed. " +
        "When setup finishes, continue with what the user asked.")
} else {
    $reminder = ("fxMation C++ source files in src/ are newer than the compiled binaries in bin/. " +
        "Mention this briefly and offer to rebuild with setup/build.ps1 (via the fx-setup skill at `"$skillFile`") " +
        "so the latest fixes take effect.")
}

if ($Format -eq 'antigravity') {
    $result = @{ injectSteps = @(@{ systemMessage = @{ systemMessage = $reminder } }) }
    $json = ConvertTo-Json -InputObject $result -Depth 5 -Compress
    $ascii = New-Object System.Text.StringBuilder
    foreach ($ch in $json.ToCharArray()) {
        if ([int]$ch -gt 127) { [void]$ascii.AppendFormat('\u{0:x4}', [int]$ch) }
        else { [void]$ascii.Append($ch) }
    }
    Write-Output $ascii.ToString()
    exit 0
}

Write-Output $reminder
exit 0
