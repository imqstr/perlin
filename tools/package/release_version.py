"""Plan publication for a trusted branch push without creating or moving tags."""
import os
import re
import subprocess
from pathlib import Path


def parse_version(text):
    version = text.strip()
    if not re.fullmatch(r'(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}', version):
        raise ValueError('VERSION must contain MAJOR.MINOR.PATCH without a v prefix')
    return tuple(map(int, version.split('.')))


def release_tag(branch, current, previous, *, nightly=False):
    version = parse_version(current)
    if branch != 'main':
        return ''
    if nightly:
        return 'nightly'
    if previous is not None:
        old = parse_version(previous)
        if version == old:
            return ''
        if version < old:
            raise ValueError('Stable versions must increase')
    return 'v' + current.strip()


def main():
    branch = os.environ['GITHUB_REF_NAME']
    before = os.environ.get('BEFORE', '')
    nightly = bool(os.environ.get('NIGHTLY_COMMIT'))
    previous = None
    if branch == 'main' and not nightly and before != '0' * 40:
        subprocess.run(['git', 'fetch', '--depth=1', 'origin', before], check=True)
        if subprocess.check_output(['git', 'ls-tree', '--name-only', before, '--', 'VERSION']):
            previous = subprocess.check_output(['git', 'show', before + ':VERSION'], text=True)
    tag = release_tag(branch, Path('VERSION').read_text(), previous, nightly=nightly)
    if tag.startswith('v'):
        existing = subprocess.check_output(['git', 'ls-remote', '--refs', 'origin', 'refs/tags/' + tag])
        if existing:
            raise ValueError(f'{tag} already exists. Choose a new version instead of replacing a release.')
    with open(os.environ['GITHUB_OUTPUT'], 'a') as output:
        print(f'tag={tag}', file=output)


if __name__ == '__main__':
    main()
