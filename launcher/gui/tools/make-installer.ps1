# Copyright (c) the IW4x authors (see the AUTHORS file).
# SPDX-License-Identifier: GPL-3.0-or-later
param(
    [Parameter(Mandatory=$true)][string]$PackageDirectory,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [string]$Version = 'dev',
    [string]$Compiler
)
$ErrorActionPreference = 'Stop'
$PackageDirectory = (Resolve-Path -LiteralPath $PackageDirectory).Path
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
if ($Version -notmatch '^[A-Za-z0-9._-]+$') { throw 'Invalid installer version.' }
if (!$Compiler) {
    $command = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($command) { $Compiler = $command.Source }
    else { $Compiler = Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6/ISCC.exe' }
}
if (!(Test-Path -LiteralPath $Compiler)) { throw 'Install Inno Setup 6 or pass -Compiler pointing to ISCC.exe.' }
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$fileVersion = '0.0.0.0'
if ($Version -match '^(\d+)\.(\d+)\.(\d+)') { $fileVersion = "$($Matches[1]).$($Matches[2]).$($Matches[3]).0" }
& $Compiler "/DPackageDir=$PackageDirectory" "/DOutputDir=$OutputDirectory" "/DBuildVersion=$Version" "/DFileVersion=$fileVersion" (Join-Path $PSScriptRoot '../resources/installer.iss')
if ($LASTEXITCODE -ne 0) { throw 'Installer compilation failed.' }
$installer = Join-Path $OutputDirectory "IW4x-Launcher-windows-x64-setup.exe"
(Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash.ToLowerInvariant() + '  ' + [IO.Path]::GetFileName($installer) |
    Set-Content -LiteralPath ($installer + '.sha256') -Encoding ASCII
Write-Output "Windows installer: $installer"
