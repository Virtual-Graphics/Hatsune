from pathlib import Path
import subprocess
import sys

path = Path('materials.ppm')
result = subprocess.run([sys.argv[1], path])
if result.returncode:
    sys.exit(result.returncode)
header, size, maximum, rgb = path.read_bytes().split(b'\n', 3)
assert (header, size, maximum) == (b'P6', b'900 600', b'255')
assert len(rgb) == 900 * 600 * 3
assert max(rgb[:3]) < 32
for i, dominant in enumerate([1, 0, 2, 2, 1, 0]):
    center = (150 + (i // 3) * 300) * 900 + 150 + (i % 3) * 300
    r, g, b = rgb[3 * center:3 * center + 3]
    assert (r, g, b)[dominant] == max(r, g, b) and max(r, g, b) - min(r, g, b) > 80, (i, r, g, b)
