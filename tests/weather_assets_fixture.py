"""Exercise client asset extraction without downloading or redistributing Minecraft assets."""
import pathlib
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib


def png(width, height, rgba):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            rows.extend(rgba(x, y))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


def main():
    exe = str(pathlib.Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as temp:
        root = pathlib.Path(temp)
        jar = root / 'client.jar'
        data = root / 'data'
        assets = data / 'assets'
        assets.mkdir(parents=True)
        (assets / '.ready10').write_text('1')
        assert subprocess.run([exe, '--check-ready', str(data)]).returncode == 1
        with zipfile.ZipFile(jar, 'w') as archive:
            base = 'assets/minecraft/textures/'
            names = ('ari', 'efe', 'kai', 'makena', 'noor', 'sunny', 'zuri')
            for i, name in enumerate(names):
                folder = 'slim' if i % 2 else 'wide'
                archive.writestr(base + f'entity/player/{folder}/{name}.png',
                                 png(64, 64, lambda x, y: (x, y, i, 255)))
            archive.writestr(base + 'environment/rain.png', png(64, 256, lambda x, y: (50, 80, 170, 153 if x == 9 and 2 <= y <= 15 else 0)))
            archive.writestr(base + 'environment/snow.png', png(64, 256, lambda x, y: (255, 255, 255, 255 if x == 40 and y == 91 else 0)))
            archive.writestr(base + 'item/spyglass_model.png', png(16, 16, lambda x, y: (x, y, 20, 255)))
            # These synthetic GUI files satisfy the existing client asset readiness
            # threshold. No copyrighted asset is embedded in the test.
            for name in ('button', 'button_highlighted', 'button_disabled', 'text_field', 'text_field_highlighted'):
                archive.writestr(base + 'gui/sprites/widget/' + name + '.png', png(16, 16, lambda x, y: (20, x, y, 255)))
        subprocess.run([exe, str(jar), str(data)], check=True)
        subprocess.run([exe, '--check-ready', str(data)], check=True)
        assert {p.stem for p in (assets / 'default-skins').glob('*.png')} == set(names)
        (assets / 'weather_rain.png').unlink()
        assert subprocess.run([exe, '--check-ready', str(data)]).returncode == 1
        subprocess.run([exe, str(jar), str(data)], check=True)
        subprocess.run([exe, '--check-ready', str(data)], check=True)


if __name__ == '__main__':
    main()
