"""Compare independent per-tick JSONL observations and terminal save evidence."""
import argparse
import json
import re
from itertools import zip_longest
from pathlib import Path


def compare(expected, observed, first, last):
    """Require complete, contiguous recordings. Report the first faulty tick."""
    if not 0 < first <= last:
        raise ValueError("invalid tick range")
    for tick, ref, got in zip_longest(range(first, last + 1), expected, observed):
        if tick is None or ref is None or got is None:
            raise ValueError(f"incomplete or extra recording at {tick or last + 1}")
        for row in (ref, got):
            if row.get("frame") != tick:
                raise ValueError(f"out-of-order frame at {tick}")
        for key in sorted(ref.keys() | got.keys()):
            if key not in ref or key not in got or ref[key] != got[key]:
                raise ValueError(f"frame {tick} differs in {key}")


def verify(reference, candidate, results):
    meta = json.loads((reference / "proof.json").read_text())
    stats = json.loads(results.read_text())
    with (reference / "expected.jsonl").open() as ref, candidate.open() as got:
        compare(map(json.loads, ref), map(json.loads, got), meta["first"], meta["last"])
    for key in ("ee", "card"):
        digest = meta[key]
        if (key != "card" or digest is not None) and not re.fullmatch("[0-9a-f]{64}", digest):
            raise ValueError(f"missing reference {key} digest")
        if stats[key] != digest:
            raise ValueError(f"endpoint differs in {key}")
    return meta["last"] - meta["first"] + 1


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="frozen proof.json and expected.jsonl directory")
    parser.add_argument("trace", type=Path)
    parser.add_argument("stats", type=Path, help="candidate JSON containing ee and card digests")
    args = parser.parse_args()
    try:
        count = verify(args.reference, args.trace, args.stats)
    except (ValueError, KeyError, OSError) as error:
        parser.error(str(error))
    print(f"Matched {count} ticks, EE memory and card")
