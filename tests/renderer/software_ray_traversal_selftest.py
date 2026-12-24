"""Independent CPU oracle for the shader's bounded grid traversal and edge cases.
This tests the mathematical algorithm, not native Slang compiler execution.
"""
import math
import random
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = (ROOT / "src/shaders/slang/world_voxel_trace.slang").read_text()
assert "i < 96" in SOURCE and "cell.x + 64 * (cell.z + 64 * cell.y)" in SOURCE
assert "endT > t" in SOURCE and "endT >= limit" in SOURCE


def normalize(v):
    length = math.sqrt(sum(x*x for x in v))
    return tuple(x / length for x in v)


def trace(p, d, limit, grid):
    if not all(0 <= x < 64 for x in p):
        return -1, None
    cell = [math.floor(x) for x in p]
    step = [-1 if v < 0 else 1 for v in d]
    delta = [1 / max(abs(v), 1e-7) for v in d]
    next_t = [abs(c + (a > 0) - x) * dt if abs(v) >= 1e-7 else 1e8
              for c, a, x, dt, v in zip(cell, step, p, delta, d)]
    t = 0
    for i in range(96):
        if not all(0 <= x < 64 for x in cell):
            return -1, None
        end = min(next_t)
        if end > t:
            kind = grid.get(tuple(cell), 0)
            if kind:
                return ((-1, None) if kind == 127 or i == 0 else (1, tuple(cell)))
        if end >= limit:
            return 0, None
        axis = next_t.index(end)
        cell[axis] += step[axis]
        next_t[axis] += delta[axis]
        t = end
    return -1, None


def intersection(p, d, cell):
    lo, hi = -math.inf, math.inf
    for x, v, c in zip(p, d, cell):
        if abs(v) < 1e-7:
            if not c <= x < c+1:
                return math.inf
            continue
        a, b = (c-x)/v, (c+1-x)/v
        lo, hi = max(lo, min(a,b)), min(hi, max(a,b))
    return max(lo, 0) if hi > max(lo, 0) + 1e-12 else math.inf


rng = random.Random(20261213)
for _ in range(20000):
    p = tuple(rng.uniform(8.01, 55.99) for _ in range(3))
    d = normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
    limit = rng.choice((16., 32., 48.))
    # Guaranteed occupied and missing cells near the ray, plus unrelated ones.
    grid = {}
    for _ in range(20):
        t = rng.uniform(0.5, limit + 1)
        cell = tuple(math.floor(x + v*t + rng.uniform(-1.2,1.2)) for x,v in zip(p,d))
        if all(0 <= x < 64 for x in cell):
            grid[cell] = rng.choice((255, 255, 127))
    exit_t = min((64-x)/v if v > 0 else -x/v if v < 0 else math.inf for x,v in zip(p,d))
    distance, first = min(((intersection(p,d,c), c) for c in grid), default=(math.inf,None))
    if distance < min(limit,exit_t):
        expected = (-1,None) if grid[first] == 127 or first == tuple(map(math.floor,p)) else (1,first)
    elif exit_t < limit:
        expected = (-1,None)
    else:
        expected = (0,None)
    assert trace(p,d,limit,grid) == expected, (p,d,expected,trace(p,d,limit,grid))

# Rays through a voxel corner must not hit cells with no occupied segment.
assert trace((1.5,1.5,1.5), normalize((1,1,0)), 4, {(2,1,1):255}) == (0,None)
assert trace((1.5,1.5,1.5), (1,0,0), 4, {(3,1,1):255}) == (1,(3,1,1))
assert trace((1.5,1.5,1.5), (1,0,0), 4, {(3,1,1):127}) == (-1,None)
assert trace((63.5,1.5,1.5), (1,0,0), 4, {}) == (-1,None)
print("20,000 randomized software ray oracle comparisons and edge cases passed")

