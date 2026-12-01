# Qt Quick frontend

The separate `iw4x-launcher-gui` target shares the existing C++ backend with
the CLI. Qt is optional and disabled by default.

Requires Qt 6.8 or newer with Core, Gui, Network, Qml, Quick, Quick Controls,
Quick Layouts, Quick Dialogs and Quick 3D. Use a Qt SDK matching the backend compiler
and ABI. On Windows this buildfile currently supports MinGW.

From the repository root, with the existing `@mingw` configuration:

```powershell
. ./dev.ps1
bdep sync '@mingw' launcher config.launcher.gui=true 'config.launcher.qt=C:\Qt\6.12.1\mingw_64'
bdep update '@mingw'
bdep test '@mingw'
../launcher-mingw/launcher/gui/iw4x-launcher-gui.exe
```

The configuration values persist. Set `config.launcher.gui=false` to return
to CLI-only builds. Leave `config.launcher.develop=false` with the Qt MinGW
toolchain to consume the upstream pregenerated backend sources.

build2 0.18 does not provide the newer Qt build module in this toolchain.
Small native build2 recipes invoke the SDK's moc and rcc, track their inputs,
and generate files in the configuration output directory. QML and existing
artwork are embedded; the application does not depend on its working directory.
No CMake project or second dependency graph is introduced. Qt libraries are
linked from the SDK explicitly, outside bpkg, so CLI consumers need no Qt
manifest dependencies.

For a headless rendering check (software rendering is useful on CI):

```powershell
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_QUICK_BACKEND = 'software'
$env:QT_QPA_FONTDIR = 'C:\Windows\Fonts'
$env:IW4X_GUI_SCREENSHOT = "$PWD/gui-preview.png"
$check = Start-Process ../launcher-mingw/launcher/gui/iw4x-launcher-gui.exe `
    -ArgumentList '--smoke-test' -WindowStyle Hidden -Wait -PassThru
