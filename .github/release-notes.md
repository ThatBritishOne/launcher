## Downloads

- **Windows 10 version 1809+ or Windows 11 (64-bit):** download and run
  `IW4x-Launcher-windows-x64-setup.exe`. The installer includes the launcher,
  required runtime libraries, and map backgrounds, and creates a Start menu shortcut.
- **Linux x86_64:** download `IW4x-Launcher-x86_64.AppImage`, make it executable
  (`chmod +x IW4x-Launcher-x86_64.AppImage`), then run it. This build targets
  Ubuntu 24.04 or newer compatible systems (glibc 2.39+). Running the Windows
  game requires Proton/Wine; follow the
  [Linux guide](https://docs.iw4x.io/get-started/manual-install/linux-guide/).
- **macOS:** run the Windows installer inside Wineskin/CrossOver. Read the attached
  `MACOS-WINESKIN.md` and the
  [macOS guide](https://docs.iw4x.io/get-started/manual-install/macos-guide/).
  This is a compatibility route, not a native macOS application.

Select your existing Steam Modern Warfare 2 (2009) game directory in the launcher.
Game files and Wine/Proton are not included. Each download has a SHA-256 checksum.

Windows and Linux builds and packaged launcher rendering are checked in CI.
The Windows launcher is also checked under Wine on Linux. Real macOS gameplay
still needs testing.
