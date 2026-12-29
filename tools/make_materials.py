"""Draw the cartoon PBR sets in large_assets/materials.

Every material is a folder with three 512 px PNGs in the glTF convention:
  albedo.png  sRGB base color
  normal.png  tangent-space normal, +Y up in the image (OpenGL)
  orm.png     occlusion, roughness and metalness in R, G and B

The style is flat paint: two or three tones, large rounded shapes and a few
hand-drawn marks with quiet space between them. Only shapes you could pick out
from across the room have relief. There is no grain or noise in any map.

    python tools/make_materials.py [--only oak brick] [--sheet preview.png]
"""

import argparse
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import zlib

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter

SIZE = 512
DETAIL = 4  # Shapes are drawn this much larger, then averaged down for smooth edges.
OUTPUT = Path(__file__).resolve().parents[1] / "large_assets/materials"
TAU = 2 * np.pi


def tone(value):
    return tuple((value >> s) & 255 for s in (16, 8, 0))


class Canvas:
    """Paints color, height and roughness together. Shapes wrap at every border."""

    def __init__(self, color, rough):
        side = SIZE * DETAIL
        self.color = Image.new("RGB", (side, side), tone(color))
        self.height = Image.new("L", (side, side), 128)
        self.rough = Image.new("L", (side, side), round(rough * 255))

    def shape(self, points, color, height=None, rough=None):
        points = np.asarray(points, float)
        low, high = points.min(0), points.max(0)
        for x in range(int(np.floor(-high[0])) + 1, int(np.ceil(1 - low[0]))):
            for y in range(int(np.floor(-high[1])) + 1, int(np.ceil(1 - low[1]))):
                at = [tuple(p) for p in (points + [x, y]) * SIZE * DETAIL]
                ImageDraw.Draw(self.color).polygon(at, fill=tone(color))
                if height is not None:
                    ImageDraw.Draw(self.height).polygon(at, fill=round(128 + 127 * height))
                if rough is not None:
                    ImageDraw.Draw(self.rough).polygon(at, fill=round(255 * rough))

    def maps(self, relief=0.0, round_off=3.0, ao=0.0, metal=0.0):
        """Relief is the depth of a full-height step in pixels. Edges are rounded before shading."""
        small = [np.asarray(i.resize((SIZE, SIZE), Image.BOX), float) / 255 for i in (self.color, self.height, self.rough)]
        color, height, rough = small
        height = gaussian_filter(height * 2 - 1, round_off, mode="wrap")
        slope = relief * SIZE / 512
        dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5 * slope
        down = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5 * slope
        normal = np.stack([-dx, down, np.ones_like(dx)], -1)
        normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
        hidden = np.maximum(gaussian_filter(height, 7, mode="wrap") - height, 0)
        occlusion = np.clip(1 - ao * hidden, 0.4, 1)
        return {
            "albedo": color,
            "normal": normal * 0.5 + 0.5,
            "orm": np.stack(np.broadcast_arrays(occlusion, rough, metal), -1),
        }


# --- Marks ------------------------------------------------------------------


def stroke(at, angle, length, width, bend=0.0, taper=0.7):
    """A brush mark that swells in the middle and curves to one side."""
    t = np.linspace(0, 1, 28)
    x = (t - 0.5) * length
    y = bend * length * (1 - (2 * t - 1) ** 2)
    half = 0.5 * width * np.sin(np.pi * t) ** taper
    outline = np.concatenate([np.stack([x, y - half], -1), np.stack([x, y + half], -1)[::-1]])
    c, s = np.cos(angle), np.sin(angle)
    return outline @ np.array([[c, s], [-s, c]]) + at


def wave(at, length, width, sway, turns=1.0, phase=0.0, upright=False):
    """A long tapered line that wanders, for grain and ripples."""
    t = np.linspace(0, 1, 90)
    x = (t - 0.5) * length
    y = sway * np.sin(TAU * turns * t + phase)
    half = 0.5 * width * np.sin(np.pi * t) ** 0.55
    outline = np.concatenate([np.stack([x, y - half], -1), np.stack([x, y + half], -1)[::-1]])
    return (outline[:, ::-1] if upright else outline) + at


