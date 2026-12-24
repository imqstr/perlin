#!/usr/bin/env python3
"""Partial-release regressions, independent of GitHub and C++ dependencies."""
import importlib.util
import json
import os
import subprocess
import sys
import pathlib
import tempfile
import unittest
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/package'))
import attach_optional
import nightly_history
import collect_release as release


version_spec = importlib.util.spec_from_file_location('release_version', ROOT / 'tools/package/release_version.py')
versions = importlib.util.module_from_spec(version_spec)
version_spec.loader.exec_module(versions)


class NightlyHistory(unittest.TestCase):
    def test_retention_and_late_xbox(self):
        history = []
        for run in range(1, 12):
            manifest = dict(tag='nightly', run=run, commit='a' * 40, files=[
                dict(name='Perlin.apk', url='https://github.com/x/y/releases/download/nightly/Perlin.apk')])
            history = nightly_history.merge(history, manifest, '0.1.0', run, manifest['commit'])
        self.assertEqual([item['run'] for item in history], list(range(11, 1, -1)))
        self.assertTrue(history[0]['files'][0]['url'].endswith('/nightly-history/11-Perlin.apk'))
        manifest['files'].append(dict(name='Perlin-xbox-x64.zip', url='/download/nightly/Perlin-xbox-x64.zip'))
        history = nightly_history.merge(history, manifest, '0.1.0', 11, manifest['commit'])
        self.assertEqual(len(history), 10)
        self.assertEqual(len(history[0]['files']), 2)
        with self.assertRaises(ValueError):
            nightly_history.merge(history, manifest, '0.1.0', 11, 'b' * 40)


class ReleaseVersions(unittest.TestCase):
    def test_channels(self):
        self.assertEqual(versions.release_tag('main', '0.1.0\n', None), 'v0.1.0')
        self.assertEqual(versions.release_tag('main', '0.1.0', '0.1.0\n'), '')
        self.assertEqual(versions.release_tag('main', '0.10.0', '0.9.9'), 'v0.10.0')
        self.assertEqual(versions.release_tag('main', '0.1.0', None, nightly=True), 'nightly')
        self.assertEqual(versions.release_tag('main', '0.1.1', '0.1.0', nightly=True), 'nightly')
        self.assertEqual(versions.release_tag('dev', '0.1.0', None, nightly=True), '')
        self.assertEqual(versions.release_tag('feature', '0.1.0', None), '')

    def test_invalid_or_decreasing_versions(self):
        for value in ('0.0.9', '0.01.1', 'v0.2.0', '0.1', '0.1.1-nightly', '0.1.1\ntag=nightly'):
            with self.subTest(value=value), self.assertRaises(ValueError):
                versions.release_tag('main', value, '0.1.0')


