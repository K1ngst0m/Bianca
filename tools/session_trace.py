"""Decode a BCT Japanese observation for the independent session check."""
import argparse
import json
import struct
from pathlib import Path


def decode(stream):
    def read(n):
        b = stream.read(n)
        if len(b) != n:
            raise ValueError("truncated trace")
        return b

    def unpack(fmt):
        record = struct.Struct("<" + fmt)
        return record.unpack(read(record.size))

    def string():
        return read(unpack("H")[0])

    def label():
        return string().decode("cp932", "replace").strip(" \u3000")

    version = read(4)
    if version not in (b"BCT1", b"BCT2"):
        raise ValueError("unexpected trace version")
    while stream.peek(1):
        frame, pad, scene, owner, mask = unpack("QHBBI")
        key, loading = string().decode("ascii", "replace"), string().decode("ascii", "replace")
        valid, x, y, z, dx, dz = unpack("B5f")
        message, length, printed = unpack("hhf")
        raw = string().hex()
        stack = list(unpack(f"{unpack('B')[0]}H"))
        panels = []
        for _ in range(unpack("B")[0]):
            window, cursor, cols, px, py, dim = unpack("HhHHHB")
            title = label()
            rows = [label() for _ in range(unpack("B")[0])]
            panels.append(dict(window=window, cursor=cursor, x=px, y=py, dim=bool(dim),
                               title=title, rows=rows, cols=cols))
        focus, = unpack("h")
        extra = {}
        if version == b"BCT2":
            actors = []
            for i in range(unpack("H")[0]):
                shown, *pose, model, flags, slot = unpack("B5fIII")
                if shown:
                    actors.append(dict(index=i, xyz=pose[:3], facing_xz=pose[3:], model=model,
                                       flags=flags, slot=slot))
            items = list(unpack("12H"))
            bag = [list(unpack("HH")) for _ in range(unpack("H")[0])]
            enemies = [list(unpack("III")) + [string().hex()] for _ in range(unpack("B")[0])]
            extra.update(actors=actors, items=items, bag=bag, enemies=enemies)
        yield dict(**extra, frame=frame, pad=pad, map=key, load_map=loading, field_mask=mask,
                   scene=("unknown", "local", "world", "battle")[scene], owner=owner,
                   xyz=[x, y, z] if valid else None, facing_xz=[dx, dz] if valid else None,
                   message=message, raw=raw, length=length, printed=int(printed), stack=stack,
                   panels=panels, focus=[] if focus < 0 else [focus])


def buttons(ticks, output):
    """One contiguous digital run. The initial sample has already latched."""
    it = iter(ticks)
    prev = next(it, None)
    if prev is None:
        raise ValueError("empty trace")
    for tick in it:
        if tick["frame"] != prev["frame"] + 1:
            raise ValueError("split at gaps and restores before driving")
        output.write(struct.pack("<QHH", prev["frame"], prev["pad"], tick["pad"]))
        prev = tick
    output.write(struct.pack("<QHH", prev["frame"], prev["pad"], 0))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    parser.add_argument("--buttons", type=Path, help="write the first pad's digital schedule for session_driver")
    args = parser.parse_args()
    with args.path.open("rb") as src:
        if args.buttons:
            with args.buttons.open("xb") as output:
                try:
                    buttons(decode(src), output)
                except Exception:
                    args.buttons.unlink()
                    raise
        else:
            for tick in decode(src):
                print(json.dumps(tick, separators=(",", ":")))