def blob(rng, at, radius, wobble=0.16, stretch=(1, 1)):
    """A soft cloud-like patch."""
    a = np.linspace(0, TAU, 100, endpoint=False)
    r = 1 + sum(wobble / k * np.sin(k * a + rng.uniform(0, TAU)) for k in (2, 3, 4))
    return np.stack([np.cos(a) * r * stretch[0], np.sin(a) * r * stretch[1]], -1) * radius + at


def pebble(rng, at, radius, sides=6):
    """A chunky chip with rounded corners."""
    a = np.sort((np.arange(sides) + rng.uniform(-0.3, 0.3, sides)) / sides * TAU)
    corners = np.stack([np.cos(a), np.sin(a)], -1) * rng.uniform(0.78, 1.1, (sides, 1)) * radius
    for _ in range(3):  # Chaikin's corner cutting
        after = np.roll(corners, -1, 0)
        corners = np.stack([0.75 * corners + 0.25 * after, 0.25 * corners + 0.75 * after], 1).reshape(-1, 2)
    return corners + at


def slab(x0, y0, x1, y1, radius, rng=None, wobble=0.0):
    """A rounded rectangle, optionally with slightly uneven corners."""
    shift = rng.uniform(-wobble, wobble, (4, 2)) if rng is not None else np.zeros((4, 2))
    points = []
    for i, (cx, cy) in enumerate([(x1, y1), (x0, y1), (x0, y0), (x1, y0)]):
        a = np.linspace(0, np.pi / 2, 9) + i * np.pi / 2
        inner = [cx - radius * (1 if cx == x1 else -1), cy - radius * (1 if cy == y1 else -1)]
        points.append(np.stack([np.cos(a), np.sin(a)], -1) * radius + inner + shift[i])
    return np.concatenate(points)


def spread(rng, count, apart=1.0):
    """Even but irregular positions, measured around the borders."""
    chosen = [rng.random(2)]
    while len(chosen) < count:
        options = rng.random((40, 2))
        gap = np.abs(options[:, None] - np.array(chosen)[None])
        gap = np.hypot(*np.moveaxis(np.minimum(gap, 1 - gap) * [1, apart], -1, 0)).min(1)
        chosen.append(options[gap.argmax()])
    return chosen


# --- Household surfaces -----------------------------------------------------


def oak(rng):
    c = Canvas(0xE3B27C, 0.52)
    for i, at in enumerate(spread(rng, 9, 3.0)):
        light = i % 3 == 2
        line = wave(at, rng.uniform(0.50, 0.95), rng.uniform(0.034, 0.056), rng.uniform(0.010, 0.022), 1, rng.uniform(0, TAU))
        c.shape(line, 0xEDC292 if light else 0xD49E67, 0.0 if light else -0.5, 0.50 if light else 0.58)
    for at in ([0.30, 0.34],):
        for radius, color in ((0.060, 0xD49E67), (0.041, 0xE3B27C), (0.022, 0xC58D58)):
            c.shape(blob(rng, at, radius, 0.05, (1.7, 0.9)), color, -0.4)
    return c.maps(relief=3.0, ao=0.2)


def linen(rng):
    c = Canvas(0xF2E1C4, 0.92)
    cells = 8
    for i in range(cells):
        for j in range(cells):
            at = (np.array([i, j]) + 0.5) / cells
            c.shape(stroke(at, 0 if (i + j) % 2 else np.pi / 2, 0.092, 0.034), 0xE8D2AE, 0.55, 0.88)
    return c.maps(relief=5.0, round_off=4, ao=0.2)


def plaster(rng):
    c = Canvas(0xFBECD2, 0.85)
    for at in spread(rng, 5):
        c.shape(blob(rng, at, rng.uniform(0.11, 0.19), 0.2, (1.35, 0.8)), 0xF6E3C3, None, 0.88)
    for at in spread(rng, 7):
        c.shape(stroke(at, rng.uniform(-0.6, -0.2), rng.uniform(0.10, 0.18), 0.022, 0.06), 0xFFF5E2, 0.6, 0.80)
    return c.maps(relief=4.0, round_off=4)


