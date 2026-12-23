#!/usr/bin/env python3
"""Pregenerate terrain using a locally supplied BDS, then copy its stopped world.

This is an optional finite-area route to BDS terrain, not a replacement for the
native generator. The output is a NEW world directory. Use a dedicated stopped
BDS extraction; the script temporarily changes its server.properties.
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


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('bds_dir', type=Path)
    p.add_argument('output_world', type=Path)
    p.add_argument('--seed', type=int, required=True)
    p.add_argument('--min-chunk-x', type=int, default=-4)
    p.add_argument('--max-chunk-x', type=int, default=4)
    p.add_argument('--min-chunk-z', type=int, default=-4)
    p.add_argument('--max-chunk-z', type=int, default=4)
    p.add_argument('--dimension', choices=('overworld', 'nether', 'the_end'), default='overworld')
    p.add_argument('--server-version', default='1.26.66.1')
    p.add_argument('--timeout', type=int, default=180, help='seconds per startup/tile/save')
    a = p.parse_args()
    base = a.bds_dir.resolve(); output = a.output_world.resolve()
    exe = base / ('bedrock_server.exe' if os.name == 'nt' else 'bedrock_server')
    properties = base / 'server.properties'
    if not exe.is_file() or not properties.is_file(): p.error('supply an unpacked BDS directory')
    if output.exists() or output == base or base in output.parents: p.error('output must be a new directory outside the BDS extraction')
    if not (-2**63 <= a.seed < 2**63): p.error('seed outside signed 64-bit range')
    if not (-1874990 <= a.min_chunk_x <= a.max_chunk_x <= 1874990 and -1874990 <= a.min_chunk_z <= a.max_chunk_z <= 1874990): p.error('invalid chunk bounds')
    if (a.max_chunk_x-a.min_chunk_x+1)*(a.max_chunk_z-a.min_chunk_z+1)>65536: p.error('limit each request to 65,536 chunks')
    if a.timeout < 10: p.error('timeout must be at least 10 seconds')
    # BDS allows at most 100 chunks per ticking area. Leave space for a generation
    # halo, so decorations/structures crossing the requested boundary are loaded.
    tiles = [[x,z,min(x+5,a.max_chunk_x),min(z+5,a.max_chunk_z)]
             for z in range(a.min_chunk_z,a.max_chunk_z+1,6)
             for x in range(a.min_chunk_x,a.max_chunk_x+1,6)]
    uid = uuid.uuid4(); name = 'perlite-pregen-' + uid.hex
    pack = base / 'development_behavior_packs' / name
    world = base / 'worlds' / name
    lock = base / '.perlite-reference-probe.lock'
    original = properties.read_bytes()
    log_path = output.with_name(output.name + '.pregen.log')
    if log_path.exists(): p.error('output log already exists')
    output.parent.mkdir(parents=True, exist_ok=True)
    try:
        fd = os.open(lock, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600); os.close(fd)
    except FileExistsError:
        p.error('another reference tool may be using this BDS extraction')
    process = None
    try:
        (pack / 'scripts').mkdir(parents=True); world.mkdir(parents=True)
        (pack / 'manifest.json').write_text(json.dumps({
            'format_version': 2,
            'header': {'name': name, 'description': 'Local terrain pregeneration', 'uuid': str(uid), 'version': [1,0,0], 'min_engine_version': [1,21,0]},
            'modules': [{'type':'script','language':'javascript','uuid':str(uuid.uuid4()),'version':[1,0,0],'entry':'scripts/main.js'}],
            'dependencies':[{'module_name':'@minecraft/server','version':'2.0.0'}]
        }), encoding='utf-8')
        (world / 'world_behavior_packs.json').write_text(json.dumps([{'pack_id':str(uid),'version':[1,0,0]}]),encoding='utf-8')
        (pack / 'scripts' / 'main.js').write_text('const tiles='+json.dumps(tiles)+';\nconst dimension='+json.dumps(a.dimension)+';\n'+r'''
import {world,system,BlockPermutation} from '@minecraft/server';
let index=0, stable=0;
const job=system.runInterval(()=>{
  if(index>=tiles.length){system.clearRun(job);return;}
  try {
    const d=world.getDimension(dimension), [x0,z0,x1,z1]=tiles[index];
    const y=dimension==='nether'?64:70;
    for(let z=z0;z<=z1;z++)for(let x=x0;x<=x1;x++)
      if(!d.getBlock({x:x*16+8,y,z:z*16+8})){stable=0;return;}
    if(++stable<10)return; // two seconds of continuously available target chunks
    // Merely reading a generated chunk does not guarantee that BDS writes it to
    // disk. Mark each target chunk dirty by changing and immediately restoring a
    // bottom-layer block. Use no block entities, and leave the original state intact.
    const bottom=dimension==='overworld'?-64:0;
    for(let z=z0;z<=z1;z++)for(let x=x0;x<=x1;x++){
      const b=d.getBlock({x:x*16+8,y:bottom,z:z*16+8});
      if(!b){stable=0;return;}
      const original=b.permutation;
      try {
        b.setPermutation(BlockPermutation.resolve(b.typeId==='minecraft:bedrock'?'minecraft:stone':'minecraft:bedrock'));
      } finally {
        try { b.setPermutation(original); } catch(e) {
          console.error('PERLITE_TILE_FAILED '+index+' '+e);system.clearRun(job);return;
        }
      }
    }
    console.warn('PERLITE_TILE_READY '+index);index++;stable=0;
  }catch(e){stable=0;}
},4);
''',encoding='utf-8')
        text=original.decode('utf-8')
        for key,val in {'level-name':name,'level-seed':str(a.seed),'level-type':'DEFAULT',
                        'content-log-console-output-enabled':'true','content-log-file-enabled':'true',
                        'allow-cheats':'true','gamemode':'creative'}.items():
            text,n=re.subn(r'(?m)^'+re.escape(key)+r'=.*$',lambda _:key+'='+val,text)
            if not n: text+='\n'+key+'='+val+'\n'
        properties.write_text(text,encoding='utf-8')
        env=dict(os.environ)
        if os.name!='nt': env['LD_LIBRARY_PATH']=str(base)+(':'+env['LD_LIBRARY_PATH'] if env.get('LD_LIBRARY_PATH') else '')
        with log_path.open('w',encoding='utf-8') as log:
            process=subprocess.Popen([str(exe)],cwd=base,env=env,stdin=subprocess.PIPE,stdout=log,stderr=subprocess.STDOUT,text=True)
            def command(s):
                process.stdin.write(s+'\n');process.stdin.flush()
            def wait_for(marker, start=0):
                end=time.monotonic()+a.timeout
                while time.monotonic()<end:
                    with log_path.open('rb') as f:
                        f.seek(start); text=f.read().decode('utf-8',errors='replace')
                    if "PERLITE_TILE_FAILED" in text: raise RuntimeError("BDS failed to restore a dirty-marker block; see "+str(log_path))
                    if marker in text.replace("\r", ""): return text
                    if process.poll() is not None: raise RuntimeError('BDS exited; see '+str(log_path))
                    time.sleep(.2)
                raise RuntimeError('Timed out waiting for '+marker+'; see '+str(log_path))
            text=wait_for('Server started.')
            version=re.search(r'Version: ([\d.]+)',text)
            if not version or version.group(1)!=a.server_version: raise RuntimeError('BDS version differs from requested version')
            dim=a.dimension
            for index,(x0,z0,x1,z1) in enumerate(tiles):
                command(f'execute in {dim} run tickingarea add {(x0-1)*16} 64 {(z0-1)*16} {(x1+2)*16-1} 64 {(z1+2)*16-1} perlite-pregen true')
                wait_for('PERLITE_TILE_READY '+str(index)+'\n')
                # BDS flushes its loaded chunks and reports when the backup is ready.
                start=log_path.stat().st_size;command('save hold')
                deadline=time.monotonic()+a.timeout
                while True:
                    command('save query'); time.sleep(.5)
                    with log_path.open('rb') as f:
                        f.seek(start);status=f.read().decode('utf-8',errors='replace')
                    if 'Data saved. Files are now ready to be copied.' in status:break
                    if process.poll() is not None or time.monotonic()>=deadline:raise RuntimeError('BDS did not report a completed save; see '+str(log_path))
                command('save resume')
                command(f'execute in {dim} run tickingarea remove perlite-pregen')
                print(f'BDS generated and saved tile {index+1}/{len(tiles)}',flush=True)
            command('stop'); process.wait(timeout=60)
            if process.returncode:raise RuntimeError('BDS did not shut down cleanly')
        if not (world/'db'/'CURRENT').is_file() or not (world/'level.dat').is_file():raise RuntimeError('BDS did not create a usable world')
        # Copy only world data; the temporary reference pack is not needed by Perlite.
        # Exclusive mkdir ensures a pre-existing target is never replaced.
        output.mkdir()
        try:
            shutil.copytree(world/'db',output/'db')
            for filename in ('level.dat','levelname.txt'):
                if (world/filename).is_file():shutil.copy2(world/filename,output/filename)
            (output/'perlite-bds-pregen.json').write_text(json.dumps({'server_version':a.server_version,'seed':a.seed,'dimension':dim,'chunks':[a.min_chunk_x,a.min_chunk_z,a.max_chunk_x,a.max_chunk_z],'validation':'BDS ticking-area readiness and save completion; run bedrock_saved_region_check for persisted chunk verification'},indent=2)+'\n',encoding='utf-8')
        except BaseException:
            shutil.rmtree(output,ignore_errors=True);raise
        print('Saved BDS-generated world to',output)
        print('Before use, verify all requested chunks with bedrock_saved_region_check.')
    finally:
        if process is not None and process.poll() is None:
            try:process.stdin.write('save resume\nstop\n');process.stdin.flush();process.wait(timeout=15)
            except (OSError,subprocess.TimeoutExpired):process.kill();process.wait()
        properties.write_bytes(original)
        shutil.rmtree(pack,ignore_errors=True);shutil.rmtree(world,ignore_errors=True)
        lock.unlink(missing_ok=True)

if __name__=='__main__':main()
