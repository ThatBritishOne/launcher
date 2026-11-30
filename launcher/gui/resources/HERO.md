# Home map scenes

The 16 base-map scenes, original textures and decoding format come from
[iw4x/website](https://github.com/iw4x/website/tree/8f367ef2214fb16141c9fbd35f8d4f8363ea0429/www/hero/maps/mp_highrise).
The website publishes these bundles using its MW2 map-conversion tooling.
Each map’s `source.json` records the immutable revision and Git blob hashes of
every upstream file. Original files are retained without modification.

The native decoder, material shaders, camera path and lighting are adapted from
the website's `www/hero/scene.js`, `main.js` and map entries in `shots.json`.
Upstream declares GPL-3.0-or-later in its manifest, matching this project. The
renderer remains attributed to the IW4x authors. Geometry and artwork retain
their upstream MW2 provenance.

The launcher renders through Qt Quick 3D, not a WebView. Its camera uses the
website's visibility-limited 220-second path. Keep the camera within that path:
the source bundle omits geometry not visible from it. All 16 website scenes are available in the optional background pack. Only the selected map is decoded into memory; changing maps releases the previous geometry. Home and Settings share a saved selection using stable map identifiers.

Textures in `highrise/tex-png/` are lossless PNG transcodes of the original WebP
files. The installed Qt SDK does not include a WebP image-format plugin. PNG
uses Qt's built-in decoder and requires no new runtime image plugin. The
separate `launcher-maps.rcc` resource pack contains PNGs, geometry and scene manifests. Ship it beside the GUI executable. The original WebPs are source assets only. Each map’s `fallback.jpg` is a still rendered by the native
scene for software rendering, disabled 3D or scene-loading failure.

Regenerate with Python 3.10+ and FFmpeg on PATH:

```powershell
python launcher/gui/tools/sync-hero.py 8f367ef2214fb16141c9fbd35f8d4f8363ea0429
# Regenerate PNGs and the resource collection without network access:
python launcher/gui/tools/sync-hero.py --resources-only
```

After building, run with `--hero-smoke-test` on a graphics-capable Windows Qt
platform. Set `IW4X_MAP_CAPTURE` to an absolute image filename to capture only
the map view, without UI overlays. The check also supports `--compact` and
`--large`, `--qhd`, `--ultrawide` and `--portrait` for resize validation. Set `IW4X_GUI_SCREENSHOT` to capture the full
window. It rejects Qt's non-3D software scene graph. `--hero-smoke-test`
accepts `--hero-map=mp_terminal` to choose a map and `--cycle-maps` to exercise live switching through all 16 scenes. The existing `--smoke-test` can still validate the static fallback using `QT_QUICK_BACKEND=software`.

Home fills the available content width, and the scene takes the height remaining
after the header, client card and footer, with a 240-pixel minimum. The logo,
text and controls keep their normal sizes. The scene render target is capped at
2560 pixels wide to bound GPU cost on large displays. Animation is
capped at approximately 30 updates per second, pauses off Home, when inactive
or when a backend operation is busy, and can be paused from the hero itself.
Windows' client-area animation preference is respected. `--no-3d` forces the
static map image on systems where a native 3D renderer is unwanted.

## Optional background downloads

Windows setup and Linux AppImage include static backgrounds for every map.
The 3D resource pack is optional: Settings > Launcher > Download 3D backgrounds.
One download includes all 16 maps. No background download runs automatically.
Downloads stream into a temporary file, are checked against the exact packaged
size and SHA-256, and are then cached per user for offline use. Cancelled or
invalid downloads leave the static backgrounds available.

Packaging writes `background-pack.json` beside the executable and publishes a
separate platform-specific `.rcc` release asset. The manifest binds downloads
to the matching stable `gui-vX.Y.Z` release; development builds do not request
unpublished assets. Publish both background assets with the installer/AppImage.
Windows' internal portable verification archive retains the pack to exercise
native 3D rendering; the public setup EXE excludes it. Existing bundled packs
are removed when Windows setup upgrades an older installation.