def terrazzo(rng):
    c = Canvas(0xF0EAE2, 0.30)
    colors = [0xD8CBC0, 0xE6C3AE, 0xC4C6C4, 0xFBF7F0]
    for i, at in enumerate(spread(rng, 34)):
        c.shape(pebble(rng, at, rng.uniform(0.026, 0.056), rng.integers(4, 7)), colors[i % 4], None, 0.22)
    return c.maps()


def glaze(rng):
    c = Canvas(0xF7F5F0, 0.18)
    for at in spread(rng, 3):
        c.shape(blob(rng, at, rng.uniform(0.15, 0.22), 0.18), 0xF0EEE9, 0.25, 0.21)
    return c.maps(relief=2.0, round_off=12)


def metal(rng):
    c = Canvas(0xD6D4D0, 0.30)
    for i, at in enumerate(spread(rng, 11, 4.0)):
        light = i % 2
        c.shape(stroke(at, 0, rng.uniform(0.5, 0.95), rng.uniform(0.03, 0.07)), 0xE6E4E0 if light else 0xC7C5C1, None, 0.25 if light else 0.36)
    return c.maps(metal=1.0)


def tile(rng):
    c = Canvas(0xC9C2B6, 0.80)
    for i in range(2):
        for j in range(2):
            face = 0xF6F3EB if (i + j) % 2 else 0xECE8DE
            x, y = i / 2, j / 2
            c.shape(slab(x + 0.010, y + 0.010, x + 0.490, y + 0.490, 0.035), face, 1.0, 0.20)
            # One painted glint in the corner that faces the light.
            c.shape(stroke([x + 0.105, y + 0.105], -np.pi / 4, 0.12, 0.022), 0xFFFFFF, 1.0, 0.16)
            c.shape(stroke([x + 0.145, y + 0.145], -np.pi / 4, 0.055, 0.015), 0xFFFFFF, 1.0, 0.16)
    return c.maps(relief=5.0, ao=0.35)


def shingles(rng):
    """Scalloped courses. Each one hangs over the course below, toward the image bottom."""
    rows = columns = 4
    c = Canvas(0xB9B0A8, 0.72)
    faces = [0xDCD4CC, 0xD0C7BF, 0xE5DED7]
    pick = rng.permutation(np.arange(rows * columns) % 3)
    a = np.linspace(0, np.pi, 24)

    def scallop(x, y, half, drop):
        curve = np.stack([x + half * np.cos(a), y + drop * np.sin(a) ** 0.75], -1)
        return np.concatenate([[[x + half, y - 0.27]], curve, [[x - half, y - 0.27]]])

    # Work from the lowest course upward. Whole courses are drawn past the borders instead of wrapping.
    for row in range(rows + 1, -2, -1):
        for column in range(-1, columns + 1):
            x = (column + 0.5 + 0.5 * (row % 2)) / columns
            y = (row + 0.72) / rows
            face = faces[pick[(row % rows) * columns + column % columns]]
            for points, color, height in (
                (scallop(x, y + 0.012, 0.124, 0.088), 0x9C9188, -0.8),
                (scallop(x, y, 0.117, 0.080), face, 0.6),
            ):
                at = [tuple(p) for p in points * SIZE * DETAIL]
                ImageDraw.Draw(c.color).polygon(at, fill=tone(color))
                ImageDraw.Draw(c.height).polygon(at, fill=round(128 + 127 * height))
    return c.maps(relief=6.0, ao=0.35)


def brick(rng):
    columns, rows = 3, 6
    c = Canvas(0xEBD3BC, 0.90)
    faces = [0xD9855F, 0xCB7452, 0xE39A74]
    pick = rng.permutation(np.arange(rows * columns) % 3)
    for row in range(rows):
        for column in range(columns):
            x, y = (column + 0.5 * (row % 2)) / columns, row / rows
            face = slab(x + 0.010, y + 0.011, x + 1 / columns - 0.010, y + 1 / rows - 0.011, 0.022, rng, 0.003)
            c.shape(face, faces[pick[row * columns + column]], 1.0, 0.80)
            if rng.random() < 0.45:
                start = x + rng.uniform(0.09, 0.15)
                c.shape(stroke([start, y + 0.045], 0, 0.095, 0.014), 0xF0B490, 1.0, 0.76)
    return c.maps(relief=6.0, ao=0.35)


