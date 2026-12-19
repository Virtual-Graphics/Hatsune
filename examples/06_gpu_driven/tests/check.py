from pathlib import Path
import subprocess
import sys

reference = None
for mode in sys.argv[2:]:
    path = Path(f'city-{mode[2:]}.ppm')
    result = subprocess.run([sys.argv[1], mode, path], stdout=subprocess.PIPE)
    sys.stdout.buffer.write(result.stdout)
    if result.returncode:
        sys.exit(result.returncode)
    # Fixed camera, deterministic building heights and canal locations.
    assert b'1013/16384 draws' in result.stdout, result.stdout
    header, size, maximum, rgb = path.read_bytes().split(b'\n', 3)
    assert (header, size, maximum) == (b'P6', b'1024 576', b'255')
    assert len(rgb) == 1024 * 576 * 3
    assert sum(c > 150 for c in rgb[2::3]) > 12000
    if reference is None:
        reference = rgb
    assert reference == rgb, f'{mode} differs from manual rendering'
