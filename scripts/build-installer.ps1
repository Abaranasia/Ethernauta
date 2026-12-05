<#
.SYNOPSIS
  Builds the Release VST3 + Standalone and packages them into the Windows installer (Inno Setup).
.EXAMPLE
  pwsh scripts/build-installer.ps1
  pwsh scripts/build-installer.ps1 -IsccPath "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
#>
[CmdletBinding()]
param(
  [string]$Config = 'Release',
  [string]$IsccPath = ''
)

$ErrorActionPreference = 'Stop'

function Fail([string]$Message) {
  Write-Error $Message
  exit 1
}

function Invoke-Native([string]$Exe, [string[]]$Arguments) {
  & $Exe @Arguments
  if ($LASTEXITCODE -ne 0) { Fail "'$Exe' failed with exit code $LASTEXITCODE." }
}

$root = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $root 'build-plugin-release'
$issFile = Join-Path $root 'installer\Ethernauta.iss'
$outputDir = Join-Path $root 'installer\Output'

# (a) Version from the root CMakeLists.txt: project(Ethernauta VERSION x.y.z ...)
$cmakeText = Get-Content -Raw -LiteralPath (Join-Path $root 'CMakeLists.txt')
if ($cmakeText -notmatch '(?im)^\s*project\s*\(\s*Ethernauta\s+VERSION\s+(\d+\.\d+\.\d+)') {
  Fail 'Could not read "project(Ethernauta VERSION x.y.z" from CMakeLists.txt.'
}
$version = $Matches[1]
Write-Host "Version: $version"

# Locate ISCC.exe
if (-not $IsccPath) {
  $cmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
  if ($cmd) { $IsccPath = $cmd.Source }
}
if (-not $IsccPath) {
  $candidates = @(
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
    "$env:USERPROFILE\scoop\apps\inno-setup\current\ISCC.exe"
  )
  $IsccPath = $candidates | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -First 1
}
if (-not $IsccPath -or -not (Test-Path -LiteralPath $IsccPath)) {
  Fail 'ISCC.exe (Inno Setup) not found. Install Inno Setup (e.g. "scoop install extras/inno-setup") or pass -IsccPath.'
}
Write-Host "ISCC: $IsccPath"

# (b) Configure and build the two formats
Invoke-Native 'cmake' @('-S', $root, '-B', $buildDir, '-DETHERNAUTA_BUILD_PLUGIN=ON')
Invoke-Native 'cmake' @('--build', $buildDir, '--config', $Config,
  '--target', 'EthernautaPlugin_VST3', 'EthernautaPlugin_Standalone')

# (c) Verify artefacts
$artefacts = Join-Path $buildDir "Source\plugin\EthernautaPlugin_artefacts\$Config"
$vst3Dir = Join-Path $artefacts 'VST3\Ethernauta.vst3'
$vst3Binary = Join-Path $vst3Dir 'Contents\x86_64-win\Ethernauta.vst3'
$standaloneExe = Join-Path $artefacts 'Standalone\Ethernauta.exe'
foreach ($p in @($vst3Binary, $standaloneExe,
    (Join-Path $root 'LICENSE'), (Join-Path $root 'THIRD_PARTY_NOTICES.md'))) {
  if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { Fail "Missing expected file: $p" }
}

# (d) Compile the installer
# SIGNING (not done yet): sign Ethernauta.vst3 binary and Ethernauta.exe here, before ISCC, and sign
# the installer after it (for example with signtool or Inno's /S option). Until then the installer
# is unsigned and Windows SmartScreen will warn.
Invoke-Native $IsccPath @("/DAppVersion=$version", "/DVst3Dir=$vst3Dir",
  "/DStandaloneExe=$standaloneExe", $issFile)

# (e) Report
$installer = Join-Path $outputDir "Ethernauta-$version-Windows-x64-Setup.exe"
if (-not (Test-Path -LiteralPath $installer -PathType Leaf)) { Fail "Installer not found after ISCC: $installer" }
$hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $installer).Hash.ToLowerInvariant()
$size = (Get-Item -LiteralPath $installer).Length
Write-Host "Installer: $installer"
Write-Host "Size:      $size bytes"
Write-Host "SHA256:    $hash"
