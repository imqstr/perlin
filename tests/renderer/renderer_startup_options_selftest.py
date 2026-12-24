#!/usr/bin/env python3
"""Source contract: a restart-only device preference must survive backend startup and rebuild."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]
gpu = root / 'src/client/systems/renderer/gpu'
source = (gpu / 'context/RenderContextRhi.cpp').read_text(encoding='utf-8')
header = (gpu / 'context/RenderContextRhi.hpp').read_text(encoding='utf-8')

# Queue depth is owned by backend defaults, not a removed user setting.
assert 'lowLatencyRequested' not in header+source
start = source.split('bool RenderContext_rhi::StartDevice(', 1)[1].split('bool RenderContext_rhi::InitializeOffscreen(', 1)[0]
assert not re.search(r'\boptions\s*\.', start)
assert start.index('selected.frames_in_flight') < start.index('selected.upload_ring_bytes / s.framesInFlight') < start.index('gpu.Init(s, pack, &error)')
assert 'StartDevice(api, pack, true)' in source
assert 'bringUp(conduit::api_id(previous))' in source
# Verify that Gpu passes the chosen frame count to the actual device.
core = (gpu / 'device/GpuCore.cpp').read_text(encoding='utf-8')
assert 'dop.frames_in_flight = std::max(1u, s.framesInFlight);' in core
assert 'instance->create_device(dop)' in core
print('renderer_startup_options_selftest OK')
