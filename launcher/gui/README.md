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
slow camera movement and a matching static fallback. Choose a favourite on Home or in Settings; it is saved automatically. Ship `launcher-maps.rcc` beside the GUI executable. Only the selected map is loaded into memory. See [scene provenance and regeneration](resources/HERO.md).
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
available. Pause/resume and mid-install cancellation are not exposed because the
complete multi-stage workflow does not yet have those guarantees.

Directory, architecture, launch arguments, parallel download limit, x86
prereleases and update-before-Play preferences persist under Qt's per-user
`IW4x/LauncherGUI` settings. Arguments use `QProcess::splitCommand` and are passed
as individual arguments, never a shell command. Logs go to `logs/` under Qt's
AppLocalDataLocation and are available from Downloads or Settings. There is no
process-wide working-directory change. GUI self-update and shortcut generation
remain deferred until GUI-specific release assets and command-line handling are
defined; upstream CLI self-update must not replace a GUI with a CLI release.

The GUI-enabled `session-test` uses temporary game/settings directories and a
local HTTP fixture. It exercises staged file installation, ZIP extraction and
the existing x86 path mapping, headless progress, invalid-root rejection,
installation locking, settings persistence and unsafe-address rejection.
On Windows, copies of a standalone process probe stand in for both game clients to
check asynchronous failure/retry, real native process spawning, working
directory, argument boundaries and x86 server Join without altering the saved
x64 preference. Tests never install into a real game directory or start IW4x.

Qt runtime deployment and Linux packaging are later phases. Developer runs
need the Qt bin directory on PATH and its plugins/QML modules available in
the SDK. Windows releases should stage and verify `windeployqt --qmldir
launcher/gui/qml` output and licensing notices. Do not apply the CLI's glibc
floor/static-runtime promise to the Qt GUI without checking Qt's own minimum
system requirements. This repository currently has no CI workflows; upstream
release scripts package the CLI and are left unchanged.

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
