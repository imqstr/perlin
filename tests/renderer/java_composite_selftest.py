"""Compare the built-in Java edge weights for all eight-neighbor edge patterns."""
from itertools import product
from pathlib import Path

root = Path(__file__).resolve().parents[2] / "src/shaders/slang/programs"
taa = (root / "java_composite6.slang").read_text()
fxaa = (root / "java_composite7.slang").read_text()
terrain = (root / "java_gbuffers_terrain.slang").read_text()
assert taa.index("if (motion > 0.0)") < taa.index("float z0Linear = GetLinearDepth(texelFetch")
assert fxaa.index("if (skipFXAA > 0.0)") < fxaa.index("float z0 = GetLinearDepth(texelFetch")
start = terrain.index("void stageMain()", terrain.index("namespace fs_stage"))
assert start < terrain.index("dcdx = dFdx", start) < terrain.index("if (color.a <= 0.5) discard", start)
assert terrain.index("if (color.a <= 0.5) discard", start) < terrain.index("tAmin =", start)

# 0 is not an edge, 1 is far, 2 is near, and 3 is near with material 253.
cases = 0
for neighborhood in product(range(4), repeat=8):
    original = 0
    for sample in neighborhood:
        if sample:
            original = 6
            if sample == 3:
                original *= 3
    last = next((sample for sample in reversed(neighborhood) if sample), 0)
    for distance in (0.0, 0.001, 1.0):
        motion = min(distance, 0.05)
        optimized = (18 if last == 3 else 6) if motion and last else 0
        for center in (1, 3):
            assert motion * (original * center) == motion * (optimized * center)
        for dark in (False, True):
            previous = min(20 * distance, 1.0)
            if any(neighborhood):
                previous = 0.0
            if dark:
                previous = 0.0
            current = min(20 * distance, 1.0)
            if current > 0 and (dark or any(neighborhood)):
                current = 0.0
            assert current == previous
        cases += 1
print(f"{cases} Java TAA and FXAA motion and neighborhood combinations passed")