def terracotta(rng):
    c = Canvas(0xDB9370, 0.80)
    for at in spread(rng, 3):
        c.shape(blob(rng, at, 0.16, 0.15, (1.5, 0.7)), 0xD38762, None, 0.84)
    for i, y in enumerate((0.16, 0.52, 0.83)):
        c.shape(wave([rng.random(), y], 0.8, 0.016, 0.003, 1), 0xE8A987 if i % 2 else 0xCB7E5A, 0.6 if i % 2 else -0.6)
    return c.maps(relief=3.0)


# --- Outdoors ---------------------------------------------------------------


def paving(rng):
    c = Canvas(0xB9AEA0, 0.90)
    faces = [0xE2DACD, 0xD9D0C2, 0xE9E2D6, 0xDDD5C8]
    for i in range(2):
        for j in range(2):
            x, y = i / 2, j / 2
            c.shape(slab(x + 0.009, y + 0.009, x + 0.491, y + 0.491, 0.045, rng, 0.004), faces[i * 2 + j], 1.0, 0.82)
            for _ in range(2):
                at = [x + rng.uniform(0.1, 0.4), y + rng.uniform(0.1, 0.4)]
                c.shape(pebble(rng, at, rng.uniform(0.008, 0.014)), 0xC9BFB0, 0.6)
    c.shape(stroke([0.38, 0.10], 0.9, 0.12, 0.013, 0.12), 0xC9BFB0, 0.5)
    c.shape(stroke([0.62, 0.87], -0.7, 0.10, 0.012, -0.1), 0xC9BFB0, 0.5)
    return c.maps(relief=6.0, ao=0.3)


def asphalt(rng):
    c = Canvas(0x8B909B, 0.88)
    for at in spread(rng, 4):
        c.shape(blob(rng, at, rng.uniform(0.12, 0.19), 0.2, (1.3, 0.8)), 0x858A95, None, 0.92)
    for i, at in enumerate(spread(rng, 16)):
        c.shape(pebble(rng, at, rng.uniform(0.006, 0.012)), 0x9DA2AC if i % 3 else 0x7A7F8B, None, 0.8)
    return c.maps()


def sand(rng):
    c = Canvas(0xF6DEAB, 0.92)
    for at in spread(rng, 3):
        c.shape(blob(rng, at, 0.16, 0.2, (1.5, 0.7)), 0xF9E6BC, 0.2)
    for at in spread(rng, 9, 1.8):
        c.shape(wave(at, rng.uniform(0.22, 0.38), 0.018, 0.013, 1.5), 0xEBCB90, -0.7)
    for at in spread(rng, 12):
        c.shape(pebble(rng, at, rng.uniform(0.005, 0.010)), 0xE3BE80, None)
    return c.maps(relief=4.0, round_off=4, ao=0.1)


def turf(rng):
    """Gouache: broad overlapping dabs that follow one gentle flow, in close warm and cool greens."""
    c = Canvas(0x8DC36C, 0.90)
    greens = [0x7DB563, 0x86BD66, 0x8DC36C, 0x97CA70, 0xA3D178]
    swirl = rng.uniform(0, TAU, 4)

    def flow(at):
        return 0.55 * np.sin(TAU * at[0] + swirl[0]) + 0.45 * np.sin(TAU * at[1] + swirl[1]) - 0.35

    def pigment(at):
        # Neighboring dabs share a color, which builds large soft masses.
        return 0.5 + 0.27 * np.sin(TAU * (at[0] + at[1]) + swirl[2]) + 0.23 * np.sin(TAU * (at[0] - at[1]) + swirl[3])

    for count, length, width, height in ((40, 0.36, 0.150, 0.0), (52, 0.25, 0.085, 0.15), (34, 0.16, 0.046, 0.3)):
        for at in spread(rng, count):
            pick = np.clip(pigment(at) + rng.uniform(-0.16, 0.16), 0, 0.999)
            long = length * rng.uniform(0.8, 1.2)
            dab = stroke(at, flow(at) + rng.uniform(-0.15, 0.15), long, width, rng.uniform(-0.10, 0.10), 0.38)
            c.shape(dab, greens[int(pick * len(greens))], height)
    return c.maps(relief=2.5, round_off=5)


