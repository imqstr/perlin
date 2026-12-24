"""Check clip-space coverage and state isolation of the hurt/fade draw."""
from pathlib import Path
import re

gpu = Path(__file__).resolve().parents[1] / "src/client/systems/renderer/gpu"
resources = (gpu / "passes/Resources.cpp").read_text()
data = resources.split("PositionVertex> screen = {", 1)[1].split("};", 1)[0]
vertices = [tuple(map(float, re.findall(r"(-?[0-9.]+)f", row)))
            for row in re.findall(r"{([^}]+)}", data)]
assert len(vertices) == 3
for x in (-1, 1):
    for y in (-1, 1):
        sides = []
        for (a, b, z), (c, d, _) in zip(vertices, vertices[1:] + vertices[:1]):
            assert 0 <= z <= 1
            sides.append((c - a) * (y - b) - (d - b) * (x - a))
        assert min(sides) >= 0 or max(sides) <= 0

world = (gpu / "context/RenderContextRhiWorld.cpp").read_text()
draw = world.split("::DrawScreenTint() {", 1)[1].split("\n    }", 1)[0]
before, after = draw.split("Submit(target,", 1)
assert "compare_op::always" in before and "cull_mode::none" in before
assert "PackRunning() ? View::Gui : View::Late" in before
assert before.index("vd.proj = glm::mat4(1.0f)") < before.index("SetMatrix(glm::value_ptr(vd.proj))")
assert "SetMatrix(mvp)" in after and "vd.proj = savedProj" in after and "vd.view = savedView" in after
print("Screen tint coverage and draw state OK")
