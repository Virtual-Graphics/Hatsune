from pathlib import Path
import subprocess
import sys

reference = None
for mode in sys.argv[2:]:
    path = Path(f'bloom-{mode[2:]}.ppm')
    result = subprocess.run([sys.argv[1], mode, path])
    if result.returncode:
        sys.exit(result.returncode)
    header, size, maximum, rgb = path.read_bytes().split(b'\n', 3)
    assert (header, size, maximum) == (b'P6', b'769 433', b'255')
    assert len(rgb) == 769 * 433 * 3
    assert rgb[-3:] == bytes((7, 18, 35))
    # The unlit sky, halo outside the ring, and the bright ring itself.
    def green(radius):
        return rgb[3 * (216 * 769 + 384 + radius) + 1]
    assert green(300) == 18 < 50 < green(130) < green(123) == 255
    if reference is None:
        reference = rgb
    assert reference == rgb, f'{mode} differs from manual rendering'
