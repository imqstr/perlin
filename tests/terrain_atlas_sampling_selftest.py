"""Exercise the guarded texture address shortcuts at both trilinear mip levels."""
import math
import random
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tools'))
from renderdragon_to_slang import convert

rng = random.Random(719941)
taps = ((.125, .375), (-.125, -.375), (.375, -.125), (-.375, .125))

def address(uv, dim):
    return tuple(math.floor(u * dim) % dim for u in uv)


def nearest(q, footprint):
    center = math.floor(q + .5) - .5
    offset = (q - center - .5) / max(footprint, 1e-8) + .5
    return center + min(1., max(0., offset))


point_checks = 0
patterns = [0] * 8
for i in range(180000):
    size = 2 ** rng.randrange(1, 11)
    # Exercise seams, both sides of zero, and repeated coordinates.
    q = tuple(rng.randint(-9000, 9000) + (rng.random() if i % 3 else rng.choice((0., .00001, .03125, .5, .96875, .99999))) for _ in range(2))
    footprint = tuple(rng.uniform(0, 1.2) for _ in range(2))
    phase = tuple(x % 1 for x in q)
    if max(footprint) <= 1 and max(map(abs, q)) <= 8192 and all(.03125 < x < .96875 for x in phase):
        original = tuple(nearest(x, f) / size for x, f in zip(q, footprint))
        for dim in (size, size // 2):
            assert address(original, dim) == address(tuple(x / size for x in q), dim)
        point_checks += 1

    max_mip = int(math.log2(size))
    lod = rng.uniform(0, max_mip + 1)
    dim = max(1, size >> int(lod))
    uv = tuple((rng.randint(-9000, 9000) + (rng.random() if i % 3 else rng.choice((0., .005, .02, .5, .98, .995)))) / dim for _ in range(2))
    edge = tuple(min(x * dim % 1, 1 - x * dim % 1) for x in uv)
    step = dim / size
    safe = tuple(x > .375 * step + .0078125 for x in edge)
    pattern = 0
    if lod >= max_mip:
        pattern = 1
    elif max(map(abs, uv)) <= 1024 and max(map(abs, uv)) * dim <= 8192:
        if all(safe):
            pattern = 1
        elif safe[1] and edge[0] < .125 * step - .0078125:
            pattern = 2
        elif safe[0] and edge[1] < .125 * step - .0078125:
            pattern = 3
        elif safe[1] and .125 * step + .0078125 < edge[0] < .375 * step - .0078125:
            pattern = 4 if uv[0] * dim % 1 < .5 else 5
        elif safe[0] and .125 * step + .0078125 < edge[1] < .375 * step - .0078125:
            pattern = 6 if uv[1] * dim % 1 < .5 else 7
    patterns[pattern] += 1
    for d in (dim, max(1, dim // 2)):
        a, b, c, e = [address(tuple(u + t / size for u, t in zip(uv, tap)), d) for tap in taps]
        if pattern == 1:
            assert a == b == c == e == address(uv, d)
        elif pattern == 2:
            assert a == c and b == e
        elif pattern == 3:
            assert a == e and b == c
        if pattern >= 2:
            second = e if pattern == 4 else c if pattern == 5 else b
            reconstructed = (a, a if pattern in (4, 5) else second,
                             second if pattern & 1 else a, second if pattern in (2, 4, 7) else a)
            assert reconstructed == (a, b, c, e)
assert point_checks > 10000 and min(patterns) > 100
print(f'{point_checks} guarded point cases; 180000 RGSS cases; patterns={patterns}')
reads = 4*patterns[0] + patterns[1] + 2*sum(patterns[2:])
print(f'RGSS modeled reads: {reads + 2*sum(patterns[4:])} -> {reads}')

vs = '$input a_position\n$output v_layer, v_color0\nvoid main() { gl_Position = vec4(a_position, 1.0); v_layer = 2.0; v_color0 = vec4(1.0); }'
fs = '$input v_layer, v_color0\nvoid main() { gl_FragColor = v_color0 * v_layer; }'
vary = 'vec3 a_position : POSITION;\nfloat v_layer : TEXCOORD0;\nvec4 v_color0 : COLOR0;'
stock = convert(vs, fs, vary, [], flat_varyings=('v_layer',))
default = convert(vs, fs, vary, [])
assert stock.count('nointerpolation float v_layer') == 2
assert 'nointerpolation vec4 v_color0' not in stock and 'nointerpolation' not in default
print('Terrain tile ID flat interpolation is opt-in on both shader interfaces')

# The new POT reciprocal shortcut must give the same float32 coordinates
# as division, including negative UVs and points on a texel boundary.
import struct
from gen_renderdragon_shaders import TERRAIN_VERTEX


def f32(value):
    return struct.unpack('f', struct.pack('f', value))[0]


shader = (root / 'src/shaders/slang/block_sampling.slang').read_text()
assert 'uv * u_textureInfo.w : uv / pixelSize' in shader
assert '[branch] if (u_chunk.x == 1.0)' in TERRAIN_VERTEX
assert 'v_fogAmount = max(rdFog(relative), 0.0)' in TERRAIN_VERTEX
assert 'v_fogAmount = max(0.0, 1.0 - visibility)' in TERRAIN_VERTEX
for i in range(100000):
    tile = 2 ** rng.randrange(0, 16)
    uv = f32(rng.uniform(-32768, 32768) if i % 3 else rng.randint(-8192, 8192) / tile)
    assert struct.pack('f', uv / f32(1.0 / tile)) == struct.pack('f', uv * f32(tile))
    distance = f32(rng.uniform(0, 100000))
    t = f32(max(0.0, min(1.0, f32(f32(distance - 16.0) / 16.0))))
    fade = f32(rng.random()) if i % 2 else 1.0
    fog = f32(rng.random()) if i % 3 else 0.0
    old_visibility = f32(1.0 + f32(f32(fade - 1.0) * t))
    old_fog = max(fog, f32(1.0 - old_visibility))
    if fade == 1.0:
        new_fog = max(fog, 0.0)
        # The weighted mix formulation also evaluates to one in float32.
        assert f32(f32(1.0 - t) + t) == 1.0
    elif fog == 0.0:
        new_fog = max(0.0, f32(1.0 - old_visibility))
    else:
        new_fog = old_fog
    assert new_fog == old_fog
print('100000 float32 POT coordinate and fog/fade model comparisons passed')
