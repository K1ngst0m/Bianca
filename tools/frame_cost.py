"""Summarize matched Linux latch traces. These are not GPU presentation times."""
import argparse
import csv
import json
import math
from pathlib import Path
from statistics import mean, median


def summary(path, warmup, last=None):
    with path.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if warmup < 0 or len(rows) < warmup + 100:
        raise ValueError("Need at least 100 warm samples")
    ticks = [int(row["tick"]) for row in rows]
    if ticks != list(range(ticks[0], ticks[0] + len(rows))):
        raise ValueError("Noncontiguous latch stream")
    if last is not None:
        if not ticks[warmup+99] <= last <= ticks[-1]:
            raise ValueError("End tick is outside the measured range")
        rows = rows[:last - ticks[0]+1]
        ticks = ticks[:len(rows)]
    rows = rows[warmup:]
    wall = sorted(int(r["wall_ns"]) for r in rows)
    cpu = sorted(int(r["thread_ns"]) for r in rows)
    counts = [int(r["new_calls"]) for r in rows]
    calls = sum(counts)
    if wall[0] <= 0 or cpu[0] < 0 or min(counts) < 0:
        raise ValueError("Invalid timer or allocation count")
    def times(samples):
        return {f"p{q}": samples[math.ceil(len(samples) * q / 100) - 1] / 1e6 for q in (50, 95, 99)}
    return dict(first=ticks[warmup], last=ticks[-1], count=len(wall),
                hz=1e9 / mean(wall), low_hz=1e9 / mean(wall[-math.ceil(.01 * len(wall)):]),
                wall_ms=times(wall), thread_ms=times(cpu), calls=calls,
                misses=sum(t * 60000 > 1e9 * 1001 for t in wall))


def compare(old, new):
    if not old or len(old) != len(new):
        raise ValueError("Need paired runs")
    if len({(r["first"], r["last"]) for r in old + new}) != 1:
        raise ValueError("Mismatched intervals")
    def aggregate(rows):
        speed = [r["hz"] for r in rows]
        tail = [r["wall_ms"]["p99"] for r in rows]
        return dict(hz=median(speed), range_hz=[min(speed), max(speed)],
                    p99=median(tail), range_p99=[min(tail), max(tail)],
                    calls=median(r["calls"] for r in rows))
    a, b = aggregate(old), aggregate(new)
    # A single smoke run can report deltas but cannot certify the warm-pair budget.
    within = None if len(old) < 5 else (b["hz"] >= a["hz"] * .95 and b["p99"] <= a["p99"] * 1.05)
    return dict(pairs=len(old), baseline=a, candidate=b,
                within_overhead_budget=within,
                throughput_loss=1 - b["hz"] / a["hz"], tail_increase=b["p99"] / a["p99"] - 1,
                old=old, new=new)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--old", type=Path, nargs="+", required=True)
    parser.add_argument("--new", type=Path, nargs="+", required=True)
    parser.add_argument("--warmup", type=int, default=20)
    parser.add_argument("--last", type=int, help="Last included tick, e.g. before a checkpoint flush")
    args = parser.parse_args()
    print(json.dumps(compare(*([summary(p, args.warmup, args.last) for p in group]
                               for group in (args.old, args.new))), indent=2))
