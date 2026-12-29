"""Python port of the Rust simulator's world generator (theater/map.rs and bases.rs at
https://github.com/TanmayDabhade/flightsim, commit 42b3ad2). It DERIVES heights; its output has never been compared with
the Rust program. The algorithm is explained in docs/reference/WORLD_GENERATION.md. Standard library only.

    python3 world_port.py check                 properties the Rust tests assert, on this port
    python3 world_port.py heights <out.csv>     reference heights at fixed points
"""
import csv, math, pathlib, sys

DATA = pathlib.Path(__file__).resolve().parents[2] / 'docs' / 'reference' / 'data'
SIZE = (1024.0, 896.0)                      # km
CENTRE = (0.0, -150.0)                      # latitude, longitude
STRAIT = (416.0, 336.0, 192.0, 160.0)       # x, y, width, height, km
KM_LON, KM_LAT = 111.31949, 110.57428
#        land   base   relief  ridged forest desert
CELLS = {'~': (-1.0, 0.0, 0.0, 0.0, 0.0, 0.0), '-': (-0.35, 0.0, 0.0, 0.0, 0.0, 0.0),
         '.': (0.2, 3.0, 6.0, 0.0, 0.0, 0.2), ',': (1.0, 25.0, 60.0, 0.0, 0.15, 0.0),
         'f': (1.0, 40.0, 110.0, 0.2, 1.0, 0.0), ':': (1.0, 50.0, 80.0, 0.1, 0.0, 1.0),
         'h': (1.0, 150.0, 450.0, 0.6, 0.45, 0.0), '^': (1.0, 600.0, 1800.0, 1.0, 0.1, 0.0)}


def lerp(a, b, t):
    return a + (b - a) * t


def smoothstep(e0, e1, x):
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


def hash32(i, j, seed):
    m = 0xFFFFFFFF
    h = ((i & m) * 0x9E3779B1 & m) ^ ((j & m) * 0x85EBCA77 & m) ^ (seed * 0xC2B2AE3D & m)
    h = (h ^ (h >> 15)) * 0x2C1B3C6D & m
    h = (h ^ (h >> 12)) * 0x297A2D39 & m
    return h ^ (h >> 15)


D = math.sqrt(0.5)
DIRS = [(1.0, 0.0), (D, D), (0.0, 1.0), (-D, D), (-1.0, 0.0), (-D, -D), (0.0, -1.0), (D, -D)]


def noise(x, y, seed):
    i, j = math.floor(x), math.floor(y)
    u, v = x - i, y - j

    def corner(di, dj):
        gx, gy = DIRS[hash32(i + di, j + dj, seed) >> 29]
        return gx * (u - di) + gy * (v - dj)

    fu, fv = (t * t * t * (t * (t * 6.0 - 15.0) + 10.0) for t in (u, v))
    return 1.4 * lerp(lerp(corner(0, 0), corner(1, 0), fu), lerp(corner(0, 1), corner(1, 1), fu), fv)


def fbm(x, y, octaves, seed):
    total = weight = 0.0
    amp = 1.0
    for k in range(octaves):
        total += noise(x, y, seed + k) * amp
        weight += amp
        amp *= 0.5
        x, y = 1.6 * x + 1.2 * y, 1.6 * y - 1.2 * x
    return total / weight


def ridges(x, y, octaves, seed):
    total = weight = 0.0
    amp = prev = 1.0
    for k in range(octaves):
        r = (1.0 - min(abs(noise(x, y, seed + k)), 1.0)) ** 2
        total += r * amp * prev
        weight += amp
        prev = r
        amp *= 0.5
        x, y = 1.6 * x + 1.2 * y, 1.6 * y - 1.2 * x
    return total / weight


class Grid:
    def __init__(self, name, columns, rows, size):
        lines = [l.rstrip() for l in (DATA / name).read_text().splitlines()]
        self.rows = [l for l in lines if l and not l.startswith('#')]
        assert len(self.rows) == rows and all(len(r) == columns for r in self.rows), name
        self.cw, self.ch = size[0] / columns, size[1] / rows

    def sample(self, x, y):
        def axis(p):
            i = math.floor(p)
            t = p - i - 0.5
            return i, (0.5 * (0.5 - t) ** 2, 0.75 - t * t, 0.5 * (0.5 + t) ** 2)
        (i, wx), (j, wy) = axis(x / self.cw), axis(y / self.ch)
        out = [0.0] * 6
        for dj, wj in enumerate(wy):
            row = self.rows[min(max(j + dj - 1, 0), len(self.rows) - 1)]
            for di, wi in enumerate(wx):
                cell = CELLS[row[min(max(i + di - 1, 0), len(row) - 1)]]
                for k in range(6):
                    out[k] += cell[k] * wi * wj
        return out


def airfields():
    with open(DATA / 'airfields.csv') as f:
        return [{k: v if k in ('ident', 'name') else float(v) for k, v in row.items()} for row in csv.DictReader(f)]


