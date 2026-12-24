"""WebGPU skinning ABI regression. --pack validates the compiled production shader.
--browser runs an actual two-dispatch compute/readback test in Chromium (Playwright).
Without a pack, the browser uses an independent WGSL ABI fixture, not Slang output.
"""
import argparse
import os
import re
import shutil
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def shader_from_pack(path):
    raw = path.read_bytes()
    magic, version, index_bytes, count = struct.unpack_from('<IIII', raw)
    assert (magic, version) == (0x48534443, 1)
    pos = 16

    def read(fmt):
        nonlocal pos
        val = struct.unpack_from('<' + fmt, raw, pos)
        pos += struct.calcsize('<' + fmt)
        return val

    def name():
        nonlocal pos
        length, = read('H')
        value = raw[pos:pos + length].decode()
        pos += length
        return value

    slots, = read('H')
    for _ in range(slots):
        name()
        read('BB')
    assert read('I') == (count,)
    found = None
    for _ in range(count):
        program = name()
        _, members = read('IH')
        for _ in range(members):
            name()
            read('IIH')
        stages, = read('B')
        for _ in range(stages):
            stage, targets = read('BB')
            for _ in range(targets):
                target, offset, size = read('BII')
                if (program, stage, target) == ('entity_skin_uniform', 2, 4):
                    start = 16 + index_bytes + offset
                    found = raw[start:start+size].decode('utf-8').rstrip('\0')
    assert pos == 16 + index_bytes
    assert found, 'No production entity_skin_uniform WGSL in the shader pack'
    return found


def verify_bindings(shader):
    bindings = {}
    # Slang emits resource attributes and variables on the same line, as used by Conduit's reflection.
    for line in shader.splitlines():
        if re.search(r'\bvar\s*<\s*(uniform|storage|push_constant)\b', line):
            group = re.search(r'@group\(\s*(\d+)\s*\)', line)
            binding = re.search(r'@binding\(\s*(\d+)\s*\)', line)
            kind = re.search(r'\bvar\s*<\s*(\w+)\s*(?:,\s*(\w+))?', line)
            assert group and binding and kind, 'Unbound WGSL resource: ' + line
            assert line.startswith('@'), 'Resource not visible to Conduit reflection: ' + line
            access = kind[2] or ('read' if kind[1] == 'storage' else None)
            bindings[int(group[1]), int(binding[1])] = kind[1], access
    assert bindings == {(0, 0): ('storage', 'read'), (0, 1): ('storage', 'read'),
                        (0, 2): ('storage', 'read_write'), (0, 3): ('uniform', None)}, bindings
    assert '@compute' in shader and 'csMain' in shader


def source_contract():
    root = ROOT / 'src/shaders/slang'
    common = (root / 'entity_skin_shared.slang').read_text()
    uniform = (root / 'programs/entity_skin_uniform.slang').read_text()
    native = (root / 'programs/entity_skin.slang').read_text()
    assert '#define PERLIN_SKIN_UNIFORM 1' in uniform and 'PERLIN_SKIN_UNIFORM' not in native
    assert '#include "entity_skin_shared.slang"' in uniform and '#include "entity_skin_shared.slang"' in native
    assert re.search(r'\[\[vk::binding\(3, 0\)\]\]\s+ConstantBuffer<PushData>', common)
    fields = re.findall(r'\b(float4|uint)\s+(\w+);', common.split('struct PushData')[1].split('};')[0])
    assert fields == [('float4', x) for x in ('rot0', 'rot1', 'rot2', 'light', 'tint', 'uv')] + \
        [('uint', x) for x in ('count', 'flat', 'outBase', 'pad')]
    assert 'skinVertex(id.x)' in uniform and 'skinVertex(id.x)' in native
    print('Perlin skin shader source ABI: passed')


