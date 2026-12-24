#!/usr/bin/env python3
"""Collect local BDS automation/openable observations in temporary flat worlds.

Use a stopped, dedicated BDS extraction only. Never point this script at an
active or production server. A lock prevents concurrent reference probes.
The existing server.properties bytes are restored even when a probe fails.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import time
import uuid


def capture(base, script, output, version, port, offline):
    exe = base / ('bedrock_server.exe' if os.name == 'nt' else 'bedrock_server')
    properties = base / 'server.properties'
    uid = str(uuid.uuid4())
    name = 'perlite-auto-reference-' + uid
    world = base / 'worlds' / name
    pack = base / 'development_behavior_packs' / name
    original = properties.read_bytes()
    process = None
    log_path = output.with_name(output.stem + '.' + script.stem + '.log')
    env = dict(os.environ)
    if os.name != 'nt':
        env['LD_LIBRARY_PATH'] = str(base) + (':' + env['LD_LIBRARY_PATH'] if env.get('LD_LIBRARY_PATH') else '')
    try:
        world.mkdir(parents=True)
        (pack / 'scripts').mkdir(parents=True)
        (pack / 'manifest.json').write_text(json.dumps({
            'format_version': 2,
            'header': {'name': name, 'description': 'Local reference observations', 'uuid': uid, 'version': [1, 0, 0], 'min_engine_version': [1, 21, 0]},
            'modules': [{'type': 'script', 'language': 'javascript', 'uuid': str(uuid.uuid4()), 'version': [1, 0, 0], 'entry': 'scripts/main.js'}],
            'dependencies': [{'module_name': '@minecraft/server', 'version': '2.0.0'}],
        }), encoding='utf-8')
        (world / 'world_behavior_packs.json').write_text(json.dumps([{'pack_id': uid, 'version': [1, 0, 0]}]), encoding='utf-8')
        shutil.copyfile(script, pack / 'scripts' / 'main.js')
        if script.stem in ('loot', 'fishing_loot'):
            shutil.copytree(script.parent / 'loot_tables', pack / 'loot_tables')
        text = original.decode('utf-8')
        for key, value in {
            'level-name': name, 'level-seed': '42', 'level-type': 'FLAT',
            'server-port': str(port), 'server-portv6': str(port + 1), 'enable-lan-visibility': 'false',
            'allow-list': 'false' if offline else 'true', 'online-mode': 'false' if offline else 'true',
            'content-log-console-output-enabled': 'true', 'content-log-file-enabled': 'true',
        }.items():
            text, n = re.subn(r'(?m)^' + re.escape(key) + r'=.*$', lambda _: key + '=' + value, text)
            if not n:
                text += '\n' + key + '=' + value + '\n'
        properties.write_text(text, encoding='utf-8')
        with log_path.open('w', encoding='utf-8') as log:
            process = subprocess.Popen([str(exe)], cwd=base, env=env, stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT, text=True)
            def wait_for(marker, seconds):
                deadline = time.monotonic() + seconds
                while time.monotonic() < deadline:
                    data = log_path.read_text(encoding='utf-8', errors='replace')
                    if marker in data:
                        return data
                    if process.poll() is not None:
                        raise RuntimeError(f'BDS exited; see {log_path}')
                    time.sleep(.1)
                raise RuntimeError(f'BDS probe timed out; see {log_path}')
            text = wait_for('Server started.', 60)
            actual = re.search(r'Version: ([\d.]+)', text)
            if not actual or actual.group(1) != version:
                raise RuntimeError(f'Unexpected BDS version; see {log_path}')
            process.stdin.write('tickingarea add circle 5 100 5 2 automation-probe\n')
            process.stdin.flush()
            text = wait_for('AUTOMATION_DONE', 60)
            observations = {}
            for line in text.splitlines():
                match = re.search(r'\b(AUTO_[A-Z_0-9]+) (\[.*\])$', line)
                if match:
                    observations[match[1]] = json.loads(match[2])
            expected = set(re.findall(r"console\.warn\('(AUTO_[A-Z_0-9]+) '", script.read_text())) - {'AUTO_ERROR'}
            if observations.keys() != expected:
                raise RuntimeError(f'Missing or unexpected observation keys; see {log_path}')
            process.stdin.write('stop\n')
            process.stdin.flush()
            process.wait(timeout=25)
            return observations
    finally:
        if process is not None and process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        properties.write_bytes(original)
        shutil.rmtree(pack, ignore_errors=True)
        shutil.rmtree(world, ignore_errors=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bds_dir', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--server-version', default='1.26.65.1')
    parser.add_argument('--port', type=int, default=25132)
    parser.add_argument('--isolated-offline-reference', action='store_true', help='Only in a network-isolated disposable extraction: allow startup without Minecraft services; no client connections are needed.')
    parser.add_argument('--probe', action='append', choices=('automation', 'dispenser', 'openable', 'portable_storage', 'crafter', 'animals', 'loot', 'fishing_loot'), help='Run a selected probe; repeat to run multiple. Default: automation, dispenser and openable.')
    args = parser.parse_args()
    base = args.bds_dir.resolve()
    output = args.output.resolve()
    exe = base / ('bedrock_server.exe' if os.name == 'nt' else 'bedrock_server')
    if not exe.is_file() or not (base / 'server.properties').is_file():
        parser.error('supply a dedicated unpacked BDS directory')
    if not 1024 <= args.port < 65535:
        parser.error('port must be between 1024 and 65534')
    lock = base / '.perlite-reference-probe.lock'
    try:
        fd = os.open(lock, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        os.close(fd)
    except FileExistsError:
        parser.error('another probe may be using this directory')
    try:
        output.parent.mkdir(parents=True, exist_ok=True)
        all_observations = {}
        for probe in (args.probe or ('automation', 'dispenser', 'openable')):
            script = Path(__file__).resolve().parent / 'bds_probes' / (probe + '.js')
            all_observations.update(capture(base, script, output, args.server_version, args.port, args.isolated_offline_reference))
        output.write_text(json.dumps({
            'server_version': args.server_version,
            'source': 'observed using a local BDS Script API behavior pack on a flat seed-42 world',
            'observations': all_observations,
        }, indent=2) + '\n', encoding='utf-8')
        print(f'Captured {len(all_observations)} observations in {output}')
    finally:
        lock.unlink(missing_ok=True)


if __name__ == '__main__':
    main()
