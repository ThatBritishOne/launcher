#!/usr/bin/env python3
"""Reject AppDirs whose bundled ELF dependencies exceed the release glibc floor."""
import pathlib
import re
import subprocess
import sys


def audit(root, floor=(2, 36)):
    failures = []
    visited = set()
    count = 0
    highest = (0, 0)
    for path in pathlib.Path(root).rglob('*'):
        if not path.is_file() or path.resolve() in visited:
            continue
        visited.add(path.resolve())
        with path.open('rb') as stream:
            if stream.read(4) != b'\x7fELF':
                continue
        count += 1
        output = subprocess.check_output(['readelf', '--version-info', str(path)], text=True)
        versions = [tuple(map(int, item.split('.'))) for item in re.findall(r'Name: GLIBC_([0-9.]+)', output)]
        required = max(versions, default=(0, 0))
        highest = max(highest, required)
        if required > floor or 'Name: GLIBC_PRIVATE' in output:
            failures.append(f'{path}: requires GLIBC_{".".join(map(str, required))}')
    if not count:
        raise RuntimeError('No ELF files found in the packaged AppDir')
    if failures:
        raise RuntimeError('Bundled files exceed the glibc compatibility floor:\n' + '\n'.join(failures))
    print(f'Checked {count} ELF files; highest GLIBC requirement: {".".join(map(str, highest))}; floor: {".".join(map(str, floor))}')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('usage: audit-linux-abi.py <AppDir>')
    try:
        audit(sys.argv[1])
    except (RuntimeError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error))
