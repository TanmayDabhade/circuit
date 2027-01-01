# World generation in the old simulator

**Transcribed** from `theater/map.rs`, `theater/mesh.rs`, `theater/mod.rs`, `theater/key.rs` and `bases.rs`. `tools/reference/world_port.py` is a
runnable version; `data/world_heights.csv` has 1,000 **derived** heights to test another port against.

The ground is a pure function of position: two small text maps give the kind of country, seeded noise adds coast and hills.
The same point gives the same ground on every machine, so nothing is downloaded or sent.

## Coordinates

Map coordinates are kilometres, x east and **y south**, from the north-west corner. The world is 1,024 by 896 km, centred at 0° N, 150° W.

```
latitude  = 0    + (448 - y) / 110.57428
longitude = -150 + (x - 512) / 111.31949
```

## Maps

`data/world.txt`: 128 x 56 characters, a cell is 8 x 16 km. `data/strait.txt`: 96 x 40, a cell is 2 x 4 km, covering 192 x 160 km from
(416, 336). Lines starting with `#` are comments. `land` runs from -1 (deep sea) through 0 (waterline) to 1 (inland).

| Char | | land | base m | relief m | ridged | forest | desert |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `~` | deep sea | -1 | 0 | 0 | 0 | 0 | 0 |
| `-` | shallows | -0.35 | 0 | 0 | 0 | 0 | 0 |
| `.` | beach | 0.2 | 3 | 6 | 0 | 0 | 0.2 |
| `,` | plain | 1 | 25 | 60 | 0 | 0.15 | 0 |
| `f` | forest | 1 | 40 | 110 | 0.2 | 1 | 0 |
| `:` | desert | 1 | 50 | 80 | 0.1 | 0 | 1 |
| `h` | hills | 1 | 150 | 450 | 0.6 | 0.45 | 0 |
| `^` | mountains | 1 | 600 | 1800 | 1 | 0.1 | 0 |

**Sampling** is a quadratic B-spline over 3 x 3 cells. With `t` the offset from the cell's middle (-0.5 to 0.5), the weights are
`(0.5 - t)²/2`, `0.75 - t²`, `(0.5 + t)²/2`; indices clamp at the edges.

## Noise

```
hash(i, j, seed):  all arithmetic modulo 2^32
    h = i * 0x9E3779B1  xor  j * 0x85EBCA77  xor  seed * 0xC2B2AE3D
    h = (h xor h >> 15) * 0x2C1B3C6D
    h = (h xor h >> 12) * 0x297A2D39
    return h xor h >> 15
```

- `noise(x, y, seed)`: gradient noise. The gradient is one of 8 unit directions, 45° apart from (1, 0), chosen by the top 3 bits of
  the hash. Fade `6t⁵ - 15t⁴ + 10t³`; result times 1.4.
- `fbm(x, y, n, seed)`: sum of `noise(seed + k) * 0.5^k` divided by the sum of weights. After each octave
  `(x, y) = (1.6x + 1.2y, 1.6y - 1.2x)`, which doubles the frequency and turns the grid.
- `ridges(x, y, n, seed)`: as fbm, but each octave adds `r * 0.5^k * previous r` with `r = (1 - min(|noise|, 1))²`, first previous 1.

## Height at (x, y)

1. Warp: `wx = fbm(x/17, y/17, 5, 11)`, `wy = fbm(x/17, y/17, 5, 23)`.
2. `t = smoothstep(0, 10, distance inside the strait map's edge)`. Cell = `(1 - t) * world(x + 9 wx, y + 9 wy) + t * strait(x + 2.5 wx, y + 2.5 wy)`.
3. Past the map's edge everything sinks: `land = lerp(land, -1, smoothstep(-14, 4, outside + 14 wx))`.
4. For every airfield within 40 km on both axes, with `along` and `across` in km relative to the runway:
   - `level = 1 - smoothstep(2.5, 5, distance)`; the strongest wins and supplies the elevation
   - `ceiling = elevation + 25 max(along - 2, 0) + 150 max(along - 18, 0) + 260 max(across - 1.5, 0)`; the lowest wins
5. `land = lerp(land, max(land, 0.8), level)`. If `land <= 0` it is water at height 0.
6. `roll = 0.5 + 0.5 fbm(x/9, y/9, 6, 41)`, `ridge = ridges(x/12, y/12, 6, 67)`, `up = base + relief * lerp(roll, ridge, ridged)`.
7. `natural = min(40 land, 2.5) + smoothstep(0, 0.7, land) * up`; `height = lerp(min(natural, ceiling), elevation, level)`.

The ceiling keeps terrain under a 3° approach: 25 m/km against the glide path's 52 m/km.

