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

The Linux binary targets glibc 2.39+ (Ubuntu 24.04). macOS uses the Windows
installer inside the compatibility environment documented in
[MACOS-WINESKIN.md](MACOS-WINESKIN.md). CI's Linux Wine check does not certify
gameplay or a particular Mac configuration.

The existing command-line release process remains separate from `gui-v*` tags.
