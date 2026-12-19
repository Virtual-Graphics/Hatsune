from pathlib import Path
import subprocess
import sys

# Count unit squares whose horizontal projection overlaps the frustum at the
# back of the square, including squares straddling the far plane.
columns, rows = 65, 43
visible = sum(z <= 38.5 and abs(x) - 0.5 <= (z + 1) / 1.25
              for z in range(1, rows + 1) for x in range(-32, 33))
assert 0 < visible < columns * rows


def render(mode, stages, debug):
    path = Path(f'valley-{mode[2:]}-{stages[2:]}{"-tiles" if debug else ""}.ppm')
    args = [sys.argv[1], mode, stages]
    if debug:
        args.append('--meshlets')
    result = subprocess.run([*args, path], stdout=subprocess.PIPE)
    sys.stdout.buffer.write(result.stdout)
    if result.returncode:
        sys.exit(result.returncode)
    expected = visible if stages == '--task' else columns * rows
    assert f'{expected}/{columns * rows} meshlets'.encode() in result.stdout, result.stdout
    header, size, maximum, rgb = path.read_bytes().split(b'\n', 3)
    assert (header, size, maximum) == (b'P6', b'1280 720', b'255')
    assert len(rgb) == 1280 * 720 * 3
    return rgb


images = {}
for mode in sys.argv[2:]:
    for stages in ('--mesh-only', '--task'):
        for debug in (False, True):
            rgb = render(mode, stages, debug)
            assert images.setdefault(debug, rgb) == rgb, (mode, stages, debug)


def pixel(x, y):
    offset = 3 * (1280 * y + x)
    return images[False][offset:offset + 3]


# Compare against features of the scene, not just another execution path.
assert min(pixel(760, 187)) > 240  # Sun
r, g, b = pixel(640, 410)  # Water
assert min(g, b) > r + 50
assert max(pixel(1180, 670)) < 90  # Shadowed cliff
sky = 3 * 1280 * 50
assert images[False][:sky] == images[True][:sky]
assert sum(a != b for a, b in zip(images[False], images[True])) > 1280 * 720
