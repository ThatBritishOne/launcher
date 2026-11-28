# Portable build verification

The local runtime check removes Qt, QML and compiler directories from PATH and
clears Qt/QML plugin-path overrides. It starts a package extracted from its ZIP,
exercises the embedded pages and native Direct3D scene, and creates a shortcut
inside the test directory. The shortcut target, icon and AppUserModelID must
match the packaged launcher. Tests use isolated settings and temporary fixtures.
This catches missing deployment files; it does not substitute for a separate PC.

## Separate Windows PC or VM

Extract the whole ZIP without installing Qt, MinGW or build2. Keep its directory
structure intact. The following checks still require a separate machine and an
owned Steam copy of Modern Warfare 2 (2009):

- Start the launcher directly and from its optional desktop shortcut. Verify
  branded taskbar identity and window controls.
- Resize between compact, maximised and high-DPI windows. Browse map backgrounds
  and test the static fallback with --no-3d.
- Browse servers and the remote mod catalogue, then repeat catalogue browsing
  without network access to check the saved catalogue.
- Select the Steam game folder. Install/update each supported client, observe
  download progress and launch a private match. Verify retry after a failed
  network operation. Join a server and check its required mod.
- Use a separate test catalogue with two versions of a small mod. Install and
  enable version 1, update to version 2, and confirm the selection is preserved.
  Repeat after editing a managed file: the update should leave it unchanged.
  Add a personal settings file and verify a successful update preserves it.

Record the ZIP SHA-256, BUILD-INFO.json, Windows version and display scaling with
results. The portable artifact is a test build, not a claim of completed
clean-machine or in-game validation.
