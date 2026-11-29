# Copyright (c) the IW4x authors (see the AUTHORS file).
# SPDX-License-Identifier: GPL-3.0-or-later
param([Parameter(Mandatory=$true)][string]$Archive)
$ErrorActionPreference = 'Stop'
$Archive = (Resolve-Path -LiteralPath $Archive).Path
$hashFile = $Archive + '.sha256'
if (!(Test-Path -LiteralPath $hashFile)) { throw 'Package checksum file is missing.' }
$expected = ((Get-Content -LiteralPath $hashFile -Raw).Trim() -split '\s+')[0]
if ((Get-FileHash -LiteralPath $Archive -Algorithm SHA256).Hash -ne $expected) { throw 'Package checksum does not match.' }
$testDirectory = Join-Path (Split-Path $Archive -Parent) ('unpacked test ' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
if (Test-Path -LiteralPath $testDirectory) { throw 'Test extraction directory already exists.' }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::ExtractToDirectory($Archive, $testDirectory)
$executable = Join-Path $testDirectory 'iw4x-launcher-gui.exe'
if (!(Test-Path -LiteralPath $executable)) { throw 'Archive does not contain the launcher at its root.' }
$names = @('Path','QT_ROOT','QTDIR','QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QML_IMPORT_PATH','QML2_IMPORT_PATH','CMAKE_PREFIX_PATH','QT_QPA_PLATFORM','QT_QUICK_BACKEND','QT_QPA_FONTDIR','QSG_RHI_BACKEND','QSG_RHI_PREFER_SOFTWARE_RENDERER','QT_SCALE_FACTOR','IW4X_GUI_SCREENSHOT','IW4X_MAP_CAPTURE')
$saved = @{}
foreach ($name in $names) { $saved[$name] = [Environment]::GetEnvironmentVariable($name, 'Process') }
try {
    foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $null, 'Process') }
    $env:Path = "$env:SystemRoot\system32;$env:SystemRoot"
    $env:QT_SCALE_FACTOR = '1'
    $env:QT_QPA_PLATFORM = 'windows'
    $env:QSG_RHI_BACKEND = 'd3d11'
    $env:QSG_RHI_PREFER_SOFTWARE_RENDERER = '1'
    $env:IW4X_GUI_SCREENSHOT = Join-Path $testDirectory 'native-check.png'
    $nativeLog = Join-Path $testDirectory 'native-check.log'
    $process = Start-Process $executable -WorkingDirectory $testDirectory -ArgumentList '--hero-smoke-test','--compact' -WindowStyle Hidden -PassThru -RedirectStandardError $nativeLog
    for ($attempt=0; $attempt -lt 20; $attempt++) {
        $process.Refresh()
        if ($process.HasExited -or $process.MainWindowHandle -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 100
    }
    if ($process.HasExited) { throw "Packaged native check exited early; see $nativeLog" }
    $qtCount = 0
    foreach ($module in $process.Modules) {
        if ($module.ModuleName -like 'Qt6*.dll') { $qtCount++ }
        if ($module.ModuleName -match '^(Qt6.*|lib.*|qwindows|.*plugin)\.dll$' -and !$module.FileName.StartsWith($env:SystemRoot, [StringComparison]::OrdinalIgnoreCase)) {
            if (!$module.FileName.StartsWith($testDirectory + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "Dependency loaded outside the package: $($module.FileName)" }
        }
    }
    if ($qtCount -eq 0) { throw 'The packaged Qt runtime was not loaded.' }
    if (!$process.WaitForExit(40000)) { $process.CloseMainWindow() | Out-Null; throw 'Packaged native check timed out.' }
    if ($process.ExitCode -ne 0) { Get-Content -LiteralPath $nativeLog | Write-Host; throw "Native check failed ($($process.ExitCode)); see $nativeLog" }
    Write-Output "Native 3D passed; $qtCount Qt libraries loaded from the extracted package."

    $env:IW4X_GUI_SCREENSHOT = Join-Path $testDirectory 'reduced-motion-check.png'
    $reducedLog = Join-Path $testDirectory 'reduced-motion-check.log'
    $process = Start-Process $executable -WorkingDirectory $testDirectory -ArgumentList '--hero-smoke-test','--compact','--reduced-motion' -WindowStyle Hidden -PassThru -RedirectStandardError $reducedLog
    if (!$process.WaitForExit(40000)) { $process.CloseMainWindow() | Out-Null; throw 'Reduced-motion check timed out.' }
    if ($process.ExitCode -ne 0) { Get-Content -LiteralPath $reducedLog | Write-Host; throw "Reduced-motion check failed ($($process.ExitCode)); see $reducedLog" }
    Write-Output 'Native 3D with reduced motion passed.'

    $env:QT_QPA_PLATFORM = 'windows'
    $env:QT_QUICK_BACKEND = 'software'
    $env:QT_QPA_FONTDIR = Join-Path $env:SystemRoot 'Fonts'
    $env:IW4X_GUI_SCREENSHOT = Join-Path $testDirectory 'software-check.png'
    $softwareLog = Join-Path $testDirectory 'software-check.log'
    $process = Start-Process $executable -WorkingDirectory $testDirectory -ArgumentList '--smoke-test','--compact' -WindowStyle Hidden -Wait -PassThru -RedirectStandardError $softwareLog
    if ($process.ExitCode -ne 0) { throw "Software fallback check failed ($($process.ExitCode)); see $softwareLog" }
    Write-Output 'Software fallback and embedded pages passed.'

    $link = Join-Path $testDirectory 'Shortcut test.lnk'
    $shortcutLog = Join-Path $testDirectory 'shortcut-check.log'
    $process = Start-Process $executable -WorkingDirectory $testDirectory -ArgumentList '--create-desktop-shortcut', ('"--shortcut-output=' + $link + '"') -WindowStyle Hidden -Wait -PassThru -RedirectStandardError $shortcutLog
    if ($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath $link)) { throw "Shortcut creation failed; see $shortcutLog" }
    $writer = New-Object -ComObject WScript.Shell
    $shortcut = $writer.CreateShortcut($link)
    if (![string]::Equals($shortcut.TargetPath, $executable, [StringComparison]::OrdinalIgnoreCase)) { throw 'Shortcut points outside the extracted package.' }
    if (!$shortcut.IconLocation.Replace('/','\').StartsWith($executable, [StringComparison]::OrdinalIgnoreCase)) { throw 'Shortcut does not use the launcher icon.' }
    $shell = New-Object -ComObject Shell.Application
    $item = $shell.NameSpace($testDirectory).ParseName([IO.Path]::GetFileName($link))
    if ($item.ExtendedProperty('System.AppUserModel.ID') -ne 'IW4x.Launcher') { throw 'Shortcut taskbar identity does not match the launcher.' }
    Write-Output 'Shortcut target, branded icon and taskbar identity passed.'
    Write-Output "Extracted test copy and logs: $testDirectory"
} finally {
    foreach ($name in $names) { [Environment]::SetEnvironmentVariable($name, $saved[$name], 'Process') }
}
