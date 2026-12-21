"""Extend a published release only if its manifest still belongs to this run."""
import json
import os
from pathlib import Path

from collect_release import check_package
from downloads_json import file_entry

PACKAGES = {p: (f'Perlin-{p}-x64.zip',) for p in ('xbox', 'freebsd', 'openbsd', 'netbsd')}
PACKAGES['macos-x64'] = ('Perlin-macos-x64.zip', 'Perlin-macos-x64.dmg')


def package_name(platform):
    if platform not in PACKAGES:
        raise ValueError('Unexpected optional platform')
    # Rollback archives only retain the updater package.
    return PACKAGES[platform][0]


def attach(manifest, package, repo, tag, commit, run):
    if (manifest['tag'], manifest['commit'], manifest['run']) != (tag, commit, run):
        raise ValueError('Release changed since publication, refusing to attach package')
    if package.name not in {n for names in PACKAGES.values() for n in names}:
        raise ValueError('Unexpected optional package name')
    check_package(package)
    files = [entry for entry in manifest['files'] if entry['name'] != package.name]
    files.append(file_entry(package, repo, tag))
    manifest['files'] = sorted(files, key=lambda entry: entry['name'])


def main():
    platform = os.environ['OPTIONAL_PLATFORM']
    names = PACKAGES[platform]
    path = Path('downloads.json')
    manifest = json.loads(path.read_text())
    for name in names:
        attach(manifest, Path('optional') / name, os.environ['GITHUB_REPOSITORY'], os.environ['RELEASE_TAG'],
               os.environ['PERLIN_SOURCE_SHA'], int(os.environ['GITHUB_RUN_NUMBER']))
    path.write_text(json.dumps(manifest, indent=2) + '\n')
    Path('SHA256SUMS.txt').write_text(''.join(
        f"{entry['sha256']}  {entry['name']}\n" for entry in manifest['files']))
    notes = Path('release-notes.md')
    text = notes.read_text().replace(f'| {platform} | Published separately if successful |', f'| {platform} | success |')
    for name in names:
        item = f'- `{name}`'
        if item not in text:
            text = text.replace('Available packages:\n', f'Available packages:\n{item}\n', 1)
    notes.write_text(text)


if __name__ == '__main__':
    main()
