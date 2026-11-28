#!/usr/bin/env python3
# Copyright (c) the IW4x authors (see the AUTHORS file).
# SPDX-License-Identifier: GPL-3.0-or-later
"""Vendor all website map bundles. Python 3.10+ and FFmpeg; no runtime network."""
import argparse
import concurrent.futures
import hashlib
import html
import json
from pathlib import Path
import subprocess
import time
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
REVISION = '8f367ef2214fb16141c9fbd35f8d4f8363ea0429'
REPOSITORY = 'iw4x/website'
PREFIX = 'www/hero/maps/'
NAMES = {'mp_afghan': 'Afghan', 'mp_boneyard': 'Scrapyard', 'mp_brecourt': 'Wasteland',
         'mp_checkpoint': 'Karachi', 'mp_derail': 'Derail', 'mp_estate': 'Estate',
         'mp_favela': 'Favela', 'mp_highrise': 'Highrise', 'mp_invasion': 'Invasion',
         'mp_nightshift': 'Skidrow', 'mp_quarry': 'Quarry', 'mp_rundown': 'Rundown',
         'mp_rust': 'Rust', 'mp_subbase': 'Sub Base', 'mp_terminal': 'Terminal',
         'mp_underpass': 'Underpass'}
DEFAULT_GRADE = {'lmScale': .6, 'sunScale': 3.4, 'sunTint': [1.2, .92, .68],
                 'exposure': 1.3, 'skyExposure': 1., 'skyYaw': 0., 'ambient': [.25, .28, .34],
                 'fogColor': [.11, .13, .17], 'fogSunColor': [.85, .6, .35],
                 'fogDensity': .0014, 'fogHeight': 0., 'skyFog': 0., 'modelLight': 1.}

def destination(map_id):
    return ROOT / 'resources' / ('highrise' if map_id == 'mp_highrise' else f'maps/{map_id}')

def get(url):
    for attempt in range(4):
        try:
            request = urllib.request.Request(url, headers={'User-Agent': 'IW4x-launcher-asset-sync'})
            with urllib.request.urlopen(request, timeout=60) as response:
                return response.read()
        except Exception:
            if attempt == 3:
                raise
            time.sleep(2 ** attempt)

def blob(data):
    return hashlib.sha1(f'blob {len(data)}\0'.encode() + data).hexdigest()

def collection():
    entries = ['<RCC>']
    conversions = []
    for map_id in NAMES:
        folder = destination(map_id)
        source = json.loads((folder / 'source.json').read_text(encoding='utf-8'))
        entries.append(f'  <qresource prefix="/hero/maps/{map_id}">')
        for name in sorted(source['files']):
            path = folder / name
            alias = name
            if name.endswith('.webp'):
                path = folder / 'tex-png' / (Path(name).stem + '.png')
                alias = 'tex/' + path.name
                conversions.append((folder / name, path))
            relative = path.relative_to(ROOT).as_posix()
            entries.append(f'    <file alias="{html.escape(alias)}">{html.escape(relative)}</file>')
        entries.append(f'    <file alias="shot.json">{folder.relative_to(ROOT).as_posix()}/shot.json</file>')
        if (folder / 'fallback.jpg').exists():
            entries.append(f'    <file alias="fallback.jpg">{folder.relative_to(ROOT).as_posix()}/fallback.jpg</file>')
        entries.append('  </qresource>')
    def convert(pair):
        source, target = pair
        if target.exists() and target.stat().st_mtime >= source.stat().st_mtime:
            return
        target.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-threads', '1',
                        '-i', str(source), '-frames:v', '1', '-threads', '1', '-compression_level', '9',
                        '-pred', 'mixed', '-update', '1', str(target)], check=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(convert, conversions))
    entries.append('</RCC>')
    (ROOT / 'hero.qrc').write_text('\n'.join(entries) + '\n', encoding='utf-8')
    print(f'Resource collection: {len(NAMES)} maps, {len(conversions)} textures', flush=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('revision', nargs='?', default=REVISION)
    parser.add_argument('--resources-only', action='store_true')
    args = parser.parse_args()
    if args.resources_only:
        collection()
        return
    api = f'https://api.github.com/repos/{REPOSITORY}'
    revision = json.loads(get(f'{api}/commits/{args.revision}'))['sha']
    tree = json.loads(get(f'{api}/git/trees/{revision}?recursive=1'))
    if tree.get('truncated'):
        raise ValueError('Upstream tree is truncated')
    shots = json.loads(get(f'https://raw.githubusercontent.com/{REPOSITORY}/{revision}/www/hero/shots.json'))
    for map_id in NAMES:
        folder = destination(map_id)
        folder.mkdir(parents=True, exist_ok=True)
        files = [item for item in tree['tree'] if item['type'] == 'blob' and item['path'].startswith(PREFIX + map_id + '/')]
        if not files or map_id not in shots:
            raise ValueError(f'Missing upstream scene: {map_id}')
        def download(item):
            name = item['path'][len(PREFIX + map_id + '/'):]
            target = (folder / name).resolve()
            if not target.is_relative_to(folder.resolve()):
                raise ValueError('Asset path escaped destination')
            if target.exists() and blob(target.read_bytes()) == item['sha']:
                return 0
            data = get(f'https://raw.githubusercontent.com/{REPOSITORY}/{revision}/{item["path"]}')
            if blob(data) != item['sha']:
                raise ValueError(f'Git blob checksum differs: {name}')
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            return len(data)
        with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
            size = sum(pool.map(download, files))
        source = {'repository': REPOSITORY, 'revision': revision, 'map': map_id,
                  'files': {item['path'][len(PREFIX + map_id + '/'):]: item['sha'] for item in files}}
        (folder / 'source.json').write_text(json.dumps(source, indent=2) + '\n', encoding='utf-8')
        shot = dict(shots[map_id])
        shot['grade'] = {**DEFAULT_GRADE, **shot.get('grade', {})}
        (folder / 'shot.json').write_text(json.dumps(shot, indent=2) + '\n', encoding='utf-8')
        print(f'{NAMES[map_id]}: verified {len(files)} assets, downloaded {size / 1048576:.1f} MiB', flush=True)
    collection()

if __name__ == '__main__':
    main()
