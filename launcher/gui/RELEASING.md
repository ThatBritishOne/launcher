# Launcher downloads

`.github/workflows/build-launcher.yml` builds the graphical launcher on Windows
and Linux. Pushes to `main` or `feature/gui-launcher`, pull requests, and **Actions → Build launcher
downloads → Run workflow** produce downloadable test artifacts.

The manual Run workflow button becomes available once the workflow is on the
repository's default branch. Until then, pushing to `feature/gui-launcher`
starts a build automatically.

Public downloads are release assets, so users can download an installer EXE or
AppImage directly. GitHub wraps Actions artifacts in ZIP files; those are for
build verification rather than the public download link.

## Prepare a release

Commit and push the launcher sources, packaging scripts, and workflow first.
Then tag the version you want to release:

```sh
git tag gui-v0.1.0
git push origin gui-v0.1.0
```

Use a new version tag for each release. The workflow builds both platforms,
runs tests, checks the Windows installer and standalone runtime, and checks the
Windows runtime under Wine. After all jobs succeed it creates a **draft** release
with these public assets:

- `IW4x-Launcher-windows-x64-setup.exe` and its `.sha256` file
- `IW4x-Launcher-x86_64.AppImage` and its `.sha256` file
- `MACOS-WINESKIN.md`

Review the draft and publish it from GitHub Releases. The workflow needs the
repository's Actions enabled and permission to create releases; it uses the
built-in GitHub token and needs no personal access token. Fork pull requests
only build/test, and cannot create a release.

Linux release builds use Ubuntu 22.04 and GCC 13. Packaging audits every bundled
ELF file and rejects GLIBC requirements above 2.36. Separate Ubuntu 22.04 and
Debian 12 container jobs launch the AppImage without an SDK before a release
can be prepared. Build release AppImages on this older baseline; a development
build on a newer distribution may exceed the ABI gate.

Stable tags embed their GUI version in `gui-release.json`. Publish the setup EXE
and AppImage together with their SHA-256 sidecars: the GUI updater requires both.
Development artifacts do not masquerade as a stable release and do not update
themselves from upstream CLI packages. Installer updates include the native
`iw4x-launcher-bridge.exe` helper; keep it beside the GUI in Windows deployments.

macOS uses the Windows
installer inside the compatibility environment documented in
[MACOS-WINESKIN.md](MACOS-WINESKIN.md). CI's Linux Wine check does not certify
gameplay or a particular Mac configuration.

The existing command-line release process remains separate from `gui-v*` tags.

## Testing releases

Tags `gui-vX.Y.Z-test.N` build and publish GitHub prereleases after every
platform check passes. Stable `gui-vX.Y.Z` tags still produce draft releases.
Only test builds consider published test releases for self-updates; stable
builds ignore both prerelease flags and test-version tags. Test versions sort
numerically, and a stable version follows all tests of the same version.
Background manifests support the same test version, with size and SHA-256
verification unchanged. Background assets are attached alongside installers.

For a real update check, install a locally packaged `0.1.0-test.0` baseline,
publish `gui-v0.1.0-test.1`, and use Settings > Launcher > Check for updates.
Verify installation/restart, the displayed version, a 3D pack download, then
restart offline and check the cached scene. Publishing a test tag is an
explicit opt-in to public prerelease publication; it never marks it latest.
