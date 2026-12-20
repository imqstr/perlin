"""Extend a published release only if its manifest still belongs to this run."""
import json
import os
from pathlib import Path

from collect_release import check_package
from downloads_json import file_entry

NAME = 'Perlin-xbox-x64.zip'


def attach(manifest, package, repo, tag, commit, run):
    if (manifest['tag'], manifest['commit'], manifest['run']) != (tag, commit, run):
        raise ValueError('Release changed since publication, refusing to attach Xbox')
    if package.name != NAME:
        raise ValueError('Unexpected Xbox package name')
    check_package(package)
    files = [entry for entry in manifest['files'] if entry['name'] != NAME]
    files.append(file_entry(package, repo, tag))
    manifest['files'] = sorted(files, key=lambda entry: entry['name'])


def main():
    path = Path('downloads.json')
    manifest = json.loads(path.read_text())
    attach(manifest, Path('xbox') / NAME, os.environ['GITHUB_REPOSITORY'], os.environ['RELEASE_TAG'],
           os.environ['PERLIN_SOURCE_SHA'], int(os.environ['GITHUB_RUN_NUMBER']))
    path.write_text(json.dumps(manifest, indent=2) + '\n')
    Path('SHA256SUMS.txt').write_text(''.join(
        f"{entry['sha256']}  {entry['name']}\n" for entry in manifest['files']))
    notes = Path('release-notes.md')
    text = notes.read_text().replace('| xbox | Published separately if successful |', '| xbox | success |')
    item = f'- `{NAME}`'
    if item not in text:
        text = text.replace('Available packages:\n', f'Available packages:\n{item}\n', 1)
    notes.write_text(text)


if __name__ == '__main__':
    main()
