#!/usr/bin/env python3
"""Import a locally obtained Bedrock Dedicated Server ZIP as Perlite's runtime data.

The server executable is neither extracted nor redistributed. The Minecraft EULA
applies to the imported data. Use a NEW destination; existing packs are untouched.
"""
import argparse
import hashlib
import re
import shutil
import struct
import tempfile
from pathlib import Path, PurePosixPath
from zipfile import ZipFile

MAGIC = 0x267052A0B125277D
PACK = re.compile(r"vanilla(?:_(\d+(?:\.\d+)*))?\Z")
KINDS = {"features", "feature_rules", "spawn_groups"}


def version(name):
    match = PACK.fullmatch(name)
    if not match:
        return None
    return tuple(map(int, match[1].split("."))) if match[1] else ()


def safe(name):
    if not name or '\\' in name or ':' in name or '\x00' in name:
        raise ValueError(f"unsafe archive path: {name!r}")
    parts = name.split('/')
    if any(part in ('', '.', '..') for part in parts):
        raise ValueError(f"unsafe archive path: {name!r}")
    return PurePosixPath(*parts)


def read_brarchive(data):
    if len(data) < 16:
        raise ValueError("truncated brarchive header")
    magic, count, _ = struct.unpack_from('<QII', data)
    base = 16 + count * 256
    if magic != MAGIC or base > len(data):
        raise ValueError("invalid brarchive magic or table")
    for i in range(count):
        start = 16 + i * 256
        length = data[start]
        if not 1 <= length <= 247:
            raise ValueError("invalid brarchive entry name length")
        name = str(safe(data[start + 1:start + 1 + length].decode('utf-8')))
        off, size = struct.unpack_from('<II', data, start + 248)
        if base + off + size > len(data):
            raise ValueError("invalid brarchive entry range")
        yield name, memoryview(data)[base + off:base + off + size]


def import_pack(archive, destination):
    destination = Path(destination).absolute()
    if destination.exists() or destination.is_symlink():
        raise FileExistsError(f"destination already exists: {destination}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    part = Path(tempfile.mkdtemp(prefix=destination.name + '.part-', dir=destination.parent))
    files = set()
    try:
        def write(name, data):
            out = part.joinpath(*safe(name).parts)
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_bytes(data)
            files.add(name)

        with ZipFile(archive) as z:
            packs = {}
            definitions = []
            for info in z.infolist():
                if info.is_dir():
                    continue
                name = info.filename.replace('\\', '/')
                # Allow a single wrapper directory, as in the upstream extractor.
                parts = name.split('/')
                if 'behavior_packs' in parts:
                    i = parts.index('behavior_packs')
                    if len(parts) < i + 4 or version(parts[i+1]) is None:
                        continue
                    rel = '/'.join(parts[i+2:])
                    safe(rel)
                    packs.setdefault(parts[i+1], []).append((rel, info))
                elif 'definitions' in parts:
                    i = parts.index('definitions')
                    if len(parts) > i+2 and parts[i+1] in KINDS:
                        rel = '/'.join(parts[i+1:])
                        safe(rel)
                        definitions.append((rel, info))
            if 'vanilla' not in packs:
                raise ValueError('base vanilla behavior pack not found')
            for name in sorted(packs, key=version):
                entries = packs[name]
                loose = {rel: info for rel, info in entries if not rel.startswith('__brarchive/')}
                for rel, info in entries:
                    if not (rel.startswith('__brarchive/') and rel.endswith('.brarchive')):
                        continue
                    folder = rel[len('__brarchive/'):-len('.brarchive')]
                    for entry, data in read_brarchive(z.read(info)):
                        path = folder + '/' + entry
                        if path not in loose:
                            write(path, data)
                for rel, info in sorted(loose.items()):
                    write(rel, z.read(info))
            # Built-in definitions are fallbacks; modern vanilla packs override them.
            for rel, info in definitions:
                if rel not in files:
                    write(rel, z.read(info))
        for folder in ('entities', 'shapes', 'biomes', 'spawn_rules', 'features', 'feature_rules'):
            if not (part / folder).is_dir() or not any((part / folder).iterdir()):
                raise ValueError(f'incomplete import: missing {folder}')
        match = re.fullmatch(r'bedrock-server-([0-9.]+)\.zip', Path(archive).name)
        ver = match[1] if match else 'local'
        digest = hashlib.sha256()
        with open(archive, 'rb') as file:
            for chunk in iter(lambda: file.read(1024 * 1024), b''):
                digest.update(chunk)
        (part / '.source').write_text(f'bds-pack 5 {ver}\n', encoding='utf-8')
        (part / '.archive-sha256').write_text(digest.hexdigest() + '\n', encoding='utf-8')
        # Refuse to replace an existing destination even if another import won the race.
        if destination.exists() or destination.is_symlink():
            raise FileExistsError(f'destination already exists: {destination}')
        part.rename(destination)
        return len(files)
    finally:
        if part.exists():
            shutil.rmtree(part)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path, help='local BDS .zip')
    parser.add_argument('destination', type=Path, help='new runtime pack directory')
    args = parser.parse_args()
    try:
        count = import_pack(args.archive, args.destination)
    except (OSError, ValueError, RuntimeError) as exc:
        parser.exit(1, f'import failed: {exc}\n')
    print(f'Imported {count} files into {args.destination.absolute()}')
    print('Set PERLITE_VANILLA_PACK to this directory and PERLITE_OFFLINE=1 to pin it.')


if __name__ == '__main__':
    main()