# Validate hierarchical texture fetch suppression and half-slab intersection
# against a separate analytic AABB oracle. Unlisted cells are known air.
def trace_bricks(p, d, limit, grid, occupied_bricks):
    cell = [math.floor(x) for x in p]
    step = [-1 if v < 0 else 1 for v in d]
    delta = [1 / max(abs(v), 1e-7) for v in d]
    next_t = [abs(c + (a > 0) - x) * dt if abs(v) >= 1e-7 else 1e8
              for c, a, x, dt, v in zip(cell, step, p, delta, d)]
    t, reads, naive = 0., 0, 0
    for _ in range(96):
        if not all(0 <= x < 64 for x in cell):
            return (-1, None), reads, naive
        end = min(next_t)
        if end > t and t < limit:
            naive += 1
            brick = tuple(c//4 for c in cell)
            reads += 1
            if brick not in occupied_bricks:
                more = [3-c%4 if a > 0 else c%4 for c,a in zip(cell,step)]
                jump = min(v+dt*r for v,dt,r in zip(next_t,delta,more))
                crosses = [sum(v+k*dt <= min(jump,limit) for k in range(4))
                           for v,dt in zip(next_t,delta)]
                naive += max(0, sum(crosses) - (jump < limit))
                if jump >= limit:
                    return (0,None), reads, naive
                cell = [c+n*a for c,n,a in zip(cell,crosses,step)]
                next_t = [v+n*dt for v,n,dt in zip(next_t,crosses,delta)]
                t = jump
                continue
            kind = grid.get(tuple(cell), 0)
            if kind == 127:
                return (-1, None), reads, naive
            if kind in (160, 192, 255):
                enter, leave = t, min(end, limit)
                if kind != 255:
                    lo = cell[1] + (0.5 if kind == 192 else 0.)
                    hi = lo + 0.5
                    if abs(d[1]) < 1e-7:
                        if not lo <= p[1] < hi:
                            leave = enter
                    else:
                        a, b = (lo-p[1])/d[1], (hi-p[1])/d[1]
                        enter = max(enter, min(a,b))
                        leave = min(leave, max(a,b))
                if leave > enter:
                    return ((-1, None) if enter <= 0 else (1, tuple(cell))), reads, naive
        if end >= limit:
            return (0, None), reads, naive
        axis = next_t.index(end)
        cell[axis] += step[axis]
        next_t[axis] += delta[axis]
        t = end
    return (-1, None), reads, naive


def box_hit(p, d, cell, kind):
    lower = list(cell)
    upper = [x+1 for x in cell]
    if kind == 160:
        upper[1] -= 0.5
    elif kind == 192:
        lower[1] += 0.5
    enter, leave = 0., math.inf
    for x, v, lo, hi in zip(p, d, lower, upper):
        if abs(v) < 1e-7:
            if not lo <= x < hi:
                return math.inf
        else:
            t0, t1 = (lo-x)/v, (hi-x)/v
            enter, leave = max(enter, min(t0,t1)), min(leave, max(t0,t1))
    return enter if leave > enter else math.inf

assert 'cell += steps * advance' in SOURCE and 'kind == 192' in SOURCE
reads = naive = 0
for _ in range(20000):
    p = tuple(rng.uniform(8.01, 55.99) for _ in range(3))
    d = normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
    limit = rng.choice((16.,32.,48.))
    grid = {}
    for _ in range(6):
        t = rng.uniform(0.5, limit + 1)
        cell = tuple(math.floor(x + v*t + rng.uniform(-1.5,1.5)) for x,v in zip(p,d))
        if all(0 <= x < 64 for x in cell):
            grid[cell] = rng.choice((160,192,255,127))
    brickset = {tuple(x//4 for x in cell) for cell in grid}
    exit_t = min((64-x)/v if v > 0 else -x/v if v < 0 else math.inf for x,v in zip(p,d))
    distance, first = min(((box_hit(p,d,c,k), c) for c,k in grid.items()), default=(math.inf,None))
    if distance < min(limit,exit_t):
        expected = (-1,None) if grid[first] == 127 or distance == 0 else (1,first)
    else:
        expected = (-1,None) if exit_t < limit else (0,None)
    got, r, n = trace_bricks(p,d,limit,grid,brickset)
    assert got == expected, (p,d,expected,got)
    reads += r
    naive += n
assert trace_bricks((1.5,1.75,1.5), (1,0,0), 4, {(3,1,1):160}, {(0,0,0)})[0] == (0,None)
assert trace_bricks((1.5,1.25,1.5), (1,0,0), 4, {(3,1,1):160}, {(0,0,0)})[0] == (1,(3,1,1))
print(f"20,000 hierarchical/slab oracle comparisons passed: {naive} -> {reads} modeled texel reads ({100*(1-reads/naive):.1f}% fewer)")


# Empty-brick exits on an edge must not pick a graze-only blocker.
for signs in [(1,1,1),(-1,-1,-1),(1,-1,1),(1,1,0),(1,0,0)]:
    d = normalize(signs)
    p = (31.5,31.5,31.5)
    for axis in range(3):
        cell = tuple(31+s*8+(i==axis) for i,s in enumerate(signs))
        grid = {cell:255}
        assert trace_bricks(p,d,30,grid,{tuple(c//4 for c in cell)})[0] == trace(p,d,30,grid)
