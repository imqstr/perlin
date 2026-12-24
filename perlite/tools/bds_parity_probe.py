#!/usr/bin/env python3
"""Capture sampled or full-chunk primary block identifiers from a local BDS Script API world.

Use a dedicated, stopped reference server extraction, never a running server. A
unique temporary world and behavior pack are created and removed; server.properties
is restored in finally. No client, authentication bypass, or executable patching.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import uuid

from compare_bds_columns import expand_reference


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bds_dir', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--seed', type=int, default=42)
    parser.add_argument('--chunk-x', type=int, default=0)
    parser.add_argument('--chunk-z', type=int, default=0)
    parser.add_argument('--load-offset', type=int, nargs=2, choices=(-1, 0, 1), default=(0, 0),
                        metavar=('DX', 'DZ'), help='shift the ticking area in chunks while observing the same target')
    parser.add_argument('--column-step', type=int, choices=(1, 2, 4), default=4, help='1 samples every block in the chunk')
    parser.add_argument('--dimension', choices=('overworld', 'nether', 'the_end'), default='overworld')
    parser.add_argument('--nether-biomes', action='store_true', help='also capture direct biome identifiers on the four-block grid')
    parser.add_argument('--block-states', action='store_true', help='capture typed block permutations at every sampled position')
    parser.add_argument('--structure', help='structure observed in this chunk, for benchmark labeling')
    parser.add_argument('--server-version', default='1.26.65.1')
    args = parser.parse_args()
    if args.nether_biomes and args.dimension != 'nether':
        parser.error('--nether-biomes requires --dimension nether')
    base = args.bds_dir.resolve()
    exe = base / ('bedrock_server.exe' if os.name == 'nt' else 'bedrock_server')
    properties = base / 'server.properties'
    if not exe.is_file() or not properties.is_file():
        parser.error('supply an unpacked BDS directory')
    if abs(args.chunk_x) > 1874990 or abs(args.chunk_z) > 1874990:
        parser.error('chunk outside supported world coordinates')
    original = properties.read_bytes()
    uid = uuid.uuid4()
    name = 'perlite-reference-' + uid.hex
    pack = base / 'development_behavior_packs' / name
    world = base / 'worlds' / name
    lock = base / '.perlite-reference-probe.lock'
    try:
        fd = os.open(lock, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        os.close(fd)
    except FileExistsError:
        parser.error('another probe may be using this directory')
    x0, z0 = args.chunk_x * 16, args.chunk_z * 16
    ymin, ymax = {"overworld": (-64, 320), "nether": (0, 128), "the_end": (0, 256)}[args.dimension]
    process = None
    log_path = args.output.with_suffix('.log').resolve()
    try:
        (pack / 'scripts').mkdir(parents=True)
        world.mkdir(parents=True)
        (pack / 'manifest.json').write_text(json.dumps({
            'format_version': 2,
            'header': {'name': name, 'description': 'Local reference probe', 'uuid': str(uid), 'version': [1, 0, 0], 'min_engine_version': [1, 21, 0]},
            'modules': [{'type': 'script', 'language': 'javascript', 'uuid': str(uuid.uuid4()), 'version': [1, 0, 0], 'entry': 'scripts/main.js'}],
            'dependencies': [{'module_name': '@minecraft/server', 'version': '2.0.0'}]
        }), encoding='utf-8')
        (pack / 'scripts' / 'main.js').write_text(f'const x0={x0},z0={z0},step={args.column_step},minY={ymin},maxY={ymax},dimension={json.dumps(args.dimension)},sampleBiomes={json.dumps(args.nether_biomes)},sampleStates={json.dumps(args.block_states)};\n' + r'''
import {world,system} from '@minecraft/server';
let tries=0;
const job=system.runInterval(()=>{
 if(++tries>100){system.clearRun(job);console.warn('PARITY_TIMEOUT');return;}
 try {
 const dim=world.getDimension(dimension);const rows=[],palette=new Map();
 for(let x=x0;x<x0+16;x+=step)for(let z=z0;z<z0+16;z+=step){
   const run=[];let prev=null,start=minY;
   for(let y=minY;y<maxY;y++){
    const b=dim.getBlock({x,y,z});if(!b)return;
    let n=b.typeId;
    if(sampleStates){
     const states=b.permutation.getAllStates();
     const key=JSON.stringify([n,Object.fromEntries(Object.keys(states).sort().map(key=>[key,states[key]]))]);
     if(!palette.has(key))palette.set(key,palette.size);
     n=palette.get(key);
    }
    if(n!==prev){if(prev!==null)run.push([start,y-1,prev]);prev=n;start=y;}
   }
   run.push([start,maxY-1,prev]);rows.push([x,z,run]);
 }
 if(sampleBiomes){
  const biomes=[];
  for(let x=x0;x<x0+16;x+=4)for(let z=z0;z<z0+16;z+=4)for(let y=0;y<128;y+=4){
   const b=dim.getBiome({x,y,z});if(!b)return;biomes.push([x,y,z,b.id||String(b)]);
  }
  for(const row of biomes)console.warn('PARITY_BIOME '+JSON.stringify(row));
 }
 for(const [entry,index] of palette)console.warn('PARITY_PERM '+JSON.stringify([index,...JSON.parse(entry)]));
 for(const row of rows)console.warn('PARITY_COLUMN '+JSON.stringify(row));
 console.warn('PARITY_DONE');system.clearRun(job);
 }catch(e){if(tries%20===1)console.warn('PARITY_RETRY '+String(e));}
},20);''', encoding='utf-8')
        (world / 'world_behavior_packs.json').write_text(json.dumps([{'pack_id': str(uid), 'version': [1, 0, 0]}]), encoding='utf-8')
        text = original.decode('utf-8')
        for key, val in {'level-name': name, 'level-seed': str(args.seed), 'level-type': 'DEFAULT', 'allow-cheats': 'true', 'content-log-console-output-enabled': 'true', 'content-log-file-enabled': 'true'}.items():
            text, count = re.subn(r'(?m)^' + re.escape(key) + r'=.*$', lambda _: key + '=' + val, text)
            if not count:
                text += '\n' + key + '=' + val + '\n'
        properties.write_text(text, encoding='utf-8')
        log_path.parent.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ)
        if os.name != 'nt':
            env['LD_LIBRARY_PATH'] = str(base) + (':' + env['LD_LIBRARY_PATH'] if env.get('LD_LIBRARY_PATH') else '')
        with log_path.open('w', encoding='utf-8') as log:
            process = subprocess.Popen([str(exe)], cwd=base, env=env, stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT, text=True)
            for _ in range(600):
                text = log_path.read_text(encoding='utf-8', errors='replace')
                if 'Server started.' in text:
                    break
                if process.poll() is not None:
                    raise RuntimeError('BDS exited before startup')
                time.sleep(.1)
            else:
                raise RuntimeError('BDS startup timed out')
            load_x = x0 + 8 + 16 * args.load_offset[0]
            load_z = z0 + 8 + 16 * args.load_offset[1]
            process.stdin.write(f'execute in {args.dimension} run tickingarea add circle {load_x} 70 {load_z} 2 parity-sample\n')
            process.stdin.flush()
            for _ in range(600):
                text = log_path.read_text(encoding='utf-8', errors='replace')
                if 'PARITY_DONE' in text:
                    break
                if 'PARITY_TIMEOUT' in text or process.poll() is not None:
                    raise RuntimeError('BDS reference sample failed; see log')
                time.sleep(.2)
            else:
                raise RuntimeError('BDS sample timed out; see log')
            columns = [json.loads(line.split('PARITY_COLUMN ', 1)[1]) for line in text.splitlines() if 'PARITY_COLUMN ' in line]
            expected_columns = (16 // args.column_step) ** 2
            expected_blocks = expected_columns * (ymax-ymin)
            if len(columns) != expected_columns or sum(hi-lo+1 for _,_,runs in columns for lo,hi,_ in runs) != expected_blocks:
                raise RuntimeError('incomplete reference sample')
            actual_version = re.search(r'Version: ([\d.]+)', text)
            if not actual_version or actual_version.group(1) != args.server_version:
                raise RuntimeError('BDS startup log did not confirm version ' + args.server_version)
            fixture = {'server_version': args.server_version, 'seed': args.seed, 'chunk': [args.chunk_x,args.chunk_z], 'dimension': args.dimension, 'y_range': [ymin,ymax], 'structures_enabled': True, 'structure': args.structure, 'measurement': 'primary block identifiers via Script API', 'column_step': args.column_step, 'columns': columns}
            fixture['ticking_area_center'] = [load_x, 70, load_z]
            if args.block_states:
                entries = [json.loads(line.split('PARITY_PERM ', 1)[1]) for line in text.splitlines() if 'PARITY_PERM ' in line]
                if [index for index, _, _ in entries] != list(range(len(entries))):
                    raise RuntimeError('incomplete permutation palette')
                fixture['permutation_palette'] = [[name, states] for _, name, states in entries]
                fixture['measurement'] = 'primary block permutations via Script API'
            if args.nether_biomes:
                biomes = [json.loads(line.split('PARITY_BIOME ',1)[1]) for line in text.splitlines() if 'PARITY_BIOME ' in line]
                if len(biomes) != 512 or len({tuple(row[:3]) for row in biomes}) != 512:
                    raise RuntimeError('incomplete Nether biome sample')
                fixture['biome_samples'] = biomes
            expand_reference(fixture)
            args.output.write_text(json.dumps(fixture, separators=(',', ':'))+'\n', encoding='utf-8')
            process.stdin.write('stop\n'); process.stdin.flush(); process.wait(timeout=25)
            print(f'Captured {expected_blocks} block identifiers in', args.output)
    finally:
        if process is not None and process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill(); process.wait()
        properties.write_bytes(original)
        shutil.rmtree(pack, ignore_errors=True)
        shutil.rmtree(world, ignore_errors=True)
        lock.unlink(missing_ok=True)


if __name__ == '__main__':
    main()
