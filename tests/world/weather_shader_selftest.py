"""Check that the dedicated weather program survives adapter generation."""
import pathlib
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'tools'))
import gen_renderdragon_shaders as gen

# Unrelated RenderDragon materials do not affect the local precipitation pass.
gen.upstream = lambda root, family, render_pass, args, name, *unused, **kw: (
    f'vec4 {name}({args}) {{ return vec4_splat(1.0); }}'
)
with tempfile.TemporaryDirectory() as temp:
    root = pathlib.Path(temp)
    gen.generate(root, root / 'out')
    shader = (root / 'out' / 'weather.slang').read_text()
    assert 'rdBase(v_texcoord0) * v_color0' in shader
    assert 'color.a < u_uiParams.x' in shader and 'discard' in shader
    assert 'mix(color.rgb, u_fogColor.rgb, v_fogAmount)' in shader
    assert 'color.a *=' not in shader
    assert 'rdOcclusion' not in shader
    for name in ('entity', 'particle', 'particle_instances', 'nametag', 'ui', 'entity_glint'):
        stage = (root / 'out' / (name + '.slang')).read_text()
        assert 'output.v_light' not in stage
        assert ('glintC =' in stage) == (name == 'entity_glint')
        assert ('output.v_fogAmount' in stage) == (name in ('entity', 'particle', 'particle_instances'))
        assert stage.count('nointerpolation vec4 v_uiParams') == 2
        assert stage.count('nointerpolation vec4 v_uiOverlay') == 2
        # Matrices and corners arrive from the camera, so no large coordinate is left to subtract.
        assert 'u_camera' not in stage
    # All generated terrain stages must consume the CPU's conservative bound.
    for name in ('terrain_solid', 'terrain_cutout', 'terrain_translucent'):
        terrain = (root / 'out' / (name + '.slang')).read_text()
        assert 'light.x < u_dynParams.w' in terrain
        assert 'dynamicLevel(relative)' in terrain
        vivid = (pathlib.Path(__file__).resolve().parents[2] /
                 'src/shaders/slang/programs' / ('vv_' + name + '.slang')).read_text()
        assert 'light.x < u_dynParams.w' in vivid
        assert 'dynamicLevel(cell)' in vivid
print('Weather shader generation regression passed')
