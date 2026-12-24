"""Numerical checks of the separable four-tap bloom and fractional-mip RGSS formulas."""
import math
import random

rng = random.Random(8675309)
max_error = 0.0
for w, h in [(2, 2), (7, 5), (16, 8), (31, 9)]:
    image = [[rng.random() for _ in range(w)] for _ in range(h)]

    def bilinear(x, y):
        # Coordinates in source texels, with integer positions at texel centers.
        ix, iy = math.floor(x), math.floor(y)
        fx, fy = x - ix, y - iy
        def get(a, b):
            return image[max(0, min(h - 1, b))][max(0, min(w - 1, a))]
        return ((1-fx)*get(ix, iy)+fx*get(ix+1, iy))*(1-fy)+((1-fx)*get(ix, iy+1)+fx*get(ix+1, iy+1))*fy

    def taps(x):
        base = math.floor(x)
        f = x - base
        a, b = 3 - 2*f, 1 + 2*f
        return [(base - 1 + (2-f)/a, a), (base + 1 + f/b, b)]

    for _ in range(2500):
        x, y = rng.uniform(-1, w), rng.uniform(-1, h)
        old = sum(bilinear(x+dx, y+dy)*wx*wy for dx, wx in [(-1,1),(0,2),(1,1)] for dy, wy in [(-1,1),(0,2),(1,1)])/16
        new = sum(bilinear(ax, ay)*wx*wy for ax, wx in taps(x) for ay, wy in taps(y))/16
        max_error = max(max_error, abs(old-new))
        assert abs(old-new) < 1e-12

for _ in range(10000):
    lo, hi = [rng.random() for _ in range(4)], [rng.random() for _ in range(4)]
    f = rng.random()
    old = (sum(lo)*(1-f)+sum(hi)*f)*0.25
    new = sum(a*(1-f)+b*f for a,b in zip(lo,hi))*0.25
    assert abs(old-new)<1e-12
print(f'10000 bloom and 10000 RGSS filter comparisons passed; max bloom error {max_error:.3g}')

# New squared-derivative branch cutoffs and fourth-root LOD formula.
for _ in range(20000):
    px = 1 / (2**rng.randint(0, 14))
    du, dv = [rng.uniform(-10, 10)*px for _ in range(2)], [rng.uniform(-10, 10)*px for _ in range(2)]
    du2, dv2 = sum(x*x for x in du), sum(x*x for x in dv)
    max2 = max(a*a+b*b for a,b in zip(du,dv))
    old = max(0,math.log2(max(math.sqrt(math.sqrt(du2)*math.sqrt(dv2)),1e-8)/px))
    new = 0.25*math.log2(max((du2/(px*px))*(dv2/(px*px)),1))
    assert abs(old-new)<1e-12
    assert (math.sqrt(max2)<=px)==(max2<=px*px)
    assert (math.sqrt(max2)>=2*px)==(max2>=4*px*px)
print('20000 squared-derivative mip and branch comparisons passed')


# Compare the edge-AA searches for every first crossing, including a miss
# on either side, both endpoint signs and both center polarities.
def edge_coverage(steps, left, right, center_negative):
    # Zero is a miss. Positive and negative distances encode the sign.
    ld = min(steps, abs(left)) if left else steps
    rd = min(steps, abs(right)) if right else steps
    near = left if ld <= rd else right
    if near and (near < 0) != center_negative:
        return max(0.0, 0.5 - min(ld, rd) / (ld + rd))
    return 0.0


def trimmed_coverage(steps, left, right, center_negative):
    for i in range(1, steps):
        a = abs(left) == i
        b = abs(right) == i
        if not a and not b:
            continue
        if a and b:
            break
        if ((left if a else right) < 0) == center_negative:
            break
        far = steps
        for j in range(i + 1, steps):
            if abs(right if a else left) == j:
                far = j
                break
        return max(0.0, 0.5 - i / (i + far))
    return 0.0


cases = 0
for quality in range(1, 17):
    for left in range(-quality, quality + 1):
        for right in range(-quality, quality + 1):
            for sign in (False, True):
                args = quality, left, right, sign
                assert edge_coverage(*args) == trimmed_coverage(*args), args
                cases += 1
print(f"Edge AA matched in {cases} endpoint cases")