BROWSER_TEST = r'''async (source) => {
    if (!navigator.gpu) throw Error('WebGPU is unavailable');
    const adapter = await navigator.gpu.requestAdapter();
    if (!adapter) throw Error('No WebGPU adapter');
    const d = await adapter.requestDevice();
    d.pushErrorScope('validation');
    const shader = d.createShaderModule({code: source});
    const info = await shader.getCompilationInfo();
    const errors = info.messages.filter(m => m.type === 'error');
    if (errors.length) throw Error(errors.map(m => m.message).join('\n'));
    const layout = d.createBindGroupLayout({entries: [
        {binding:0, visibility:GPUShaderStage.COMPUTE, buffer:{type:'read-only-storage'}},
        {binding:1, visibility:GPUShaderStage.COMPUTE, buffer:{type:'read-only-storage'}},
        {binding:2, visibility:GPUShaderStage.COMPUTE, buffer:{type:'storage'}},
        {binding:3, visibility:GPUShaderStage.COMPUTE, buffer:{type:'uniform'}}
    ]});
    const pipeline = await d.createComputePipelineAsync({
        layout:d.createPipelineLayout({bindGroupLayouts:[layout]}),
        compute:{module:shader, entryPoint:'csMain'}});
    const make = (size, usage) => d.createBuffer({size, usage});
    const upload = GPUBufferUsage.COPY_DST;
    const skin = make(4*36, GPUBufferUsage.STORAGE|upload);
    const v = new ArrayBuffer(4*36), vF = new Float32Array(v), vU = new Uint32Array(v);
    for (let i=0;i<4;++i) {
        vF.set([i, 2, 3, .25, .5, 0, 1, 0], i*9); vU[i*9+8]=i%2;
    }
    d.queue.writeBuffer(skin, 0, v);
    // The same buffer acts as read-only storage and uniform, exactly as the Perlin frame ring.
    const align = Math.max(256, d.limits.minUniformBufferOffsetAlignment, d.limits.minStorageBufferOffsetAlignment);
    const ring = make(4*align, GPUBufferUsage.STORAGE|GPUBufferUsage.UNIFORM|upload);
    const output = make(1536, GPUBufferUsage.STORAGE|GPUBufferUsage.VERTEX|GPUBufferUsage.COPY_SRC);
    const readback = make(1536, GPUBufferUsage.MAP_READ|GPUBufferUsage.COPY_DST);
    const cmd = d.createCommandEncoder();
    const pass = cmd.beginComputePass(); pass.setPipeline(pipeline);
    for (let job=0;job<2;++job) {
        const boneOffset=2*job*align, paramsOffset=boneOffset+align;
        const bones=new Float32Array(32);
        for(let b=0;b<2;++b) bones.set([1,0,0,0, 0,1,0,0, 0,0,1,0, 10*(job+1)+b,20,30,1], b*16);
        d.queue.writeBuffer(ring, boneOffset, bones);
        const params=new ArrayBuffer(112), pf=new Float32Array(params), pu=new Uint32Array(params);
        pf.set([1,0,0,0, 0,1,0,0, 0,0,1,0, .5,1,1,0, 1,.5,.25,1, 2,1,.125,0]);
        pu.set([4, job===0?1:0, job*192, 0],24);
        d.queue.writeBuffer(ring,paramsOffset,params);
        const group=d.createBindGroup({layout,entries:[
            {binding:0,resource:{buffer:skin}},
            {binding:1,resource:{buffer:ring,offset:boneOffset,size:128}},
            {binding:2,resource:{buffer:output}},
            {binding:3,resource:{buffer:ring,offset:paramsOffset,size:112}}
        ]});
        pass.setBindGroup(0,group); pass.dispatchWorkgroups(1);
    }
    pass.end(); cmd.copyBufferToBuffer(output,0,readback,0,1536);
    d.queue.submit([cmd.finish()]);
    const err=await d.popErrorScope(); if(err) throw Error(err.message);
    await readback.mapAsync(GPUMapMode.READ);
    const bytes=readback.getMappedRange(), f=new Float32Array(bytes), u=new Uint32Array(bytes);
    for(let job=0;job<2;++job) for(let i=0;i<4;++i) {
        const at=job*192+i*6;
        const want=[i+10*(job+1)+i%2,22,33,job===0?0xff4080ff:0xff408080,.625,.5];
        const have=[f[at],f[at+1],f[at+2],u[at+3],f[at+4],f[at+5]];
        if(want.some((x,k)=>x!==have[k])) throw Error(JSON.stringify({job,i,want,have}));
    }
    if (u[24]!==0 || u[216]!==0) throw Error('Skin dispatch wrote outside its assigned vertex range');
    readback.unmap(); d.destroy();
    return 'two independent dispatches, two bones each, aligned offsets, UVs, color and bounds passed';
}'''


def browser_check(shader):
    from playwright.sync_api import sync_playwright
    with sync_playwright() as pw:
        executable = os.environ.get('PERLIN_CHROMIUM') or shutil.which('chromium')
        browser = pw.chromium.launch(executable_path=executable, headless=True,
                                     args=['--enable-unsafe-webgpu', '--use-angle=swiftshader',
                                           '--enable-unsafe-swiftshader', '--disable-vulkan-surface'])
        try:
            page = browser.new_page()
            page.route('http://localhost:8765/', lambda route: route.fulfill(body='<!doctype html><title>WebGPU</title>'))
            page.goto('http://localhost:8765/')
            print('Chromium WebGPU: ' + page.evaluate(BROWSER_TEST, shader))
        finally:
            browser.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pack', type=Path)
    parser.add_argument('--browser', action='store_true')
    args = parser.parse_args()
    source_contract()
    shader = shader_from_pack(args.pack) if args.pack else (ROOT / 'tests/renderer/data/entity_skin_reference.wgsl').read_text()
    verify_bindings(shader)
    print(('Production packed shader' if args.pack else 'Independent WGSL fixture') + ': four explicit resource bindings passed')
    if args.browser:
        browser_check(shader)