$check.ExitCode
```

The check visits all four pages and captures the home page, returning nonzero
on root creation or rendering failure. Add `--compact` to check the minimum
window size. The offscreen Windows plugin needs an explicit font directory;
normal Windows runs use the system font database. Remove these environment variables
before an interactive run. Navigation supports Ctrl+1/2/3/4 and keyboard focus.
The title bar uses native move/resize operations, plus minimise, maximise,
restore and close controls.

Home offers all 16 website map scenes through native Qt Quick 3D, with a bounded hero,
slow camera movement and a matching static fallback. Choose a favourite on Home or in Settings; it is saved automatically. Published installers include static images; download the optional 3D pack in Settings > Launcher. Development builds can load `launcher-maps.rcc` beside the GUI executable. Only the selected map is loaded into memory. See [scene provenance and regeneration](resources/HERO.md).
The 3D scene needs a QRhi graphics backend (for example Direct3D 11 on Windows).
Qt's 2D software backend automatically uses the still image. `--no-3d` also
selects the still image. Pause scene stops camera movement; hidden/inactive
Home pages and backend operations stop it automatically.

Windows branding uses a multi-resolution icon embedded in both the executable
and Qt resources, with a stable taskbar application identity. The checked-in
`resources/launcher.ico` is derived from the existing x86 artwork; regenerate
it on Windows with `./launcher/gui/resources/make-icon.ps1` after artwork changes.

## Installation, updates and launching

`launcher-service` holds the component synchronization, staged download and
native/Proton launch orchestration extracted from the CLI. The CLI retains its
options, terminal prompt, both-client update policy, shortcuts and self-update.
Both interfaces use a shared per-installation lock, outside `cache/`, to prevent
simultaneous updates. The small `.iw4x-launcher.lock` file persists after exit;
the operating-system lock is released even if a process terminates unexpectedly.

Home shows the selected client's executable presence and recorded backend
version. Install brings the selected client up to date without launching it.
Play checks and updates that client before launching by default; Update / repair
always runs the existing reconciliation flow. Updates include its supporting
files and DLC, and the Steam helper on Linux. As in the CLI, a failed update can
fall back to audited installed required components when launching; failures are
shown. The existing backend's cache/manifest verification semantics are retained.
Disabling updates before Play uses the existing executable without remote checks.
Directory validation still requires `iw4mp.exe`; it does not establish Steam
ownership. The Steam Modern Warfare 2 (2009) requirement still applies.

The controller owns one backend worker thread and a dedicated Asio context.
Value copies of progress snapshots and operation statuses are queued onto Qt's
GUI thread. The optional progress observer avoids constructing or starting the
terminal renderer; the default terminal path remains available to the CLI.
Downloads displays transfer bytes, speed, ETA, per-file bars, verification and
extraction statuses, errors and Retry. Settings and new operations are disabled
while a job runs. Closing is deferred until the job finishes; minimising remains
available. Cancel requests stop downloads at safe boundaries and interrupt
GitHub rate-limit waits. A pending connection/read may finish or time out before
cancellation completes. Files already applied remain recorded for reconciliation
on Retry. Pause/resume is not exposed. Play offline starts the installed client
without changing the saved update-before-Play preference.

Directory, architecture, launch arguments, parallel download limit, x86
prereleases and update-before-Play preferences persist under Qt's per-user
`IW4x/LauncherGUI` settings. Arguments use `QProcess::splitCommand` and are passed
as individual arguments, never a shell command. Logs go to `logs/` under Qt's
AppLocalDataLocation and are available from Downloads or Settings. There is no
process-wide working-directory change. The game-download proxy is passed to
the backend's HTTP/GitHub/download clients.

On first run, Steam libraries and app manifests are checked for a real
`iw4mp.exe`. One valid installation is selected only when no game-directory
preference exists; existing preferences are never replaced by discovery.
Settings offers Find in Steam and an explicit choice when several copies exist.
Legacy and current `libraryfolders.vdf` formats, escaped/mixed separators,
malformed manifests, stale directories and duplicate libraries are covered by tests.

The GUI accepts `--game-dir`, `--arch`, `--wait-pid`, `--skip-launch`,
`--skip-remote`, `--game-args`, `--jobs`, `--proxy`, `--prerelease`,
`--force-steam-runtime` and the launcher-update/protocol opt-out flags.
External `iw4x://host:port` links are strictly validated and use the x86 client.
Windows game handoffs wait asynchronously for the supplied PID for up to 30 seconds;
a timeout stops the operation rather than updating files still in use.
The x86 game's `--wait-pid` handoff selects x86 unless `--arch` is explicit.

Settings can register the GUI as the current user's URL handler on Windows or
Linux. Add clients to Steam uses the existing lossless VDF writer and embedded
artwork, with explicit game-root arguments, and retains its Steam-parent guards.
The action explains that Steam may restart before the user proceeds.
On Windows/Wine, the optional game update bridge backs up an existing
`iw4x-launcher.exe` before forwarding game update requests to the installed GUI.
Moving the GUI requires reinstalling the bridge from Settings.
Unattended/server scripts should continue using the CLI. Installing the game
bridge is an explicit opt-in for client installations, not a replacement of the
CLI automation interface.

Packaged stable GUI releases contain `gui-release.json`. Launcher updates use
only published, stable `gui-vX.Y.Z` releases in `ThatBritishOne/launcher`, verify
the asset size and SHA-256 sidecar (and GitHub digest when present), and never use
the upstream CLI's single-file self-updater. Windows uses the full setup EXE and
a standalone native helper that waits for the GUI to exit before installation.
Installer failure reopens the existing GUI with the installer log path. The helper
requires no Qt DLLs or PowerShell, including under Wine. Linux stages a new
AppImage on the same filesystem, retains a uniquely named backup, and restores
it if replacement or process creation fails. Updates install only when no game
operation is running and the user chooses Install update and restart. Unpackaged
development builds do not automatically request GUI releases.

