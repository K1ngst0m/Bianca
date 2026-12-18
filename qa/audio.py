"""Check changes from PS2_TRACK=818bd0,28. No data is written to the game."""
import argparse
import json
import re
import sys
from pathlib import Path


def events(paths):
    previous = -1
    for path in paths:
        with path.open(errors="replace") as stream:
            for line in stream:
                match = re.match(r"\[track\] frame (\d+) 00818(BD0|BF4) ([0-9A-F]{8})", line, re.I)
                if match:
                    frame, field, value = match.groups()
                    if int(frame) < previous:
                        raise ValueError("out of order logs")
                    previous = int(frame)
                    yield previous, field.upper(), int(value, 16)


def check(paths, item):
    # A loaded state may report an initial idle value. Only accept transitions
    # after the requested track was observed in this trace.
    track = 0x21 if item else 0x14
    sequence = [("BD0", track), ("BD0", 0xffffffff), ("BF4", 0)]
    observed = []
    for frame, field, value in events(paths):
        if (field, value) == sequence[len(observed)]:
            observed.append(frame)
            if len(sequence) == len(observed):
                break
    print(json.dumps({"track": track, "play_stop_idle": observed,
                      "complete": len(sequence) == len(observed)}))
    return 0 if len(sequence) == len(observed) else 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--item", action="store_true")
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    sys.exit(check(args.logs, args.item))
