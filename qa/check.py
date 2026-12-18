"""Check replay edges or compare real captures. Exit 0 match, 1 drift, 2 bad data."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import zipfile


def inputs(path, frames):
    if frames <= 0:
        raise ValueError("expected positive frame count")
    held = set()
    rows = []
    for index, line in enumerate(path.read_text(encoding="ascii").splitlines(), 1):
        fields = line.split()
        if len(fields) != 3 or not fields[0].isdigit():
            raise ValueError(f"line {index}: expected frame action edge")
        frame, action, edge = int(fields[0]), fields[1], fields[2]
        if frame >= frames or (rows and frame < rows[-1][0]):
            raise ValueError(f"line {index}: frame out of order or range")
        if action not in ("up", "down", "left", "right", "confirm", "cancel", "start",
                          "select", "square", "triangle", "l1", "r1", "l2", "r2"):
            raise ValueError(f"line {index}: unknown action {action}")
        if edge != ("up" if action in held else "down"):
            raise ValueError(f"line {index}: unexpected {action} {edge}")
        held.symmetric_difference_update([action])
        rows.append((frame, action, edge))
    if held:
        raise ValueError(f"buttons still held: {sorted(held)}")
    return rows


def difference(left, right):
    from PIL import Image, ImageChops
    with Image.open(left) as a, Image.open(right) as b:
        if a.size != b.size:
            return {"sizes": [a.size, b.size]}
        delta = ImageChops.difference(a.convert("RGB"), b.convert("RGB"))
        if not delta.getbbox():
            return {}
        r, g, b = delta.split()
        peak = ImageChops.lighter(ImageChops.lighter(r, g), b)
        return {"bbox_xyxy": peak.getbbox(), "peak": peak.getextrema()[1],
                "pixels": sum(peak.histogram()[1:])}


def snapshot(path):
    # Local PCSX2 2.9.219. Reject other state layouts.
    with zipfile.ZipFile(path) as z:
        version = z.read("PCSX2 Savestate Version.id")
        if struct.unpack_from("<I", version)[0] != 0x9a5d0000:
            raise ValueError("unknown PCSX2 state version")
        data = z.read("PCSX2 Internal Structures.dat")
        tag = b"InputRecording".ljust(32, b"\0")
        if data.count(tag) != 1:
            raise ValueError("missing or ambiguous InputRecording counter")
        return {"counter": struct.unpack_from("<I", data, data.index(tag) + 32)[0],
                "ee_sha256": hashlib.sha256(z.read("eeMemory.bin")).hexdigest(),
                "png_sha256": hashlib.sha256(z.read("Screenshot.png")).hexdigest()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(required=True, dest="cmd")
    lint = sub.add_parser("lint")
    lint.add_argument("path", type=Path)
    lint.add_argument("frames", type=int)
    diff = sub.add_parser("diff")
    diff.add_argument("left", type=Path)
    diff.add_argument("right", type=Path)
    state = sub.add_parser("state")
    state.add_argument("path", type=Path)
    args = parser.parse_args()
    if args.cmd == "lint":
        result = {"edges": inputs(args.path, args.frames), "frames": args.frames}
    elif args.cmd == "state":
        result = snapshot(args.path)
    else:
        result = difference(args.left, args.right)
        if result:
            print(json.dumps(result))
            return 1
        result = {"equal_rgb": True}
    print(json.dumps(result))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, struct.error, zipfile.BadZipFile) as exc:
        print(exc, file=sys.stderr)
        sys.exit(2)
