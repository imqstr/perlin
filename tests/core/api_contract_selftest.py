#!/usr/bin/env python3
"""Verify the configure-time SDK contract with real generated headers."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
p = argparse.ArgumentParser()
p.add_argument('--sdk', type=Path, required=True)
args = p.parse_args()
gen = args.sdk / 'sdk/perlin/gen'
types = (gen / 'abi_types.hpp').read_text(encoding='utf-8')
spec = (gen / 'abi_spec.hpp').read_text(encoding='utf-8')

with tempfile.TemporaryDirectory(prefix='perlin-api-contract-') as tmp:
    base = Path(tmp)
    project = base / 'project'
    project.mkdir()
    (project / 'CMakeLists.txt').write_text(
        'cmake_minimum_required(VERSION 3.28)\nproject(contract LANGUAGES NONE)\n'
        f'include("{(root / "cmake/PerlinApiContract.cmake").as_posix()}")\n'
        'perlin_check_api_contract("${SDK}")\n', encoding='utf-8')

    def check(name, types_text, spec_text, expected=None):
        sdk = base / name / 'SDK checkout'
        headers = sdk / 'sdk/perlin/gen'
        headers.mkdir(parents=True)
        (headers / 'abi_types.hpp').write_text(types_text, encoding='utf-8')
        if spec_text is not None:
            (headers / 'abi_spec.hpp').write_text(spec_text, encoding='utf-8')
        result = subprocess.run(['cmake', '-S', str(project), '-B', str(sdk.parent / 'build'),
                                 f'-DSDK={sdk.as_posix()}'], text=True, capture_output=True)
        output = result.stdout + result.stderr
        if expected is None:
            assert result.returncode == 0, output
        else:
            assert result.returncode != 0 and expected in " ".join(output.split()), output
        print(f'{name}: passed')

    check('complete', types, spec)
    check('missing_material', types.replace('struct TerrainMaterial {', 'struct Removed {'), spec, 'TerrainMaterial')
    check('wrong_revision', re.sub(r'kApiRevision\s*=\s*\d+', 'kApiRevision = 13', types), spec,
          'API revision >= 14')
    check('missing_type', types.replace('enum class ScreenRoute :', 'enum class MissingRoute :'), spec,
          'ScreenRoute')
    check('missing_request', types.replace('struct AudioVoiceSeekRequest {', 'struct RemovedRequest {'), spec,
          'AudioVoiceSeekRequest')
    check('wrong_op_id', spec_text=spec.replace('ScreenReplace = 0x8230,', 'ScreenReplace = 0x9230,'),
          types_text=types, expected='Op::ScreenReplace (0x8230)')
    check('missing_op_spec', types, spec.replace('struct OpSpec<Op::AudioVoiceStart>', 'struct MissingAudioSpec'),
          'Op::AudioVoiceStart (0x8220)')
    check('wrong_event', types, spec.replace('ScreenReplaceFrame = 80,', 'ScreenReplaceFrame = 81,'),
          'Event::ScreenReplaceFrame (80)')
    check('missing_header', types, None, 'requires the generated perlin-api SDK headers')
