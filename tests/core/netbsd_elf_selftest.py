#!/usr/bin/env python3
import importlib.util
import pathlib
import struct

ROOT = pathlib.Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('brand', ROOT / 'tools/ci/check_netbsd_elf.py')
brand = importlib.util.module_from_spec(spec)
spec.loader.exec_module(brand)
note = struct.pack('<III8sI', 7, 4, 1, b'NetBSD\0', 1000000000)


def fixture(payload, machine=62):
    return (struct.pack('<16sHHIQQQIHHHHHH', b'\x7fELF\x02\x01\x01', 3, machine, 1, 0, 64, 0, 0, 64, 56, 1, 64, 0, 0)
            + struct.pack('<IIQQQQQQ', 4, 4, 120, 0, 0, len(payload), len(payload), 4) + payload)


assert brand.native_note(fixture(note)) == 1000000000
for invalid in (fixture(note + bytes(1024)), fixture(note, 183), fixture(note[:-1]), fixture(note.replace(b'NetBSD', b'Linuxx'))):
    try:
        brand.native_note(invalid)
    except ValueError:
        pass
    else:
        raise AssertionError('invalid ELF accepted')
print('NetBSD ELF identification cases passed')
