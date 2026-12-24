// Independent WebGPU reference for the production Slang shader's buffer ABI.
struct SkinVertex {
    x: f32, y: f32, z: f32, u: f32, v: f32,
    nx: f32, ny: f32, nz: f32, bone: u32,
}
struct Params {
    rot0: vec4f, rot1: vec4f, rot2: vec4f,
    light: vec4f, tint: vec4f, uv: vec4f,
    count: u32, flat: u32, outBase: u32, pad: u32,
}
@group(0) @binding(0) var<storage, read> skin: array<SkinVertex>;
@group(0) @binding(1) var<storage, read> bones: array<vec4f>;
@group(0) @binding(2) var<storage, read_write> output: array<u32>;
@group(0) @binding(3) var<uniform> params: Params;
fn quantize(x: f32) -> u32 { return u32(clamp(x, 0.0, 1.0) * 255.0 + 0.5); }
@compute @workgroup_size(64, 1, 1)
fn csMain(@builtin(global_invocation_id) id: vec3u) {
    let i = id.x;
    if i >= params.count { return; }
    let s = skin[i];
    let b = s.bone * 4u;
    let c0 = bones[b]; let c1 = bones[b+1u]; let c2 = bones[b+2u]; let c3 = bones[b+3u];
    let p = c0.xyz*s.x + c1.xyz*s.y + c2.xyz*s.z + c3.xyz;
    var color = params.tint.rgb;
    if params.flat == 0u {
        var lit = 1.0;
        if params.light.w > 0.5 {
            var n = c0.xyz*s.nx + c1.xyz*s.ny + c2.xyz*s.nz;
            let len = dot(n, n);
            if len > 1e-12 {
                n = n * inverseSqrt(len);
                let r = params.rot0.xyz*n.x + params.rot1.xyz*n.y + params.rot2.xyz*n.z;
                let l0 = normalize(vec3f(0.2, 1.0, -0.7));
                let l1 = normalize(vec3f(-0.2, 1.0, 0.7));
                lit = min(1.0, (max(0.0, dot(r,l0)) + max(0.0, dot(r,l1))) * 0.6 + 0.4);
            }
        }
        color = params.light.rgb * lit * params.tint.rgb;
    }
    let abgr = (quantize(params.tint.a)<<24u) | (quantize(color.b)<<16u) | (quantize(color.g)<<8u) | quantize(color.r);
    let at = params.outBase + i*6u;
    output[at] = bitcast<u32>(p.x); output[at+1u] = bitcast<u32>(p.y); output[at+2u] = bitcast<u32>(p.z);
    output[at+3u] = abgr;
    output[at+4u] = bitcast<u32>(s.u * params.uv.x + params.uv.z);
    output[at+5u] = bitcast<u32>(s.v * params.uv.y + params.uv.w);
}
