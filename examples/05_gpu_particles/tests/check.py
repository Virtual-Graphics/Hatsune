from pathlib import Path
import subprocess
import sys

images = {}
for mode in sys.argv[2:]:
    for steps in (1, 12):
        path = Path(f'galaxy-{mode[2:]}-{steps}.ppm')
        result = subprocess.run([sys.argv[1], mode, path, str(steps)])
        if result.returncode:
            sys.exit(result.returncode)
        header, size, maximum, rgb = path.read_bytes().split(b'\n', 3)
        assert (header, size, maximum) == (b'P6', b'960 540', b'255')
        assert len(rgb) == 960 * 540 * 3
        assert sum(b > 100 for b in rgb[2::3]) > 20000
        assert images.setdefault(steps, rgb) == rgb, f'{mode} differs at step {steps}'
assert sum(a != b for a, b in zip(images[1], images[12])) > 90000
