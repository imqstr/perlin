"""Publish a rolling, package-specific rollback index outside the live updater feed."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from attach_optional import attach, package_name
from collect_release import MANAGED_PACKAGES

TAG = 'nightly-history'
LIMIT = 10
PACKAGES = {name for name in MANAGED_PACKAGES
            if not name.endswith(('-symbols.zip', '-portable.zip', '.dmg', '-web.zip'))}


def gh(*args):
    return subprocess.check_output(['gh', 'release', *args], text=True)


def merge(history, manifest, version, run, commit):
    if (manifest['tag'], manifest['run'], manifest['commit']) != ('nightly', run, commit):
        raise ValueError('Refusing to archive another build')
    entry = dict(manifest, version=version)
    entry['files'] = [dict(f, url=f['url'].replace('/download/nightly/', f'/download/{TAG}/{run}-'))
                      for f in manifest['files'] if f['name'] in PACKAGES]
    old = [item for item in history if item['run'] != run]
    return sorted(old + [entry], key=lambda item: item['run'], reverse=True)[:LIMIT]


def main():
    root = Path(sys.argv[1])
    run = int(os.environ['GITHUB_RUN_NUMBER'])
    commit = os.environ['PERLIN_SOURCE_SHA']
    optional = '--attach' in sys.argv
    api = 'repos/' + os.environ['GITHUB_REPOSITORY'] + '/releases'
    if subprocess.run(['gh', 'release', 'view', TAG], stdout=subprocess.DEVNULL).returncode:
        gh('create', TAG, '--target', commit, '--prerelease', '--latest=false',
           '--title', 'Nightly archive', '--notes', 'Ten recent builds for Perlin Settings. Select by build number.')
    release_id = subprocess.check_output(['gh', 'api', f'{api}/tags/{TAG}', '--jq', '.id'], text=True).strip()
    assets = set(subprocess.check_output(
        ['gh', 'api', '--paginate', f'{api}/{release_id}/assets?per_page=100', '--jq', '.[].name'],
        text=True).splitlines())
    with tempfile.TemporaryDirectory(dir=root) as work:
        index = Path(work) / 'history.json'
        history = []
        if index.name in assets:
            gh('download', TAG, '--pattern', index.name, '--dir', work)
            history = json.loads(index.read_text())
        if optional:
            manifest = next((item for item in history if item['run'] == run), None)
            if manifest is None:
                return
            attach(manifest, root / package_name(os.environ['OPTIONAL_PLATFORM']),
                    os.environ['GITHUB_REPOSITORY'], 'nightly', commit, run)
        else:
            manifest = json.loads((root / 'downloads.json').read_text())
        current = merge(history, manifest, Path('VERSION').read_text().strip(), run, commit)
        if not any(item['run'] == run for item in current):
            return
        uploads = []
        for f in manifest['files']:
            name = f['name']
            if name not in PACKAGES:
                continue
            target = Path(work) / f'{run}-{name}'
            if not (root / name).is_file():
                if target.name not in assets:
                    raise ValueError(f'Missing archived package {name}')
                continue
            os.link(root / name, target)
            uploads.append(str(target))
        if uploads:
            gh('upload', TAG, *uploads, '--clobber')
        index.write_text(json.dumps(current, indent=2) + '\n')
        gh('upload', TAG, str(index), '--clobber')
        # Never remove hand-attached assets, the live nightly or a versioned release.
        keep = {item['run'] for item in current}
        expired = {item['run'] for item in history} - keep
        for name in sorted(assets):
            number, _, package = name.partition('-')
            if number.isdecimal() and int(number) in expired and package in PACKAGES:
                gh('delete-asset', TAG, name, '--yes')


if __name__ == '__main__':
    main()
