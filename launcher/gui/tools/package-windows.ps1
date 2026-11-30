# Copyright (c) the IW4x authors (see the AUTHORS file).
# SPDX-License-Identifier: GPL-3.0-or-later
param(
    [string]$QtRoot = $env:QT_ROOT,
    [string]$BuildDirectory,
    [string]$OutputRoot,
    [string]$Version = 'dev'
)
$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
if (!$QtRoot) { throw 'Set QT_ROOT or pass -QtRoot pointing to the matching Qt SDK.' }
if (!$BuildDirectory) { $BuildDirectory = Join-Path $projectRoot '../launcher-mingw/launcher/gui' }
if (!$OutputRoot) { $OutputRoot = Join-Path $projectRoot 'artifacts/portable' }
$BuildDirectory = (Resolve-Path -LiteralPath $BuildDirectory).Path
$QtRoot = (Resolve-Path -LiteralPath $QtRoot).Path
$exeName = 'iw4x-launcher-gui.exe'
$executable = Join-Path $BuildDirectory $exeName
$runtime = Join-Path $BuildDirectory "$exeName.dlls"
foreach ($required in @($executable, $runtime, (Join-Path $BuildDirectory 'launcher-maps.rcc'), (Join-Path $QtRoot 'bin/windeployqt.exe'))) {
    if (!(Test-Path -LiteralPath $required)) { throw "Missing build input: $required" }
}
$destination = Join-Path ([IO.Path]::GetFullPath($OutputRoot)) ('IW4x-Launcher-windows-x64-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
if (Test-Path -LiteralPath $destination) { throw "Package directory already exists: $destination" }
New-Item -ItemType Directory -Path $destination -Force | Out-Null

# File.Copy follows build2's runtime symlinks, producing independent files.
[IO.File]::Copy($executable, (Join-Path $destination $exeName))
[IO.File]::Copy((Join-Path $BuildDirectory 'iw4x-launcher-bridge.exe'), (Join-Path $destination 'iw4x-launcher-bridge.exe'))
[IO.File]::Copy((Join-Path $BuildDirectory 'launcher-maps.rcc'), (Join-Path $destination 'launcher-maps.rcc'))
python (Join-Path $PSScriptRoot 'package-backgrounds.py') (Join-Path $BuildDirectory 'launcher-maps.rcc') $destination (Join-Path $OutputRoot 'backgrounds') $Version windows
if ($LASTEXITCODE -ne 0) { throw 'Optional background packaging failed.' }
$privateRuntime = Join-Path $destination "$exeName.dlls"
New-Item -ItemType Directory -Path $privateRuntime | Out-Null
foreach ($file in Get-ChildItem -LiteralPath $runtime -File) {
    [IO.File]::Copy($file.FullName, (Join-Path $privateRuntime $file.Name))
}
$deploymentLog = $destination + ".deploy.log"
& (Join-Path $QtRoot 'bin/windeployqt.exe') --release --compiler-runtime --no-translations --qmldir (Join-Path $projectRoot 'launcher/gui/qml') (Join-Path $destination $exeName) *> $deploymentLog
if ($LASTEXITCODE -ne 0) { throw "Qt deployment failed. See $deploymentLog. The incomplete directory was retained for inspection." }
[IO.File]::WriteAllText((Join-Path $destination 'qt.conf'), "[Paths]`nPrefix=.`nPlugins=.`nQmlImports=qml`n")
Copy-Item -LiteralPath (Join-Path $projectRoot 'LICENSE.md') -Destination $destination
Copy-Item -LiteralPath (Join-Path $projectRoot 'AUTHORS') -Destination $destination
@{ version=$Version; repository='ThatBritishOne/launcher' } | ConvertTo-Json |
    Set-Content -LiteralPath (Join-Path $destination 'gui-release.json') -Encoding UTF8
Copy-Item -LiteralPath (Join-Path $projectRoot 'launcher/gui/PORTABLE-TESTING.md') -Destination $destination

$licenses = Join-Path $destination 'licenses'
New-Item -ItemType Directory -Path $licenses | Out-Null
$qtLicenseRoot = Join-Path $QtRoot '../../Licenses'
if (Test-Path -LiteralPath $qtLicenseRoot) { Copy-Item -LiteralPath $qtLicenseRoot -Destination (Join-Path $licenses 'Qt-SDK') -Recurse }
if (Test-Path -LiteralPath (Join-Path $QtRoot 'sbom')) {
    New-Item -ItemType Directory -Path (Join-Path $licenses 'Qt-SBOM') | Out-Null
    Get-ChildItem -LiteralPath (Join-Path $QtRoot 'sbom') -Filter '*.spdx.json' -File | Copy-Item -Destination (Join-Path $licenses 'Qt-SBOM')
}
$compiler = Get-Command g++.exe -ErrorAction SilentlyContinue
if ($compiler) {
    $compilerLicenses = Join-Path (Split-Path (Split-Path $compiler.Source -Parent) -Parent) 'licenses'
    if (Test-Path -LiteralPath $compilerLicenses) { Copy-Item -LiteralPath $compilerLicenses -Destination (Join-Path $licenses 'MinGW') -Recurse }
}
$configurationRoot = Split-Path (Split-Path $BuildDirectory -Parent) -Parent
foreach ($dependency in Get-ChildItem -LiteralPath $configurationRoot -Directory -Filter 'lib*') {
    $bootstrap = Join-Path $dependency.FullName 'build/bootstrap/src-root.build'
    if (!(Test-Path -LiteralPath $bootstrap)) { continue }
    $match = [regex]::Match((Get-Content -LiteralPath $bootstrap -Raw), "src_root = '([^']+)'")
    if (!$match.Success) { continue }
    $source = $match.Groups[1].Value
    $notices = @(Get-ChildItem -LiteralPath $source -File | Where-Object { $_.Name -match '^(LICENSE|LICENCE|COPYING|COPYRIGHT|NOTICE)' })
    if ($notices.Count) {
        $noticeDestination = Join-Path $licenses $dependency.Name
        New-Item -ItemType Directory -Path $noticeDestination | Out-Null
        $notices | Copy-Item -Destination $noticeDestination
    }
}
$revision = & git -C $projectRoot rev-parse HEAD
if ($LASTEXITCODE -ne 0) { throw 'Cannot record the source revision.' }
$dirty = [bool](& git -C $projectRoot status --porcelain)
@{ platform='windows-x64'; sourceRevision=$revision.Trim(); uncommittedChanges=$dirty; sourceRepository='https://github.com/ThatBritishOne/launcher'; builtUtc=[DateTime]::UtcNow.ToString('o'); purpose='Portable test build' } |
    ConvertTo-Json | Set-Content -LiteralPath (Join-Path $destination 'BUILD-INFO.json') -Encoding UTF8
@'
IW4x Launcher - portable Windows test build

Extract the entire archive into a writable folder and run iw4x-launcher-gui.exe.
Keep launcher-maps.rcc, the DLL folders and qt.conf alongside the executable.
Qt, MinGW and build2 do not need to be installed on the target PC.

Select your existing Steam Modern Warfare 2 (2009) folder in Settings. Game
files are not included. The launcher installs and updates the selected IW4x client.
Mod catalogue updates are fetched separately from the configured repository.

Optional: run Create desktop shortcut.cmd after placing this folder where you
want to keep it. The shortcut uses the launcher icon and matching taskbar identity.

Settings and logs are stored in your Windows user profile, not inside this folder.
This is a test artifact. BUILD-INFO.json records its source revision and whether
the build includes uncommitted changes. Licensing notices are in licenses/.
'@ | Set-Content -LiteralPath (Join-Path $destination 'README.txt') -Encoding UTF8
@'
@echo off
"%~dp0iw4x-launcher-gui.exe" --create-desktop-shortcut
if errorlevel 1 (
  echo Could not create the desktop shortcut.
  pause
  exit /b 1
)
echo IW4x Launcher shortcut created.
'@ | Set-Content -LiteralPath (Join-Path $destination 'Create desktop shortcut.cmd') -Encoding ASCII

$links = @(Get-ChildItem -LiteralPath $destination -Recurse -Force | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint })
if ($links.Count) { throw 'The portable directory contains links instead of independent files.' }
$archive = $destination + '.zip'
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($destination, $archive, [IO.Compression.CompressionLevel]::Optimal, $false)
(Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() + '  ' + [IO.Path]::GetFileName($archive) |
    Set-Content -LiteralPath ($archive + '.sha256') -Encoding ASCII
Write-Output "Portable directory: $destination"
Write-Output "Portable archive: $archive"
