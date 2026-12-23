#!/usr/bin/env python3
"""Compare Perlite's packet ID table against the supplied pinned upstream schema.

A matching table does not establish wire format or gameplay parity. Perlite's
locally patched type definitions are listed for review, not silently replaced.
"""
import argparse
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('protocol', type=Path, nargs='?', default=root / 'vendor/minecraft-data/protocol.json', help='Path to pinned Bedrock protocol.json from Minecraft-data')
args = parser.parse_args()
if not args.protocol.is_file():
    parser.error('supply the path to data/bedrock/1.26.60/protocol.json in your external Minecraft-data checkout')
upstream = json.loads(args.protocol.read_text())['types']
local = json.loads((root / 'protocol/bedrock-1.26.60.json').read_text())['types']
def ids(types):
    return types['mcpe_packet'][1][0]['type'][1]['mappings']
a, b = ids(upstream), ids(local)
diff = sorted((k for k in a.keys() | b.keys() if a.get(k) != b.get(k)), key=int)
print(f'Packet ID mappings: {len(a)} upstream, {len(b)} Perlite; {len(diff)} differences')
for k in diff:
    print(k, a.get(k), b.get(k))
changed = sorted(k for k in upstream.keys() & local.keys() if upstream[k] != local[k])
print(f'{len(changed)} modified type definitions: ' + ', '.join(changed))
print('Additional local types: ' + ', '.join(sorted(local.keys() - upstream.keys())))
print('Missing local types: ' + ', '.join(sorted(upstream.keys() - local.keys())))
raise SystemExit(bool(diff or upstream.keys() - local.keys()))
