"""CPU-model checks for conservative atlas/Hi-Z and exact-phase filter math."""
import math
import random
import re
from pathlib import Path

rng = random.Random(8675309)
taps = [(0.125, 0.375), (-0.125, -0.375), (0.375, -0.125), (-0.375, 0.125)]
accepted = 0
for _ in range(50000):
    max_mip = rng.randint(2, 10)
    tile = 2**max_mip
    lod = rng.uniform(2, max_mip + 1)
    level = min(int(lod), max_mip)
    fine = 2**(max_mip-level)
    uv = [rng.uniform(-32,32) for _ in range(2)]
    phase = [(u*fine)%1 for u in uv]
    guard = .375*fine/tile + .0078125
    shared = lod >= max_mip or (max(abs(u) for u in uv)<=1024 and max(abs(u) for u in uv)*fine<=8192 and all(guard<x<1-guard for x in phase))
    if not shared:
        continue
    accepted += 1
    for size in [fine, max(fine//2, 1)]:
        center = tuple(math.floor(u*size)%size for u in uv)
        for dx,dy in taps:
            assert center == tuple(math.floor((u+d/tile)*size)%size for u,d in zip(uv,(dx,dy)))
print(f'{accepted}/50000 synthetic atlas cases accepted; all selected nearest texels match at both mip levels')

for extent in range(1,32769):
    levels = rng.randint(1,16)
    old = 0
    while old+1<levels and (2<<old)<extent:
        old+=1
    assert old == min(max(extent-1,1).bit_length()-1, levels-1)
for _ in range(20000):
    nearest = rng.random()
    depth = [rng.random() for _ in range(rng.randint(1,16))]
    assert (nearest < min([1.0]+depth)) == (nearest<1.0 and all(nearest<d for d in depth))
print('32768 mip choices and 20000 finite reversed-Z comparisons passed')

for _ in range(20000):
    values = [rng.random() for _ in range(9)]
    x = rng.randint(0,8) + rng.choice([.25,.75])
    def sample(p):
        i = math.floor(p); f=p-i
        return (1-f)*values[max(0,min(8,i))] + f*values[max(0,min(8,i+1))]
    phase = int(x%1>=.5)
    old=(sample(x-1)+2*sample(x)+sample(x+1))/4
    new=((2.5-phase)*sample(x-(.55+phase*11/30))+(1.5+phase)*sample(x+(11/12-phase*11/30)))/4
    assert abs(old-new)<1e-12
print('20000 exact-2x bloom axis-filter comparisons passed')

shader = (Path(__file__).resolve().parents[2]/'src/shaders/slang/vv_terrain_common.slang').read_text()
block=shader.split('kShadowDisk[20] = {')[1].split('};')[0]
points=[tuple(map(float,p)) for p in re.findall(r'vec2\(([-\d.]+), ([-\d.]+)\)',block)]
assert len(points)==20
worst=0
for _ in range(1000):
    spin=rng.uniform(0,2*math.pi)
    taps_count=rng.choice([10,16,24])
    for i,(x,y) in enumerate(points[:taps_count-4]):
        a=(i+.5)*2.3999632+spin
        r=math.sqrt((i+.5)/taps_count)
        old=(math.cos(a)*r,math.sin(a)*r)
        new=((x*math.cos(spin)-y*math.sin(spin))/math.sqrt(taps_count),(x*math.sin(spin)+y*math.cos(spin))/math.sqrt(taps_count))
        worst=max(worst,math.dist(old,new))
        assert math.dist(old,new)<1e-9
print(f'1000 rotated shadow kernels passed; double precision max offset error {worst:.3g}')

for _ in range(20000):
    start=rng.uniform(-100,1000); end=start+rng.uniform(-5,1000); dist=rng.uniform(-100,2000)
    clamp=lambda x: max(0,min(1,x))
    old=1 if dist>=end else clamp((dist-start)/max(end-start,1e-5))
    inv=1/(end-start) if end-start>=1e-5 else 0
    new=clamp((dist-start)*inv) if inv else old
    assert abs(old-new)<1e-12
print('20000 fog ramp comparisons passed')

# The terrain Hi-Z shortcut must touch the same samples, in the same order,
# on odd edges, thin rectangles and capped mip pyramids.
for w in range(1, 17):
    for h in range(1, 13):
        for _ in range(128):
            x0, x1 = sorted((rng.randrange(w), rng.randrange(w)))
            y0, y1 = sorted((rng.randrange(h), rng.randrange(h)))
            base = rng.randrange(128)
            row = base + y0 * w + x0
            expected = [base + y * w + x for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
            if x1 - x0 <= 1 and y1 - y0 <= 1:
                samples = [row]
                if x1 != x0:
                    samples.append(row + 1)
                if y1 != y0:
                    samples.append(row + w)
                    if x1 != x0:
                        samples.append(row + w + 1)
            else:
                samples = [row + dy * w + dx for dy in range(y1 - y0 + 1) for dx in range(x1 - x0 + 1)]
            assert samples == expected
print('24576 terrain depth footprints preserve sample order and boundaries')