class World:
    def __init__(self, fields):
        self.world = Grid('world.txt', 128, 56, SIZE)
        self.strait = Grid('strait.txt', 96, 40, STRAIT[2:])
        self.sites = [(f['x_km'], f['y_km'], f['elevation_m'], math.sin(math.radians(f['heading_deg'])),
                       -math.cos(math.radians(f['heading_deg']))) for f in fields]

    def cell(self, x, y):
        wx, wy = fbm(x / 17.0, y / 17.0, 5, 11), fbm(x / 17.0, y / 17.0, 5, 23)
        sx, sy = x - STRAIT[0], y - STRAIT[1]
        t = smoothstep(0.0, 10.0, min(sx, sy, STRAIT[2] - sx, STRAIT[3] - sy))
        c = [0.0] * 6
        if t < 1.0:
            c = [a + b * (1.0 - t) for a, b in zip(c, self.world.sample(x + wx * 9.0, y + wy * 9.0))]
        if t > 0.0:
            c = [a + b * t for a, b in zip(c, self.strait.sample(sx + wx * 2.5, sy + wy * 2.5))]
        out = max(-x, -y, x - SIZE[0], y - SIZE[1])
        c[0] = lerp(c[0], -1.0, smoothstep(-14.0, 4.0, out + wx * 14.0))
        return c

    def ground(self, x, y):
        """(height in metres, is water) at x km east and y km south of the north-west corner."""
        land, base, relief, ridged, _, _ = self.cell(x, y)
        level, elev, ceiling = 0.0, 0.0, math.inf
        for sx, sy, se, dx, dy in self.sites:
            ex, ey = x - sx, y - sy
            if abs(ex) > 40.0 or abs(ey) > 40.0:
                continue
            w = 1.0 - smoothstep(2.5, 5.0, math.hypot(ex, ey))
            if w > level:
                level, elev = w, se
            along, across = abs(ex * dx + ey * dy), abs(ex * dy - ey * dx)
            ceiling = min(ceiling, se + max(along - 2.0, 0.0) * 25.0 + max(along - 18.0, 0.0) * 150.0
                          + max(across - 1.5, 0.0) * 260.0)
        land = lerp(land, max(land, 0.8), level)
        if land <= 0.0:
            return 0.0, True
        up = 0.0
        if relief > 0.0:
            roll = 0.5 + 0.5 * fbm(x / 9.0, y / 9.0, 6, 41)
            ridge = ridges(x / 12.0, y / 12.0, 6, 67) if ridged > 0.0 else 0.0
            up = base + relief * lerp(roll, ridge, min(ridged, 1.0))
        natural = min(land * 40.0, 2.5) + smoothstep(0.0, 0.7, land) * up
        return lerp(min(natural, ceiling), elev, level), False


def check():
    plain, fields = World([]), airfields()
    assert len(fields) == 22
    assert plain.ground(512, 200)[1] and not plain.ground(250, 440)[1]
    assert all(plain.ground(*p)[1] for p in [(-200, 400), (1300, 400), (500, -300), (500, 1200)])
    peak = max(plain.ground(60 + 2 * i, 380 + 2 * j)[0] for i in range(40) for j in range(40))
    assert 1200 < peak < 2600, peak
    world = World(fields)
    for f in fields:
        a = math.radians(f['heading_deg'])

        def at(s, t):
            return world.ground(f['x_km'] + (math.sin(a) * s + math.cos(a) * t) / 1000,
                                f['y_km'] - (math.cos(a) * s - math.sin(a) * t) / 1000)
        for s in (-1500, 0, 1500):
            for t in (-450, 0, 450):
                h, water = at(s, t)
                assert not water and abs(h - f['elevation_m']) < 0.01, f['ident']
        for way in (-1, 1):
            for k in range(4, 32):
                d = k * 500.0
                assert f['elevation_m'] + d * 0.0524 - at(way * (f['length_m'] / 2 + d), 0)[0] > 40, f['ident']
    print(f'ok: highest western ground {peak:.0f} m; 22 airfields level with clear approaches')


def heights(path):
    world = World(airfields())
    with open(path, 'w', newline='') as f:
        out = csv.writer(f, lineterminator='\n')
        out.writerow(['x_km', 'y_km', 'height_m', 'water'])
        for k in range(1000):       # a low-discrepancy sequence: even cover, nothing random
            x = round((0.5 + k * 0.7548776662466927) % 1.0 * SIZE[0], 3)
            y = round((0.5 + k * 0.5698402909980532) % 1.0 * SIZE[1], 3)
            h, water = world.ground(x, y)
            out.writerow([x, y, f'{h:.4f}', int(water)])


if __name__ == '__main__':
    if sys.argv[1:] == ['check']:
        check()
    elif len(sys.argv) == 3 and sys.argv[1] == 'heights':
        heights(sys.argv[2])
    else:
        sys.exit(__doc__)