## Airfields

22 fictional fields in `data/airfields.csv`: 8 blue (B), 9 red (R), 5 neutral (N). `heading_deg` belongs to the first runway designator;
`apron_side` is 1 for right of the runway along that heading, -1 for left. Layout in metres from the runway centreline:

| Item | Position |
| --- | --- |
| Runway | 45 wide if longer than 2,000, else 30 |
| Parallel taxiway, 23 wide | 180, with links at both ends (30 from the end) and at each third |
| Apron | 185 to 330 |
| Stands, 45 apart | 280, centred on the field |
| Buildings | from 355: tower 12 x 12 x 28 high beside the row; hangars 60 x 50 x 14, one per four stands, 80 apart |

Pavement was drawn 0.20, 0.25 and 0.30 m above the ground (apron, taxiway, runway) to avoid flicker.
Circuit cuts the rectangles so that they do not overlap, and adds holding positions 90 m from the centreline (`world/airport_layout`).

### Airbase expansion

These are fictional design dimensions. The primary runway remains on the map reference line. At 12 fields
with lengths of at least 2,400 m a second runway of equal length lies 380 m away opposite the apron.
The runway numbers carry reciprocal L and R suffixes. Two 23 m links connect the ends, with holding
bars and illuminated signs. Both surfaces support wheel contact and landing scoring. The tower route,
approach lights, glide guidance and military arresting cables stay with the primary runway.

Taxiway A has green inset lights at intervals of at most 30 m. Both runways have edge, end and threshold
lighting, and centreline lights where applicable. The apron runs from 191.5 to 330 m across and extends
72 m beyond the stand allocation at both ends. Each extension has a marked maintenance bay, a mast
and a striped separation zone. Workshops, offices and sheds face the apron across concrete forecourts.
A perimeter fence leaves openings for approach lighting and service access. The parked tugs, fuel trucks,
rescue trucks and buildings are static scenery without collision or servicing behaviour.

## Tiles

- Quadtree in latitude and longitude: level z has 2^(z+1) columns and 2^z rows, row 0 at the north edge, tiles 180/2^z degrees square.
- 65 x 65 vertices per tile, relative to the tile's centre in ECEF. Level 14 is the finest: 1.22 km wide, a vertex every 19 m.
  Tiles of open sea stop at level 9.
- Split when the camera is closer than 1.5 tile widths; merge again at 1.5 x 1.15, so a circling aircraft does not make them flip.
- Normals from central differences with one extra row around the tile, so neighbours match.
- A skirt hangs from each edge by 2% of the tile's size, limited to 8 m to 50 km, to hide cracks.
- A parent stays visible until all four children are ready. At most 16 tiles build at once, 3 are added per frame, 900 are kept.
- The choice depends on the camera's position, never its direction.
- Detail texture coordinates repeat every 4,096 m, so they stay small in 32-bit floats and continue across tiles.

## Colour

Grass, trees, sand, rock and snow blend by the cell's forest and desert, slope and height. Rock appears from slope 0.10 to 0.28; snow above
`1000 + 1.3 y` m, so lower in the north, but not on slopes over 0.5. See `colour` in `theater/map.rs`.

## Added in Circuit

Not from the old simulator. All sizes are **estimated**.

- Hills of up to 80 m, about 2.5 km apart, in `TerrainFunction::at`. They fade out near airports and behind the shore, and stay under the
  ceiling of the approaches. Wheels and picture both have them.
- Country roads on every eighth line between blocks of fields from north to south (4.1 km) and every fourth from west to east (2.0 km).
  `shaders/terrain.mat` draws them.
- `world/scenery` puts a tree every 16 m into woods, hedges between fields, farms beside about a quarter of the blocks, and villages at
  three of four crossings. It computes the noise of `shaders/terrain.mat` again in C++, so a change in one needs the same in the other.

## Lessons for Circuit's terrain

- **Physics and picture disagreed.** Physics asked the function, the picture interpolated a 19 m mesh, so wheels floated or sank on rough
  ground. Circuit requires agreement within 5 cm: answer both from the same triangles.
- `sin`, `cos` and rounding differ between C libraries. Compare heights across platforms with a tolerance of 1 cm, not by hash.
- 64-bit positions, 32-bit offsets from a nearby origin. A 32-bit ECEF coordinate has steps of 0.5 m; an offset of 5 km, about 0.5 mm.
- An earlier version used real imagery and elevation. Licences then: NAIP, ETOPO and OurAirports public domain; NASA Blue Marble asks for
  credit; Copernicus DEM requires a notice; OpenStreetMap data is under ODbL.
