; Copyright (c) the IW4x authors (see the AUTHORS file).
; SPDX-License-Identifier: GPL-3.0-or-later
#ifndef PackageDir
  #error PackageDir must point to a deployed portable directory
#endif
#ifndef OutputDir
  #error OutputDir must be supplied
#endif
#ifndef BuildVersion
  #define BuildVersion "dev"
#endif
#ifndef FileVersion
  #define FileVersion "0.0.0.0"
#endif

[Setup]
AppId={{1A2A5234-C478-4C0E-BD66-2D37861E4A69}
AppName=IW4x Launcher
AppVersion={#BuildVersion}
VersionInfoVersion={#FileVersion}
AppPublisher=IW4x launcher contributors
AppPublisherURL=https://github.com/ThatBritishOne/launcher
DefaultDirName={localappdata}\Programs\IW4x Launcher
DefaultGroupName=IW4x Launcher
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#OutputDir}
OutputBaseFilename=IW4x-Launcher-windows-x64-setup
SetupIconFile=launcher.ico
UninstallDisplayIcon={app}\iw4x-launcher-gui.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
DisableProgramGroupPage=yes
CloseApplications=yes
CloseApplicationsFilter=iw4x-launcher-gui.exe
RestartApplications=no
LicenseFile={#PackageDir}\LICENSE.md

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "{#PackageDir}\*"; DestDir: "{app}"; Excludes: "launcher-maps.rcc"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
Type: files; Name: "{app}\launcher-maps.rcc"

[Icons]
Name: "{group}\IW4x Launcher"; Filename: "{app}\iw4x-launcher-gui.exe"; WorkingDir: "{app}"; IconFilename: "{app}\iw4x-launcher-gui.exe"; AppUserModelID: "IW4x.Launcher"
Name: "{autodesktop}\IW4x Launcher"; Filename: "{app}\iw4x-launcher-gui.exe"; WorkingDir: "{app}"; IconFilename: "{app}\iw4x-launcher-gui.exe"; AppUserModelID: "IW4x.Launcher"; Tasks: desktopicon

[Run]
Filename: "{app}\iw4x-launcher-gui.exe"; Description: "Open IW4x Launcher"; Flags: nowait postinstall skipifsilent
