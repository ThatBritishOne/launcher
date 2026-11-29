# IW4x Launcher on macOS

The macOS route uses the Windows launcher inside a Wine wrapper. There is no
native macOS application in this release. Follow the
[official macOS installation guide](https://docs.iw4x.io/get-started/manual-install/macos-guide/)
for the game files and Wineskin environment, including its Apple Silicon
requirements. CrossOver can also provide the Windows environment.

1. Create a 64-bit Windows 10 wrapper/bottle and prepare your owned Steam copy
   of Modern Warfare 2 (2009) as described in the guide.
2. Download `IW4x-Launcher-windows-x64-setup.exe` from the launcher release.
3. Run that installer **inside the wrapper/bottle**. Keep the launcher installed
   in its own directory; select the game directory from the launcher afterwards.
4. Set the wrapper's executable to the installed `iw4x-launcher-gui.exe`.
   Its default location inside the Windows drive is
   `C:\users\<user>\AppData\Local\Programs\IW4x Launcher\iw4x-launcher-gui.exe`.
   Use the wrapper's file browser to find the actual user folder.
5. Open the launcher, locate the game directory, and install/update IW4x.

The launcher detects Wine and uses software rendering with a static map
background automatically. `--no-3d` also explicitly selects this mode.
The game still needs the compatibility environment and settings from the guide.

The Windows package includes a native update helper that does not require
PowerShell inside the wrapper. Settings can also install the optional game
update bridge. URL registration inside Wine configures that Windows environment;
opening links from a native macOS browser additionally needs the wrapper to be
registered with macOS as an `iw4x` URL handler.

CI checks the Windows launcher under Wine on Linux. That check does not replace
testing on a real Mac, and does not verify gameplay on macOS.
