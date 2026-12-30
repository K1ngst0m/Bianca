"""Validate local HD/DS capture pairs and emit a machine-readable comparison."""

import argparse
import json
from pathlib import Path

from PIL import Image, ImageChops

from typography import digest


def verify(path):
    meta = json.loads(path.read_text())
    png = path.with_suffix(".png")
    if digest(png) != meta["image"]:
        raise ValueError(f"Capture changed: {png}")
    with Image.open(png) as image:
        if list(image.size) != meta["dimensions"] or meta["capture"] != "screen":
            raise ValueError(f"Invalid display capture: {png}")
        rgb = image.convert("RGB")
    log = path.with_suffix(".log").read_text(errors="replace")
    if f"[preferences] font-style {meta['style']}" not in log or "open-font masks" not in log:
        raise ValueError(f"Unverified font selection: {png}")
    return meta, rgb


def pair(path):
    hd, before = verify(path)
    ds, after = verify(path.with_name(path.name.replace("-hd", "-ds")))
    if hd["style"] != "hd" or ds["style"] != "ds":
        raise ValueError(f"Unexpected style pair: {path}")
    for key in ("player", "seed", "case", "frame", "language", "bank", "dimensions", "named"):
        if hd[key] != ds[key]:
            raise ValueError(f"Unmatched {key}: {path}")
    for key in ("words", "decisions", "font_size"):
        if hd.get(key) != ds.get(key):
            raise ValueError(f"Translation mismatch in {key}: {path}")
    diff = ImageChops.difference(before, after)
    # Count any changed channel. A luminance conversion can erase small differences.
    r, g, b = diff.split()
    histogram = ImageChops.lighter(ImageChops.lighter(r, g), b).histogram()
    return dict(
        language=hd["language"],
        case=hd["case"]["id"],
        font_size=hd.get("font_size", 100),
        frame=hd["frame"],
        dimensions=hd["dimensions"],
        named=hd["named"],
        pixels=sum(histogram[1:]),
        bounds=diff.getbbox(),
        hd=hd["image"],
        ds=ds["image"],
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--expected", type=int)
    args = parser.parse_args()
    files = sorted(args.directory.glob("*-hd*.json"))
    if not files or (args.expected is not None and len(files) != args.expected):
        parser.error(f"Found {len(files)} pairs")
    if len(files) != len(list(args.directory.glob("*-ds*.json"))):
        parser.error("Unpaired captures")
    rows = [pair(f) for f in files]
    print(
        json.dumps(
            {"pairs": len(rows), "changed": sum(bool(r["pixels"]) for r in rows), "rows": rows}, indent=2
        )
    )


if __name__ == "__main__":
    main()
