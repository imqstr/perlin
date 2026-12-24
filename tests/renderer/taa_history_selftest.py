"""Reference check for TAA neighborhood reduction (not native shader execution)."""
from pathlib import Path
import math
import random

shader = (Path(__file__).resolve().parents[2] / 'src/shaders/slang/programs/taa.slang').read_text()
assert 'bool history = u_taa.y > 0.5;' in shader
assert 'float centreDepth = history ? fetchDepth(base) : 0.0;' in shader
assert 'float nearest = centreDepth;' in shader
assert 'if (x != 0 || y != 0)' in shader
assert shader.index('if (!ok)') < shader.index('vec3 mean = m1 / 9.0;')


def reduce_neighborhood(colors, depths, offset, history, optimized):
    reads = 0
    nearest = 0.0
    index = 4  # center wins equal-depth ties
    if history or not optimized:
        nearest = depths[index]
        reads += 1
    sums = [0.0] * 3
    m1 = [0.0] * 3
    m2 = [0.0] * 3
    wsum = 0.0
    for i, color in enumerate(colors):
        x, y = i % 3 - 1, i // 3 - 1
        w = math.exp(-1.6 * ((x - offset[0]) ** 2 + (y - offset[1]) ** 2))
        for c in range(3):
            sums[c] += color[c] * w
            if history or not optimized:
                m1[c] += color[c]
                m2[c] += color[c] * color[c]
        wsum += w
        if not optimized or (history and i != 4):
            reads += 1
            if depths[i] > nearest:
                nearest, index = depths[i], i
    resolved = tuple(c / max(wsum, 0.0001) for c in sums)
    if not history or nearest <= 0.0000001:
        return (resolved,), reads
    return (resolved, nearest, index, tuple(m1), tuple(m2)), reads


rng = random.Random(48902)
old_reads = new_reads = 0
for _ in range(20000):
    colors = [tuple(rng.random() for _ in range(3)) for _ in range(9)]
    depths = [rng.randrange(5) / 4.0 for _ in range(9)]
    offset = (rng.random() - 0.5, rng.random() - 0.5)
    history = bool(rng.randrange(2))
    old, a = reduce_neighborhood(colors, depths, offset, history, False)
    new, b = reduce_neighborhood(colors, depths, offset, history, True)
    assert old == new
    assert a == 10 and b == (9 if history else 0)
    old_reads += a
    new_reads += b
print(f'20000 modeled TAA neighborhoods: {old_reads} -> {new_reads} depth samples (mixed history validity)')