The GUI-enabled `session-test` uses temporary game/settings directories and a
local HTTP fixture. It exercises staged file installation, ZIP extraction and
the existing x86 path mapping, headless progress, invalid-root rejection,
installation locking, settings persistence and unsafe-address rejection.
On Windows, copies of a standalone process probe stand in for both game clients to
check asynchronous failure/retry, real native process spawning, working
directory, argument boundaries and x86 server Join without altering the saved
x64 preference. Tests never install into a real game directory or start IW4x.

Qt runtime deployment and Linux packaging are handled by the scripts below. Developer runs
need the Qt bin directory on PATH and its plugins/QML modules available in
the SDK. Windows releases should stage and verify `windeployqt --qmldir
launcher/gui/qml` output and licensing notices. Do not apply the CLI's glibc
floor/static-runtime promise to the Qt GUI without checking Qt's own minimum
system requirements. The GUI workflow builds on Ubuntu 22.04, audits the entire
AppDir for GLIBC requirements above 2.36, and tests the packaged application in
Ubuntu 22.04 and Debian 12 containers. Upstream release scripts still package
the CLI separately.

## Server browser

The Servers page uses the same official feed as the IW4x website:
`https://master.iw4x.io/v1/servers/iw4x?protocol=153`. This is the x86 client
protocol, not the x64 matchmaking client. Feed selection and field handling
were checked against [the website build configuration](https://github.com/iw4x/website/blob/main/build/root.build)
and [its server browser](https://github.com/iw4x/website/blob/main/www/server-list/main.js).

The native Qt Network client loads asynchronously when the page is opened.
Refresh is manual so rows do not move while selecting Join. Search covers
name, address, map, mode and mod; filters include mode and human players.
Click Server, Map, Mode or Players in the compact table header to sort; click
again to reverse the direction. The active heading shows a direction arrow.
Sorting defaults to human players first, with bots shown separately. No ping
is displayed because the feed does not measure latency from this computer.
Failed refreshes retain the previous list with its timestamp and an error.
Responses have a size limit and transfer timeout, and invalid records and
addresses are excluded. Server strings are rendered as plain text.

Join routes a validated address directly to the shared launch workflow using
the selected game directory and x86 client, with `iw4x://address:port` as one
client argument. It follows the update-before-Play preference and does not rely
on a registered URL handler or change the preferred architecture. Copy remains
available for manual connection. Actual in-game connection still requires a
real installed client and reachable server; automated tests use a process probe.

`bdep test '@mingw'` also runs `server-browser-test` when the GUI is enabled.
It uses a local HTTP fixture, covering invalid addresses/ports, IPv6, name
cleaning, human/bot counts, search, sorting, mode filtering, malformed/failed
refreshes and empty feeds. It never contacts public servers or starts the game.
`--smoke-test` visits the Servers page without networking. For an optional live
render check, use `--server-smoke-test` (and optionally `--compact`) in place of
`--smoke-test`; the check logs counts, captures the page and exits nonzero if
the master request fails. Keyboard navigation is Ctrl+1/2/3/4 for Home,
Servers, Downloads and Settings respectively.

## Installed mods

The Mods page lists direct subdirectories of the selected game's `mods/` folder.
Enable a mod or choose Disable to return to the standard game on the next Play.
The selection is saved separately for each installation. Home shows the active
selection. Open mods folder creates the directory if needed; Refresh discovers
newly installed mods. The launcher does not download, delete or move mod files.
Loose replacements in `userraw` are outside this selector.

IW4x uses one `fs_game` directory at a time; Play passes `+set fs_game mods/<name>`
or an explicitly empty value when disabled. Server Join starts with an empty
value and lets IW4x negotiate the server's mod, preserving the saved local choice.
Manual `fs_game` launch arguments must be removed before launching through this
selector. Missing mods are disabled on refresh. Linked folders and names containing
command separators or path traversal are excluded. Compatibility of an individual
mod with x86/x64 remains a property of that mod.

The behavior follows upstream [ModList.cpp](https://github.com/iw4x/iw4x-client/blob/main/src/Components/Modules/ModList.cpp)
and [FileSystem.cpp](https://github.com/iw4x/iw4x-client/blob/main/src/Components/Modules/FileSystem.cpp).
Session tests exercise discovery, per-installation persistence, removed mods,
busy-state guards and actual native probe launches with enabled/disabled mods
and server Join. `--smoke-test --mods-fixture` renders the populated Mods page
using temporary files and isolated preferences.

## Optional camo configurator

Repository ownership: this launcher contains only the generic installer,
configuration UI and tests. Camo assets, package metadata and pack-building tools
belong in `iw4x-mod-catalogue`; no third-party camo textures belong in this repo.

Install a `kind: camo-library` package from the Catalogue, then choose Configure
to open its separate configuration window. Browse all 72 camos and assign any
one to each of the eight stock slots. Close IW4x before pressing Apply, then
start it again to use those choices through normal Create a Class. No custom
IW4x client, server scripts or additional in-game menu is installed. Unlock
requirements remain in effect. Shared camo slots can change other weapons on
the local screen; other players continue to see the normal server camo.

Configure offers complete theme presets derived from each group's source-slot
metadata, followed by individual overrides. It shows the original stock slot
beside the planned replacement and names the currently applied camo separately.
Preset and individual selections remain drafts until Apply; the UI identifies
custom mixes and unapplied changes. Applying or restoring updates the baseline.
Original previews are read only from `main/*.iwd` in the selected game install.
A bounded IWI decoder supports common bitmap and DXT1/3/5 version-8 textures.
Missing or unsupported originals show an explicit unavailable-preview message.
Original slot thumbnails remain in memory and game files are not modified.

**Preview** opens a separate native 3D window with the exact MW2 UMP45 body,
original UVs and base texture. Drag to rotate, scroll to zoom, or reset the view.
Changing the selected camo or slot updates this preview without applying files.
Slot changes replace the native texture data binding to invalidate the renderer's
GPU cache. The preview uses brighter neutral lights and offers a brightness slider.
The weapon assets are embedded in the launcher, so no installed weapon files,
exporter or one-time extraction are required. Texture upload uses native
QQuick3DTextureData. Paint coverage and detail scale come from the original
material; lighting is an approximation. The window is unavailable with the
software-rendering fallback. Asset provenance and redistribution considerations
are documented in `resources/weapon/README.md`; game assets are separate from
the launcher's source licence.

`--weapon-preview-smoke-test --mods-fixture --weapon-library=<library.iwd>`
checks the bundled model with an empty game fixture and isolated settings.
`IW4X_GUI_SCREENSHOT` records the rendered weapon and its composited texture.
Add `--weapon-cycle-test` to check rendered changes across all eight slots and
an individual override while the same preview window remains open.


The library is an optional download kept in `camo-packs/<folder>/library.iwd`,
outside the game's search path. Installing it alone changes no game textures.
PNG thumbnails are read from that package; no camo assets are embedded in the
launcher. Configure builds one archive at `userraw/zz_launcher_camo_selection.iwd`
containing sixteen chosen IWI textures and an internal ownership/checksum
receipt. The archive is replaced atomically with QSaveFile. Reopening Configure
restores saved choices from that receipt. Restore originals removes only that
verified archive. Uninstalling the active library restores its applied textures.
Unknown/modified files, links and existing loose textures are preserved.

The existing installation lock serialises Apply/Restore against updates, and
running-game checks require users to close IW4x first. The launcher does not
terminate or automatically restart a running game. Changing the selected game
directory closes Configure. Stock client and full-mod selection are unchanged.
Other replacement IWDs and server assets can affect texture precedence.

Catalogue schema 2 supports `kind: camo-library` with a single `library.iwd`
download. The embedded `iw4x/camos/library.json` manifest has stable IDs, eight
defaults and per-image checksums. Its allowlisted contents are validated before
installation; executable files and scripts are rejected. Library updates use
uninstall/reinstall. Old experimental fixed-set archives are detected and kept
unchanged; move them aside before applying a new configuration.

Prepare a combined optional pack using `tools/import_camos.py`, followed by
`tools/prepare_camo_library.py`, from iw4x-mod-catalogue. These third-party assets
have not been publicly uploaded. Real IW4x testing is still required to confirm
Create a Class previews, appearance and server compatibility.

## Managed mod updates

Catalogue entries with a different available version show Update. The launcher
downloads and verifies the new files before changing the installed folder.
Updates preserve the enabled selection and carry forward user-added files.
Edited or missing managed files, links and conflicts with user-added files block
the update and leave the installed version unchanged. Retired package files are
removed only when they still match the installed receipt.

Replacement is staged beside the mod. A recovery record is written before the
old directory is renamed to a unique backup. Promotion failure restores the
backup immediately when possible. On restart, or when selecting an installation,
an interrupted replacement with a missing destination restores the previous
folder before the saved mod selection is resolved. Uncertain recovery copies
and staging directories are preserved and their locations are reported. A
successful update removes its unchanged backup and recovery record.

Tests cover verified replacement, removed files, user-added settings, edited-file
and checksum failures, file conflicts, interrupted directory swaps, startup
recovery and preservation of the active mod selection.

## Portable Windows test builds

After building and testing the matching MinGW configuration:

```powershell
. ./dev.ps1
./launcher/gui/tools/package-windows.ps1
```

The script writes a timestamped directory, ZIP and SHA-256 file under
`artifacts/portable/`. It deploys Qt QML/plugins and compiler runtime libraries,
materialises the backend's private DLL assembly, includes the offline map pack,
and collects licence notices and SDK software bills of materials. The archive
contains independent files rather than build-directory links. BUILD-INFO.json
records the source revision and whether the checkout contained local changes.

Create desktop shortcut.cmd creates an optional shortcut using the executable's
icon and IW4x.Launcher taskbar identity. It does not register the game protocol
or modify Steam shortcuts. Packaging does not publish or upload a release.

See PORTABLE-TESTING.md for runtime and separate-machine verification.

For setup EXEs, Linux AppImages and the GitHub Actions release workflow, see
[RELEASING.md](RELEASING.md). macOS uses the Windows build through
[Wineskin/CrossOver](MACOS-WINESKIN.md). Wine is detected at startup and uses
software rendering automatically; `--no-3d` explicitly selects that fallback.

To verify the actual ZIP after packaging, run:

```powershell
./launcher/gui/tools/test-portable-windows.ps1 -Archive <path-to-zip>
```

It verifies the SHA-256, extracts into a fresh path containing spaces, removes
development paths from the environment, audits loaded Qt/backend DLL locations,
renders native 3D and the Windows software fallback, and checks the shortcut
icon and taskbar identity. It leaves the extracted copy and logs for review.

### Saved servers and mod profiles

The server browser has All servers, Favourites and Recent views. Use the star
beside a server to save it. Saved servers remain available if they disappear
from the master list; their status is shown as Not listed. Recent keeps the
last 30 distinct server addresses, newest first, after the launcher successfully
starts the game for a server join. It does not claim that the game connected.
Clear recent removes that history without removing favourites.

Join a friend accepts a shared host:port address or an iw4x:// link. Ask the
friend to use Copy on their server row. No friend account or presence service
is required. Addresses are validated before launch.

Mods has named profiles scoped to the selected game directory. Save new stores
the enabled full-mod folder (or mods disabled) and launch arguments. Apply
restores them for the next Play. A profile whose mod is no longer installed is
rejected with a message. Camo selections continue to use the separate camo
configuration/presets; a profile does not change or reinstall those files.

Client favourites can be imported from the selected game's
`players/favourites.json` using Servers > Favourites > Import game favourites.
Import merges valid addresses into the launcher list, deduplicates them and
keeps the client's file unchanged. It is an explicit import, so removing a
launcher favourite does not immediately re-add it. Recent remains launcher
join history; browsing/discovery cache entries are not treated as played servers.
