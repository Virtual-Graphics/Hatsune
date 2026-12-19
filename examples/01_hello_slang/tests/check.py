from pathlib import Path
import subprocess
import sys

path = Path('mandelbrot.ppm')
result = subprocess.run([sys.argv[1], path])
if result.returncode:
    sys.exit(result.returncode)
header, size, maximum, rgb = path.read_bytes().split(b'\n', 3)
assert (header, size, maximum) == (b'P6', b'801 451', b'255')
assert len(rgb) == 801 * 451 * 3
center = 3 * (225 * 801 + 400)
assert rgb[center:center + 3] == bytes((5, 6, 20))
assert rgb[3 * 800:3 * 801] == rgb[-3:] and max(rgb[-3:]) > 120
assert len(set(rgb[3 * 801 * 225 : 3 * 801 * 226])) > 80
