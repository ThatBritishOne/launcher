# SPDX-License-Identifier: GPL-3.0-or-later
"""Prepare an optional, version-bound resource pack beside the core download."""
import hashlib
import json
from pathlib import Path
import shutil
import sys

source, metadata_dir, output_dir, version, platform = sys.argv[1:]
source = Path(source)
output = Path(output_dir)
output.mkdir(parents=True, exist_ok=True)
asset = 'IW4x-backgrounds-' + platform + '.rcc'
hasher = hashlib.sha256()
with source.open('rb') as stream:
    for chunk in iter(lambda: stream.read(1024 * 1024), b''):
        hasher.update(chunk)
digest = hasher.hexdigest()
shutil.copyfile(source, output / asset)
(output / (asset + '.sha256')).write_text(digest + '  ' + asset + '\n')
(Path(metadata_dir) / 'background-pack.json').write_text(json.dumps({
    'version': version, 'asset': asset, 'size': source.stat().st_size, 'sha256': digest
}, indent=2))
