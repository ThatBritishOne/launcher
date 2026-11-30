#!/usr/bin/env bash
# Copyright (c) the IW4x authors (see the AUTHORS file).
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
if [[ $# != 3 || -z ${QT_ROOT:-} ]]; then
  echo "usage: QT_ROOT=<SDK> $0 <build-gui-directory> <output-directory> <version>" >&2
  exit 2
fi
build=$(realpath "$1")
mkdir -p "$2"
output=$(realpath "$2")
version=$3
[[ $version =~ ^[A-Za-z0-9._-]+$ ]] || { echo 'Invalid package version' >&2; exit 2; }
project=$(cd "$(dirname "$0")/../../.." && pwd)
appdir="$output/IW4x-Launcher.AppDir"
[[ ! -e $appdir ]] || { echo "AppDir already exists: $appdir" >&2; exit 1; }
tools="$output/deployment-tools"
mkdir -p "$tools" "$appdir/usr/bin" "$appdir/usr/share/applications" "$appdir/usr/share/icons/hicolor/256x256/apps" "$appdir/usr/share/doc/iw4x-launcher"
install -m755 "$build/iw4x-launcher-gui" "$appdir/usr/bin/iw4x-launcher-gui"
python3 "$project/launcher/gui/tools/package-backgrounds.py" "$build/launcher-maps.rcc" "$appdir/usr/bin" "$output/backgrounds" "$version" linux
cp "$project/launcher/launcher/shortcut/artwork/x86-icon.png" "$appdir/usr/share/icons/hicolor/256x256/apps/iw4x-launcher.png"
cp "$project/LICENSE.md" "$project/AUTHORS" "$appdir/usr/share/doc/iw4x-launcher/"
if [[ -f /usr/share/doc/libssl-dev/copyright ]]; then
  cp /usr/share/doc/libssl-dev/copyright "$appdir/usr/share/doc/iw4x-launcher/OpenSSL-copyright"
fi
printf '{"version":"%s","repository":"ThatBritishOne/launcher"}\n' "$version" > "$appdir/usr/bin/gui-release.json"
cat > "$appdir/usr/share/applications/iw4x-launcher.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=IW4x Launcher
Comment=Install, update and launch IW4x
Exec=iw4x-launcher-gui
Icon=iw4x-launcher
Categories=Game;
Terminal=false
StartupWMClass=iw4x-launcher-gui
DESKTOP
fetch_tool() {
  local name=$1 url=$2 checksum=$3
  curl --fail --location --retry 3 "$url" --output "$tools/$name"
  printf '%s  %s\n' "$checksum" "$tools/$name" | sha256sum --check
  chmod +x "$tools/$name"
}
fetch_tool linuxdeploy-x86_64.AppImage \
  https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage \
  c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d
fetch_tool linuxdeploy-plugin-qt-x86_64.AppImage \
  https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage \
  15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724
export APPIMAGE_EXTRACT_AND_RUN=1
export QMAKE="$QT_ROOT/bin/qmake"
export QML_SOURCES_PATHS="$project/launcher/gui/qml"
export EXTRA_PLATFORM_PLUGINS='libqoffscreen.so'
export LDAI_NO_APPSTREAM=1
export LDAI_OUTPUT="$output/IW4x-Launcher-x86_64.AppImage"
export LDAI_VERSION="$version"
export LD_LIBRARY_PATH="$QT_ROOT/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
"$tools/linuxdeploy-x86_64.AppImage" --appdir "$appdir" \
  --executable "$appdir/usr/bin/iw4x-launcher-gui" \
  --desktop-file "$appdir/usr/share/applications/iw4x-launcher.desktop" \
  --icon-file "$appdir/usr/share/icons/hicolor/256x256/apps/iw4x-launcher.png" \
  --library "$("${CXX:-g++}" -print-file-name=libstdc++.so.6)" \
  --library "$("${CC:-gcc}" -print-file-name=libgcc_s.so.1)" \
  --library "$(pkg-config --variable=libdir openssl)/libssl.so.3" \
  --library "$(pkg-config --variable=libdir openssl)/libcrypto.so.3" \
  --plugin qt --output appimage > "$output/deployment.log" 2>&1
python3 "$project/launcher/gui/tools/audit-linux-abi.py" "$appdir"
(cd "$output" && sha256sum "$(basename "$LDAI_OUTPUT")" > "$(basename "$LDAI_OUTPUT").sha256")
echo "Linux AppImage: $LDAI_OUTPUT"
