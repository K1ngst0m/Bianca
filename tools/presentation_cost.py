"""Summarize a paced or uncapped player run and a separate GPU pass trace."""
import argparse
import csv
import json
import math
from pathlib import Path
from statistics import mean

from frame_cost import summary

INTERVAL = 1001 / 60


def work_budget(latch, gpu):
    """Check one uncapped route. Queue work overlaps CPU work. Never sum the two."""
    if gpu is None:
        return None
    return (latch["hz"] >= 60000 / 1001 and
            max(latch["wall_ms"]["p99"], latch["thread_ms"]["p99"], gpu["summed_ms"]["p99"]) <= INTERVAL)


def timings(values):
    if len(values) < 100 or min(values) < 0 or not all(map(math.isfinite, values)):
        raise ValueError("Need at least 100 valid intervals")
    values = sorted(values)
    return {f"p{q}": values[math.ceil(len(values) * q / 100) - 1] for q in (50, 95, 99)}


def presents(path, warmup):
    with path.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if warmup < 0 or not rows or any(int(row["status"]) != 1 for row in rows):
        raise ValueError("Incomplete surface presentation")
    end = [int(r["end_ns"]) for r in rows]
    begin = [int(r["begin_ns"]) for r in rows]
    if any(a > b or a < 0 for a, b in zip(begin, end)) or any(
            a >= b for a, b in zip(end, end[1:])):
        raise ValueError("Invalid submission interval")
    gaps = [(b-a) / 1e6 for a, b in zip(end[warmup:], end[warmup+1:])]
    # A frame delivered 0.1 ms late is not a full lost refresh. Keep both counts.
    return dict(first_ms=end[0] / 1e6, count=len(rows), gaps_ms=timings(gaps),
                api_ms=timings([(b-a) / 1e6 for a, b in zip(begin[warmup:], end[warmup:])]),
                hz=1000 / mean(gaps), low_hz=1000 / mean(sorted(gaps)[-math.ceil(len(gaps)/100):]),
                over=sum(v > INTERVAL for v in gaps),
                missed=sum(max(0, int(v/INTERVAL + 0.5) - 1) for v in gaps))


def gpu_passes(path, period_ns):
    # The frame counter can advance while the GPU queue drains. Sum command
    # durations up to each present in submission order. Exclude the first,
    # possibly partial group and any unfinished trailing commands.
    if period_ns <= 0 or not math.isfinite(period_ns):
        raise ValueError("Missing GPU timestamp period")
    totals, groups, dimensions = [], {}, set()
    current = {}
    with path.open() as f:
        for row in f:
            _, _, op, ticks, x, y, *_ = row.split()
            duration = int(ticks) * period_ns / 1e6
            if duration < 0:
                raise ValueError("Invalid timestamp")
            current[op] = current.get(op, 0) + duration
            if op == "present":
                dimensions.add((int(x), int(y)))
                if totals:
                    for name, cost in current.items():
                        groups[name] = groups.get(name, 0) + cost
                totals.append(sum(current.values()))
                current = {}
    if len(dimensions) != 1 or min(next(iter(dimensions))) <= 0:
        raise ValueError("Missing or changing output size")
    return dict(output=dimensions.pop(), presents=len(totals)-1, summed_ms=timings(totals[1:]),
                mean_pass_ms={name: total/(len(totals)-1) for name, total in groups.items()})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("latches", type=Path)
    parser.add_argument("presents", type=Path)
    parser.add_argument("--warmup", type=int, default=60)
    parser.add_argument("--gpu", type=Path, help="Separate PS2_GPU_PROFILE file")
    parser.add_argument("--period", type=float, help="Nanoseconds per device tick")
    parser.add_argument("--uncapped", action="store_true", help="check work budget only on an unpaced run")
    args = parser.parse_args()
    report = dict(latch=summary(args.latches, args.warmup),
                  presentation=presents(args.presents, args.warmup))
    if args.gpu:
        if args.period is None:
            parser.error("--gpu requires --period")
        report["gpu"] = gpu_passes(args.gpu, args.period)
    if args.uncapped:
        report["within_work_budget"] = work_budget(report["latch"], report.get("gpu"))
    print(json.dumps(report, indent=2))
