// Exercise the exact C++ Tint library compiled for the game, through a Node WASM test CLI.
import assert from 'node:assert/strict';
import { writeFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { execFileSync } from 'node:child_process';
const cli = process.argv[2];
assert.ok(cli, 'Pass the C++ Tint test CLI .js file');
function convert(input) {
  try {
    return {len: 1, output: execFileSync(process.execPath, [cli, input], {encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe']})};
  } catch (e) {
    return {len: -1, output: String(e.stderr || e.message)};
  }
}
const dir = mkdtempSync(join(tmpdir(), 'perlin-wgsl-'));
try {
  function shader(stage, source) {
    const src = join(dir, 'test.' + stage), out = src + '.spv';
    writeFileSync(src, source);
    execFileSync('glslangValidator', ['-V', '--target-env', 'vulkan1.1', '-S', stage, '-o', out, src], {stdio: 'pipe'});
    const r = convert(out);
    assert.ok(r.len > 0, r.output);
    return r.output;
  }
  const invalid = join(dir, "invalid.spv");
  writeFileSync(invalid, new Uint8Array([1,2,3,4]));
  assert.ok(convert(invalid).len < 0);
  const v = shader('vert', `#version 450
layout(location=0) in vec3 position;
layout(location=0) out vec2 uv;
layout(set=0,binding=0,std140) uniform Params { mat4 mvp; } params;
void main(){gl_Position=params.mvp*vec4(position,1.0);uv=position.xy;}`);
  assert.match(v, /@vertex\s+fn main\b/);
  assert.match(v, /@group\(\s*0u?\s*\)\s+@binding\(\s*0u?\s*\)\s+var\b/);
  const f = shader('frag', `#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
layout(location=1) out vec4 aux;
layout(set=1,binding=0) uniform texture2D colortex0_iris_t;
layout(set=1,binding=1) uniform sampler colortex0_iris_s;
layout(set=1,binding=2) uniform texture2D depthtex0_iris_t;
layout(set=1,binding=3) uniform sampler depthtex0_iris_s;
layout(set=1,binding=4) uniform texture2D shadowtex0_iris_t;
layout(set=1,binding=5) uniform samplerShadow shadowtex0_iris_s;
void main(){float d=textureLod(sampler2D(depthtex0_iris_t,depthtex0_iris_s),uv,0.0).r;
float e=texelFetch(sampler2D(depthtex0_iris_t,depthtex0_iris_s),ivec2(0),0).r;
float s=texture(sampler2DShadow(shadowtex0_iris_t,shadowtex0_iris_s),vec3(uv,d));
color=texture(sampler2D(colortex0_iris_t,colortex0_iris_s),uv)*s;aux=vec4(d,e,0,1);}`);
  assert.match(f, /@fragment\s+fn main\b/);
  assert.match(f, /@group\(\s*1u?\s*\)\s+@binding\(\s*2u?\s*\)\s+var\s+\w+\s*:\s*texture_depth_2d\b/);
  assert.match(f, /sampler_comparison/);
  assert.match(f, /textureLoad/);
  assert.match(f, /textureSampleLevel/);
  console.log('WebGPU Java shader WASM translation passed');
} finally { rmSync(dir, {recursive: true, force: true}); }
