#!/usr/bin/env python3
"""Writes the download page for one release: website/ with the names, sizes and checksums of its two packages.

Usage: tools/make_website.py VERSION MAC_ZIP WINDOWS_ZIP OUTPUT_FOLDER [--repository OWNER/NAME]
"""
import argparse
import datetime
import hashlib
import html
import pathlib
import re
import shutil


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version")
    parser.add_argument("mac", type=pathlib.Path)
    parser.add_argument("windows", type=pathlib.Path)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--repository", default="TanmayDabhade/circuit")
    options = parser.parse_args()

    today = datetime.datetime.now(datetime.timezone.utc)
    values = {
        "VERSION": options.version,
        "DATE": f"{today.day} {today:%B %Y}",
        "REPOSITORY": options.repository,
    }
    for system, package in (("MAC", options.mac), ("WINDOWS", options.windows)):
        content = package.read_bytes()
        values[f"{system}_FILE"] = package.name
        values[f"{system}_URL"] = (
            f"https://github.com/{options.repository}/releases/download/v{options.version}/{package.name}")
        values[f"{system}_SIZE"] = f"{len(content) / 1e6:.0f} MB"
        values[f"{system}_SHA256"] = hashlib.sha256(content).hexdigest()

    source = pathlib.Path(__file__).resolve().parent.parent / "website"
    page = (source / "index.html").read_text(encoding="utf-8")
    # A name that is not in `values` ends the program.
    page = re.sub(r"\{\{(\w+)\}\}", lambda match: html.escape(values[match[1]]), page)
    shutil.copytree(source, options.output)  # Fails if it exists, so that nothing old is published.
    (options.output / "index.html").write_text(page, encoding="utf-8")


if __name__ == "__main__":
    main()