class ReleaseAssets(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = pathlib.Path(self.tmp.name)
        self.packages = self.root / 'packages'
        self.folders = self.root / 'folders'
        self.out = self.root / 'release'
        self.packages.mkdir()
        self.folders.mkdir()

    def make_zip(self, name, file='Perlin', data='application'):
        with zipfile.ZipFile(self.packages / name, 'w') as z:
            z.writestr(file, data)

    def collect(self):
        return release.collect(self.packages, self.folders, self.out)

    def test_late_xbox_package(self):
        manifest = {'tag': 'nightly', 'commit': 'a' * 40, 'run': 17,
                    'files': [{'name': 'Perlin.apk', 'sha256': 'x' * 64}]}
        self.make_zip(attach_optional.package_name('xbox'), 'Perlin-xbox-x64.appx')
        path = self.packages / attach_optional.package_name('xbox')
        for tag, sha, run in [('nightly', 'b' * 40, 17), ('v0.1.0', 'a' * 40, 17), ('nightly', 'a' * 40, 18)]:
            with self.assertRaisesRegex(ValueError, 'Release changed'):
                attach_optional.attach(manifest, path, 'example/perlin', tag, sha, run)
        self.assertEqual(len(manifest['files']), 1)
        for _ in range(2):
            attach_optional.attach(manifest, path, 'example/perlin', 'nightly', 'a' * 40, 17)
        xbox, apk = manifest['files']
        self.assertEqual(apk['sha256'], 'x' * 64)
        self.assertEqual((xbox['platform'], xbox['arch'], xbox['kind']), ('xbox', 'x64', 'appx'))
        self.assertEqual(xbox['url'], 'https://github.com/example/perlin/releases/download/nightly/' + path.name)

    def test_late_intel_mac_release_and_rollback(self):
        manifest = dict(tag='nightly', commit='a' * 40, run=17, files=[])
        self.packages.rename(self.root / 'optional')
        self.packages = self.root / 'optional'
        self.make_zip('Perlin-macos-x64.zip')
        (self.packages / 'Perlin-macos-x64.dmg').write_bytes(b'disk image')
        (self.root / 'downloads.json').write_text(json.dumps(manifest))
        notes = self.root / 'release-notes.md'
        notes.write_text('| macos-x64 | Published separately if successful |\nAvailable packages:\n')
        env = dict(os.environ, OPTIONAL_PLATFORM='macos-x64', RELEASE_TAG='nightly',
                   GITHUB_REPOSITORY='example/perlin', PERLIN_SOURCE_SHA=manifest['commit'],
                   GITHUB_RUN_NUMBER='17')
        for _ in range(2):
            subprocess.run([sys.executable, attach_optional.__file__], cwd=self.root, env=env, check=True)
        live = json.loads((self.root / 'downloads.json').read_text())
        self.assertEqual([f['name'] for f in live['files']], ['Perlin-macos-x64.dmg', 'Perlin-macos-x64.zip'])
        self.assertIn('| macos-x64 | success |', notes.read_text())
        for f in live['files']:
            self.assertEqual(notes.read_text().count(f['name']), 1)
            self.assertIn(f['sha256'], (self.root / 'SHA256SUMS.txt').read_text())
        history = nightly_history.merge([], live, '0.1.0', 17, manifest['commit'])
        self.assertEqual([f['name'] for f in history[0]['files']], ['Perlin-macos-x64.zip'])

    def test_independent_late_packages(self):
        manifest = dict(tag='nightly', commit='a' * 40, run=17, files=[])
        for platform in ('openbsd', 'xbox', 'freebsd', 'netbsd'):
            name = f'Perlin-{platform}-x64.zip'
            self.make_zip(name)
            for _ in range(2):
                attach_optional.attach(manifest, self.packages / name, 'example/perlin',
                                       'nightly', 'a' * 40, 17)
        self.assertEqual([f['platform'] for f in manifest['files']],
                         ['freebsd', 'netbsd', 'openbsd', 'xbox'])
        with self.assertRaisesRegex(ValueError, 'Unexpected optional'):
            attach_optional.attach(manifest, self.packages / 'Perlin-linux-x64.zip',
                                   'example/perlin', 'nightly', 'a' * 40, 17)

    def test_one_platform_without_web_or_symbols(self):
        self.make_zip('Perlin-linux-x64.zip')
        self.assertEqual(self.collect(), ['Perlin-linux-x64.zip'])

    def test_web_only(self):
        d = self.folders / 'Perlin-web'
        d.mkdir()
        (d / 'index.html').write_text('Perlin')
        self.assertEqual(self.collect(), ['Perlin-web.zip'])

    def test_symbols_are_not_a_build(self):
        d = self.folders / 'Perlin-windows-x64-symbols'
        d.mkdir()
        (d / 'Perlin.pdb').write_text('symbol')
        with self.assertRaisesRegex(ValueError, 'no usable'):
            self.collect()

    def test_no_builds(self):
        with self.assertRaisesRegex(ValueError, 'no usable'):
            self.collect()

    def test_invalid_web(self):
        d = self.folders / 'Perlin-web'
        d.mkdir()
        (d / 'readme.txt').write_text('not a build')
        with self.assertRaisesRegex(ValueError, 'index.html'):
            self.collect()

    def test_nested_zip(self):
        self.make_zip('Perlin-linux-x64.zip', 'Perlin-linux-x64.zip')
        with self.assertRaisesRegex(ValueError, 'another zip'):
            self.collect()

    def test_duplicate_assets(self):
        self.make_zip('Perlin-linux-x64.zip')
        nested = self.packages / 'nested'
        nested.mkdir()
        (nested / 'Perlin-linux-x64.zip').write_bytes((self.packages / 'Perlin-linux-x64.zip').read_bytes())
        with self.assertRaisesRegex(ValueError, 'duplicate'):
            self.collect()

    def test_update_manifest_for_tagged_installer(self):
        self.out.mkdir()

        (self.out / 'Perlin-windows-arm64.msi').write_bytes(b'abc')
        raw = subprocess.check_output(
            [sys.executable, ROOT / 'tools/package/downloads_json.py',
             self.out, 'example/perlin', 'v1.2.3', 'a' * 40],
            env=dict(os.environ, GITHUB_RUN_NUMBER='713'),
        )
        manifest = json.loads(raw)
        self.assertEqual((manifest['tag'], manifest['commit'], manifest['run']), ('v1.2.3', 'a' * 40, 713))
        entry, = manifest['files']
        self.assertEqual((entry['arch'], entry['kind']), ('arm64', 'msi'))
        self.assertEqual(entry['sha256'], 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad')
        self.assertTrue(entry['url'].endswith('/v1.2.3/Perlin-windows-arm64.msi'))

    def test_android_release_downloads(self):
        names = ('Perlin.apk', 'Perlin-android-arm32.apk', 'Perlin-android-x64.apk', 'Perlin-linux-x64.zip')
        for name in names:
            self.make_zip(name)
        self.collect()
        raw = subprocess.check_output(
            [sys.executable, ROOT / 'tools/package/downloads_json.py',
             self.out, 'example/perlin', 'nightly', 'a' * 40],
        )
        manifest = json.loads(raw)
        links = [line for line in release.android_downloads(manifest) if line.startswith('- ')]
        self.assertIn('Galaxy S21 FE', links[0])
        self.assertTrue(links[0].endswith('/nightly/Perlin.apk)'))
        self.assertTrue(links[1].endswith('/nightly/Perlin-android-arm32.apk)'))
        self.assertTrue(links[2].endswith('/nightly/Perlin-android-x64.apk)'))
        self.assertEqual(len(links), 3)

        manifest['files'] = [entry for entry in manifest['files'] if entry['arch'] != 'arm64']
        self.assertNotIn('Perlin.apk', '\n'.join(release.android_downloads(manifest)))
        manifest['files'] = [entry for entry in manifest['files'] if entry['platform'] != 'android']
        self.assertEqual(release.android_downloads(manifest), [])

    def test_stale_assets(self):
        self.assertEqual(release.stale_assets(
            ['Perlin.ipa', 'Perlin.apk', 'Perlin-linux-x64.zip', 'Perlin-windows-x64-symbols.zip', 'altstore-source.json', 'downloads.json', 'manual.pdf', 'Perlin-manual.zip'],
            {'Perlin-linux-x64.zip', 'downloads.json'}),
            ['Perlin-windows-x64-symbols.zip', 'Perlin.apk', 'Perlin.ipa', 'altstore-source.json'])

    def test_mixed_release(self):
        self.make_zip('Perlin-linux-x64.zip')
        self.make_zip('Perlin.apk', 'AndroidManifest.xml')
        (self.packages / 'unrelated.zip').write_text('ignore')
        d = self.folders / 'Perlin-windows-x64-symbols'
        d.mkdir()
        (d / 'Perlin.pdb').write_text('symbol')
        self.assertEqual(self.collect(), ['Perlin-linux-x64.zip', 'Perlin-windows-x64-symbols.zip', 'Perlin.apk'])


if __name__ == '__main__':
    unittest.main()
