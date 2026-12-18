"""Recover and verify short, linked PC segments. Never write into a parent run."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from contextlib import contextmanager, nullcontext

from PIL import Image
from check import inputs, difference

BASE = Path(__file__).resolve().parents[1]
ROOT = BASE / ".local/test/pc"
JP = ROOT / "jp-d878416f"
DISC = BASE / ".local/invest/jp/disc.iso"
RUNNER = BASE / ".local/run/jp/build/ps2run"
BOOST = ROOT.parent / "boost"
RATES = ("DQ5_EXP_MULTIPLIER", "DQ5_GOLD_MULTIPLIER", "DQ5_GAME_SPEED")
SOURCE = "d878416ff6f135de5ea98ef08f2b28e94f5705c75b86d2e1f360a2c86d1864a1"
BUTTONS = {"circle": "confirm", "cross": "cancel"}


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def card(folder):
    path = folder / "card.ps2"
    return digest(path) if path.exists() else None


def folder(name):
    path = JP / name
    if not re.fullmatch("[A-Za-z0-9_-]+", name) or path.is_symlink():
        raise ValueError("invalid segment name")
    return path


@contextmanager
def restore(path):
    raw = path / "end.state"
    if raw.exists():
        yield raw
        return
    patch, = path.glob("*.delta.zst")
    key = folder(patch.name.removesuffix(".delta.zst")) / "end.state"
    with tempfile.TemporaryDirectory(dir=JP) as tmp:
        out = Path(tmp) / "end.state"
        subprocess.run(["zstd", "-qd", "--patch-from=" + str(key), patch, "-o", out],
                       check=True)
        yield out


def load(name):
    path = folder(name)
    meta = json.loads((path / "proof.json").read_text())
    with restore(path) as state:
        actual = digest(state)
    if (meta["source"] != SOURCE or meta["id"] != name or
            meta["state"] != actual or meta["card"] != card(path)):
        raise ValueError(f"{name}: source, card or state changed")
    return meta


def capture_config(rates):
    if rates is None:
        return RUNNER, JP / "work"
    if set(rates) != set(RATES) or any(type(v) is not int or not 1 <= v <= 8 for v in rates.values()):
        raise ValueError("expected EXP, Gold and Game Speed from 1 to 8")
    return BOOST / "boost-run", BOOST / "work"


def record(name, previous, rates=None):
    path = folder(name)
    prior = load(previous) if previous else None
    log = (path / "log").read_text(errors="replace")
    cmd = log.splitlines()[0]
    program, _ = capture_config(rates)
    if program.name == "boost-run" and not cmd.startswith("[run] started with: boost-run "):
        raise ValueError("missing boost runner")
    if rates is None and cmd.startswith("[run] started with: boost-run "):
        raise ValueError("missing boost settings")
    stops = re.findall(r"^\[ee\] stopped after (\d+) frames, (\d+) cycles: (.+)$", log, re.M)
    start = prior["end"] if prior else 0
    end = int(re.search(r"--save-state (\d+):end.state", cmd)[1])
    if end <= start or len(stops) != 1 or int(stops[0][0]) != end + 1 or stops[0][2] != "frame limit reached":
        raise ValueError(f"{name}: did not reach expected stop")
    loaded = re.findall(r"^\[state\] loaded frame (\d+)", log, re.M)
    if loaded != ([str(start)] if prior else []) or "--rtc 1000000000" not in cmd:
        raise ValueError(f"{name}: unexpected origin or clock")
    edges = []
    for n, key, duration in re.findall(r"--press (\d+):(\w+):(\d+)", cmd):
        first = int(n) - start - 1
        key = BUTTONS.get(key, key)
        edges.extend([(first, key, "down"), (first + int(duration), key, "up")])
    if len(edges) != cmd.count("--press ") * 2:
        raise ValueError("unsupported press")
    edges.sort(key=lambda edge: edge[0])
    replay = path / "input.txt"
    text = "".join(f"{n} {key} {edge}\n" for n, key, edge in edges)
    if replay.exists() and replay.read_text() != text:
        raise ValueError("existing replay disagrees with log")
    replay.write_text(text)
    inputs(replay, end - start)
    pictures = {}
    for n in re.findall(r"--frame-at (\d+)", cmd):
        image = path / f"frame_{int(n):05}.png"
        if not image.exists():
            subprocess.run(["magick", image.with_suffix(".ppm"), image], check=True)
        if difference(image, image.with_suffix(".ppm")):
            raise ValueError(f"{image}: changed RGB on export")
        with Image.open(image) as im:
            pictures[n] = {"rgb": hashlib.sha256(im.convert("RGB").tobytes()).hexdigest(),
                           "size": im.size}
    proof = dict(id=name, parent=previous, start=start, end=end, source=SOURCE,
                 runner=digest(program), settings=log.splitlines()[1], rtc=1000000000, rng="game default",
                 start_state=prior["state"] if prior else None, state=digest(path / "end.state"),
                 start_card=prior["card"] if prior else None, card=card(path),
                 input=digest(replay), frames=pictures, log=digest(path / "log"))
    if rates is not None:
        proof["boosts"] = rates
    with (path / "proof.json").open("x") as stream:
        json.dump(proof, stream, indent=2)
    print(name, start, end, len(edges), "edges", len(pictures), "images")
    return proof


def replay(name, target, omit=None):
    meta = load(name)
    previous = meta["parent"]
    start, end = meta["start"], meta["end"]
    path, out = folder(name), folder(target)
    rates = meta.get("boosts")
    program, work = capture_config(rates)
    if meta["runner"] != digest(program) or digest(path / "input.txt") != meta["input"]:
        raise ValueError("program or replay changed")
    out.mkdir()
    cmd = [program, "--disc", DISC, "--game-dir", work, "--memcard", out/"card.ps2",
           "--frames", str(end+1), "--rtc", str(meta["rtc"]), "--frames-dir", out,
           "--frame-every", "0", "--save-state", f"{end}:{out}/end.state"]
    if previous:
        prior = load(previous)
        if (prior["end"], prior["state"], prior["card"]) != (start, meta["start_state"], meta["start_card"]):
            raise ValueError("broken link")

        if prior["card"]:
            shutil.copyfile(folder(previous)/"card.ps2", out/"card.ps2")
    for frame in meta["frames"]:
        cmd.extend(["--frame-at", frame])
    held = {}
    for n, action, edge in inputs(path / "input.txt", end-start):
        if edge == "down":
            held[action] = n
        else:
            first = held.pop(action)
            if first == omit:
                continue
            button = {"confirm":"circle", "cancel":"cross"}.get(action, action)
            cmd.extend(["--press", f"{start+1+first}:{button}:{n-first}"])
    env = dict(os.environ, PS2_EE_LIVE="1")
    for key in RATES:
        env[key] = str(rates[key]) if rates else "1"
    for key in ("PS2_SPU2_KON_LATE", "PS2_VU_LIVE", "PS2_TRACK"):
        env.pop(key, None)
    settings = (path/"log").read_text(errors="replace").splitlines()[1]
    if "PS2_SPU2_KON_LATE=1" in settings:
        env["PS2_SPU2_KON_LATE"] = "1"
    if "PS2_VU_LIVE=vu1-live" in settings:
        env["PS2_VU_LIVE"] = str(work/"vu1-live")
    if "PS2_TRACK=818bd0,28" in settings:
        env["PS2_TRACK"] = "818bd0,28"
    origin = restore(folder(previous)) if previous else nullcontext()
    with origin as state, (out/"log").open("xb") as log:
        if state:
            cmd.extend(["--load-state", state])
        subprocess.run(["bash", BASE/"qa/silent.sh", *cmd], cwd=out, env=env,
                       stdout=log, stderr=subprocess.STDOUT, timeout=240, check=True)
    result = record(target, previous, rates)
    for frame in sorted(meta["frames"], key=int):
        image = f"frame_{int(frame):05}.png"
        diff = difference(path/image, out/image)
        if diff:
            print(json.dumps(dict(frame=int(frame), **diff)))
            return 1
    if result["card"] != meta["card"]:
        print("card differs")
        return 1
    if not meta["frames"] and result["state"] != meta["state"]:
        print("end state differs")
        return 1
    print("matched all RGB checkpoints and card" if meta["frames"] else "matched end state and card")
    return 0


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="cmd", required=True)
    link = sub.add_parser("link")
    link.add_argument("parent")
    link.add_argument("names", nargs="+")
    link.add_argument("--boosts", action="store_true",
                      help="record the three multiplier variables from the capture environment")
    repeat = sub.add_parser("replay")
    repeat.add_argument("name")
    repeat.add_argument("out")
    repeat.add_argument("--omit", type=int)
    args = p.parse_args()
    if args.cmd == "link":
        prev = None if args.parent == "-" else args.parent
        for name in args.names:
            rates = {k: int(os.environ[k]) for k in RATES} if args.boosts else None
            record(name, prev, rates)
            prev = name
        return 0
    return replay(args.name, args.out, args.omit)


if __name__ == "__main__":
    sys.exit(main())
