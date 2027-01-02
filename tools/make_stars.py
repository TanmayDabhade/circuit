#!/usr/bin/env python3
"""Writes assets/sky/stars.txt from stars.6.json of d3-celestial, Copyright 2015 Olaf Frohn, BSD 3-Clause:
https://github.com/ofrohn/d3-celestial/blob/master/data/stars.6.json

    python3 tools/make_stars.py stars.6.json > assets/sky/stars.txt
"""
import json
import sys

FAINTEST = 5.2  # Below this one sees them only far from any lamp.
UNKNOWN_COLOUR = 0.6  # Like the sun's.

print("# Stars up to magnitude 5.2, brightest first: right ascension and declination in degrees (J2000), magnitude,")
print("# colour (B-V). Made by tools/make_stars.py.")
stars = []
with open(sys.argv[1], encoding="utf-8") as file:
    for star in json.load(file)["features"]:
        magnitude = star["properties"]["mag"]
        if magnitude <= FAINTEST:
            ascension, declination = star["geometry"]["coordinates"]
            stars.append((magnitude, ascension % 360, declination, float(star["properties"]["bv"] or UNKNOWN_COLOUR)))
for magnitude, ascension, declination, colour in sorted(stars):
    print(f"{ascension:.3f} {declination:.3f} {magnitude:.2f} {colour:.2f}")
