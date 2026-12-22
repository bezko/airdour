#Requires -Version 5.1
<#
.SYNOPSIS
  Enter the MSVC x64 developer environment: in this session, or for the following GitHub Actions steps (-GitHubEnv).

.DESCRIPTION
  Replaces ilammy/msvc-dev-cmd (stuck on the Node 20 action runtime) with the same
  vswhere -> VsDevCmd probe that tools/win-native/msvc-env.cmd uses for the waf build.
  Run it after the waf steps: a developer-prompt PATH stacked under waf's own vcvarsall
  probe breaks that probe (see msvc-env.cmd).

.PARAMETER GitHubEnv
  Append every environment variable VsDevCmd changed, as name=value lines, to $env:GITHUB_ENV
  so the following workflow steps (cmake, ctest, cl) inherit the developer environment.
.EXAMPLE
  .\tools\win-native\ci\MsvcDevEnv.ps1 -GitHubEnv
#>
[CmdletBinding()]
param(
    [switch]$GitHubEnv
)

$ErrorActionPreference = "Stop"

$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "vswhere.exe not found: $vswhere (install Visual Studio with the C++ workload)" }
$install = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $install) { throw "No Visual Studio installation with the MSVC x64 toolset (vswhere returned nothing)" }
$devCmd = Join-Path $install "Common7\Tools\VsDevCmd.bat"
if (-not (Test-Path $devCmd)) { throw "VsDevCmd.bat not found under $install" }

# VsDevCmd only changes the cmd.exe it runs in, so run it in a child, dump that
# environment with `set`, and replay the differences here. A batch file avoids
# quoting the install path (it contains spaces) through PowerShell's native argv.
$bat = Join-Path ([IO.Path]::GetTempPath()) ("msvc-devenv-{0}.cmd" -f $PID)
$dump = @'
@echo off
call "%DEVCMDCMD%" -no_logo -arch=amd64 -host_arch=amd64 >nul 2>&1
if errorlevel 1 exit /b %ERRORLEVEL%
set
'@ | Set-Content -Path $bat -Encoding ASCII
# The batch file reads the path from the environment: %VAR% survives the quotes-in-path problem.
$env:DEVCMDCMD = $devCmd
try {
    $lines = & cmd.exe /c $bat
    if ($LASTEXITCODE -ne 0) { throw "VsDevCmd.bat failed (exit $LASTEXITCODE) under $install" }
} finally {
    Remove-Item $bat -ErrorAction SilentlyContinue
}

$changes = New-Object System.Collections.Specialized.OrderedDictionary
foreach ($line in $lines) {
    if ($line -match '^([^=]+)=(.*)$') {
        $name = $Matches[1]
        $value = $Matches[2]
        if ([Environment]::GetEnvironmentVariable($name) -ne $value) { $changes[$name] = $value }
    }
}
if (-not $changes.Contains('VCToolsInstallDir')) { throw "VsDevCmd did not export VCToolsInstallDir; developer environment not entered" }

foreach ($name in $changes.Keys) {
    [Environment]::SetEnvironmentVariable($name, [string]$changes[$name], 'Process')
}
if ($GitHubEnv) {
    if (-not $env:GITHUB_ENV) { throw '-GitHubEnv needs GITHUB_ENV (run inside a GitHub Actions step)' }
    $sb = New-Object System.Text.StringBuilder
    foreach ($name in $changes.Keys) {
        [void]$sb.Append($name).Append('=').Append([string]$changes[$name]).Append("`n")
    }
    [IO.File]::AppendAllText($env:GITHUB_ENV, $sb.ToString(), (New-Object System.Text.UTF8Encoding $false))
}

$cl = Get-Command cl.exe -ErrorAction SilentlyContinue
if (-not $cl) { throw "cl.exe is not on PATH after VsDevCmd" }
Write-Host "MSVC developer environment: $install"
Write-Host "toolset $env:VCToolsVersion -> $($cl.Source)"
Write-Host "exported $($changes.Count) environment variable(s)$(if ($GitHubEnv) { ' to GITHUB_ENV' })"
