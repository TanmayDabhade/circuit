# 0006 Generated terrain, not survey data

**Status:** proposed, December 2026. The project owner has not decided yet; T2 and A1 wait for it.

**Context.** Terrain can come from a height function, as in the old simulator, or from survey data of a real region. The
choice fixes what a fresh clone contains, what the package weighs and whether the airport of v0.0.6 can be a real one.

| | Generated | Survey data |
| --- | --- | --- |
| Source | Function in `docs/reference/WORLD_GENERATION.md` | An elevation grid, for example Copernicus DEM or a US survey |
| In the repository | 11 KB of maps and airfields | 26 MB for each square degree at 1 arc second, 16 bits, uncompressed |
| Licence | Our own | Depends on the source: public domain, or a notice in the program and package. Check again at download |
| Fresh clone | Has everything | Needs large files in Git, or a pinned download with a checksum as for libraries |
| Detail | Any, invented | About 30 m between points; runways need flattening by hand |
| Ground colour | From the same function | Needs imagery or land cover too: far larger, with licences of its own |
| Check of a port | 1,000 heights already in `data/world_heights.csv` | None needed, but gaps and errors in the data need repair |
| Looks like a place | No | Yes |

**Memory** does not depend on the choice. A tile of 65 x 65 vertices with a skirt has 4,485 vertices; at 32 bytes each that is
144 KB, so the 900 tiles the old simulator kept take 130 MB on the GPU, and as much again if the surface query keeps its own copy.

**Decision (proposed).** Port the height function. Keep the tile tree, drawing and surface query behind one interface that returns
height and ground kind at a position, so a reader of survey data can replace the function later without touching them.

**Reasons.** It needs no download, no licence work and no data repair, runs the same offline, and its port can be tested on
Linux against known heights now. The parts that are hard, matching picture and physics and loading in the background, are the same
either way.

**Consequences.**

- The landscape is fictional. The first airport is then one of the 22 fictional fields, and "one real airport" in the roadmap
  for v0.0.6 has to become "one complete airport". With survey data it could stay.
- The known defects of the old terrain are not copied: physics answers from the drawn triangles, not from the function.
- Heights may differ by up to 1 cm between platforms, because `sin` and rounding do.

**If the owner prefers a real place,** T2 becomes a data reader for one region of about one degree square, chosen together with its
airport, and this record is rewritten with the source, its licence text and its checksum.
