"""Check early-occlusion history rejection against the original predicate."""
from pathlib import Path
import random

root = Path(__file__).resolve().parents[2]
shader = (root / 'src/shaders/slang/programs/terrain_cull.slang').read_text()
graph = (root / 'src/shaders/hlsl/terrain_cull_graph.hlsl').read_text()
for text in (shader, graph):
    # The shared early section path, not the independent shadow branch.
    gate = text.index('if (push.mode == 1u && visibility[i] == 0u)')
    assert gate < text.index('SectionRecord r = records[i];', gate)
    assert text.count('if (push.mode == 1u && visibility[i] == 0u)') == 1

rng = random.Random(729343)
old_reads = new_reads = 0
for _ in range(200_000):
    mode = rng.randrange(4)
    visibility = rng.randrange(3)
    alive = all(rng.randrange(5) != 0 for _ in range(3))
    seen = bool(rng.randrange(2))
    if mode == 3:
        # Shadow culling has separate bounds and never depends on history.
        continue
    old_reads += 1
    old = (alive and (mode == 0 or (mode == 1 and visibility != 0)),
           mode == 2 and alive and seen and visibility == 0,
           int(alive and seen) if mode == 2 else visibility)
    if mode == 1 and visibility == 0:
        new = (False, False, visibility)
    else:
        new_reads += 1
        new = (alive and mode in (0, 1),
               mode == 2 and alive and seen and visibility == 0,
               int(alive and seen) if mode == 2 else visibility)
    assert old == new
assert new_reads < old_reads
print(f'200000 modeled cull cases: {old_reads} -> {new_reads} section reads (mixed modes)')