def bark(rng):
    c = Canvas(0x946752, 0.90)
    for i, at in enumerate(spread(rng, 15, 0.35)):
        light = i % 3 == 2
        line = wave(at, rng.uniform(0.35, 0.75), rng.uniform(0.030, 0.052), 0.016, 1, rng.uniform(0, TAU), True)
        c.shape(line, 0xA87A62 if light else 0x7D5442, 0.5 if light else -0.8)
    for radius, color in ((0.060, 0x7D5442), (0.040, 0xA87A62), (0.020, 0x7D5442)):
        c.shape(blob(rng, [0.60, 0.42], radius, 0.08, (0.8, 1.3)), color, -0.4)
    return c.maps(relief=6.0, ao=0.3)


def foliage(rng):
    c = Canvas(0x4F8A50, 0.62)
    # Three layers of rounded leaves, each lighter and higher than the one below.
    for color, count, size, height in ((0x589653, 22, 0.260, -0.3), (0x66A55E, 15, 0.240, 0.2), (0x79B76C, 7, 0.215, 0.7)):
        for at in spread(rng, count):
            a, long = rng.uniform(0, TAU), size * rng.uniform(0.9, 1.15)
            c.shape(stroke(at, a, long, long * 0.62, 0.05, 0.62), color, height, 0.60)
    return c.maps(relief=5.0, ao=0.3)


def water(rng):
    c = Canvas(0xC3E8EC, 0.08)
    for i, at in enumerate(spread(rng, 5)):
        c.shape(blob(rng, at, rng.uniform(0.12, 0.18), 0.2, (1.6, 0.7)), 0xB5E1E7 if i % 2 else 0xCEEEF0, 0.3)
    for at in spread(rng, 10, 1.6):
        c.shape(wave(at, rng.uniform(0.16, 0.30), 0.020, 0.012, 1.5), 0xF2FEFD, 0.7)
    return c.maps(relief=9.0, round_off=9)


# The order is the layer order in src/materials.hpp.
MATERIALS = [
    oak, linen, plaster, terrazzo, glaze, metal, tile, shingles, brick,
    paving, asphalt, sand, turf, bark, foliage, terracotta, water,
]  # fmt: skip


def build(name):
    author = next(m for m in MATERIALS if m.__name__ == name)
    maps = author(np.random.default_rng(zlib.crc32(name.encode())))
    folder = OUTPUT / name
    folder.mkdir(parents=True, exist_ok=True)
    worst = 0
    for kind, data in maps.items():
        pixels = (np.clip(data, 0, 1) * 255 + 0.5).astype(np.uint8)
        Image.fromarray(pixels).save(folder / f"{kind}.png", optimize=True)
        maps[kind] = pixels
        # A cut shape would leave the strongest step in the map along a border.
        p = pixels.astype(float)
        for axis in (0, 1):
            steps = np.abs(p - np.roll(p, 1, axis)).mean((1 - axis, 2))
            worst = max(worst, steps[0] / max(steps[1:].max(), 0.5))
    return name, maps, worst


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    parser.add_argument("--only", nargs="+", choices=[m.__name__ for m in MATERIALS])
    parser.add_argument("--sheet", type=Path, help="write a contact sheet with every map repeated twice")
    options = parser.parse_args()
    names = options.only or [m.__name__ for m in MATERIALS]
    with ProcessPoolExecutor(max_workers=min(8, len(names))) as pool:
        results = list(pool.map(build, names))
    for name, _, worst in results:
        print(f"{name:11} border step / largest step inside: {worst:.2f}")
    if options.sheet:
        cell = 300
        sheet = Image.new("RGB", (cell * 6, cell * ((len(results) + 1) // 2)))
        for i, (_, maps, _) in enumerate(results):
            for j, kind in enumerate(("albedo", "normal", "orm")):
                twice = Image.fromarray(np.tile(maps[kind], (2, 2, 1))).resize((cell - 4, cell - 4), Image.LANCZOS)
                sheet.paste(twice, (cell * (j + 3 * (i % 2)), cell * (i // 2)))
        sheet.save(options.sheet)


if __name__ == "__main__":
    main()
