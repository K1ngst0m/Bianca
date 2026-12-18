"""Small JP continuity probe. All runs use private, disposable state/card copies."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from PIL import Image
from observe import DISC, EE, segment, snapshot

PRIVATE = Path(__file__).resolve().parents[1] / ".local/invest"
ISO = PRIVATE / "jp/disc.iso"
SETTINGS = {"PS2_EE_LIVE": "1", "PS2_SPU2_KON_LATE": "1", "PS2_TRACK": "818bd0,28"}


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def rgb(path):
    with Image.open(path) as im:
        return [list(im.size), hashlib.sha256(im.convert("RGB").tobytes()).hexdigest()]


def card(path):
    return path / "card.ps2"


def require(ok, what):
    if not ok:
        raise ValueError(what)


def execute(base, runner, name, stages, origin, initial, cold=False):
    start = initial
    dest = base / name
    dest.mkdir()
    work = base / "work"
    work.mkdir(exist_ok=True)
    card(dest).write_bytes(card(origin).read_bytes())
    frames, buttons = {}, []
    for stage in stages:
        folder = segment(stage)
        log = (folder / "log").read_bytes()
        recorded = log.splitlines()[0].decode()
        require("--rtc 1000000000" in recorded, "clock")
        if cold:
            require(hashlib.sha256(log).hexdigest() ==
                    "dbeb20d6f189e817e4bc350d7e71e67972aaaf40a9ed31f56d54e990039fe8cf",
                    "cold reference changed")
        presses = re.findall(r"--press (\d+:\w+:\d+)", recorded)
        require(len(presses) == recorded.count("--press "), stage)
        buttons.extend(presses)
        for f in re.findall(r"--frame-at (\d+)", recorded):
            picture = folder / f"frame_{int(f):05}.png"
            frames[int(f)] = rgb(picture)
            if cold:
                require(frames[int(f)] == rgb(picture.with_suffix(".ppm")), "cold RGB")
        end = max(frames)
        if not cold:
            proof, ram = snapshot(stage)
            parent = "spire6" if stage == "spire7" else "spire7"
            prior = json.loads((segment(parent) / "proof.json").read_text())
            require(proof["parent"] == parent and proof["start_state"] == prior["state"]
                    and proof["start_card"] == prior["card"] == proof["card"], "broken link")
            require(proof["log"] == hashlib.sha256(log).hexdigest() and
                    proof["end"] == end and proof["start"] == start and
                    proof["rtc"] == 1000000000 and proof["input"] == sha(folder / "input.txt"), stage)
            require(proof["card"] == sha(card(folder)), stage)
            for f, v in proof["frames"].items():
                require(frames[int(f)] == [v["size"], v["rgb"]], stage)
            start = end
    cmd = [runner, "--disc", ISO, "--game-dir", work, "--memcard", card(dest),
           "--frames", str(end+1), "--rtc", "1000000000", "--frames-dir", dest,
           "--frame-every", "0"]
    if not cold:
        cmd.extend(["--load-state", origin / "end.state", "--save-state", f"{end}:{dest}/end.state"])
    for f in sorted(frames):
        cmd.extend(["--frame-at", str(f)])
    for p in buttons:
        cmd.extend(["--press", p])
    env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2_", "XDG_"))
           and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(SETTINGS, HOME=str(base), TMPDIR=str(base), SDL_AUDIODRIVER="dummy",
               PS2_VU_LIVE=str(work / "vu1-live"))
    with (dest / "log").open("wb") as log:
        subprocess.run(cmd, cwd=dest, env=env, stdout=log, stderr=subprocess.STDOUT,
                       check=True, timeout=120)
    return check(dest, name, frames, initial, None if cold else ram, sha(card(folder)))


def check(dest, name, frames, initial, ram, expected_card):
    end = max(frames)
    cold = ram is None
    log = (dest / "log").read_text(errors="replace")
    stops = re.findall(r"^\[ee\] stopped after (\d+) frames, (\d+) cycles: frame limit reached$", log, re.M)
    require(len(stops) == 1 and int(stops[0][0]) == end+1, name)
    loaded = re.findall(r"^\[state\] loaded frame (\d+)", log, re.M)
    require(loaded == ([] if cold else [str(initial)]), "wrong origin")
    row = dict(case=name, cycles=int(stops[0][1]), card=sha(card(dest)),
               card_match=sha(card(dest)) == expected_card, frames={})
    for f, expected in frames.items():
        got = rgb(dest / f"frame_{f:05}.ppm")
        row["frames"][f] = dict(rgb=got[1], match=got == expected)
    if not cold:
        raw = (dest / "end.state").read_bytes()
        row.update(state=hashlib.sha256(raw).hexdigest(), state_match=raw == ram.obj)
        if raw[:12] == ram.obj[:12] and len(raw) == len(ram.obj):
            ee = raw[EE:EE + len(ram)]
            row.update(ee=hashlib.sha256(ee).hexdigest(), ee_match=ee == ram)
    with (dest / "result.json").open("w") as stream:
        json.dump(row, stream, indent=2)
    print(name, row["cycles"], "RGB", {k:v["match"] for k,v in row["frames"].items()},
          "card", row["card_match"], "state", row.get("state_match"), "EE", row.get("ee_match"), flush=True)
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner", type=Path)
    parser.add_argument("--cold", action="store_true", help="cold boot the first saved church card")
    args = parser.parse_args()
    runner = args.runner.resolve(strict=True)
    require(sha(ISO) == DISC, "wrong ISO")
    build = sha(runner)
    base = Path(tempfile.mkdtemp(prefix="probe-", dir=PRIVATE))
    print(base, build, flush=True)
    (base / "runner.sha256").write_text(build + "\n")
    if args.cold:
        folder = segment("saved")
        require(sha(card(folder)) == sha(card(segment("coldread2"))) ==
                "4c72a8e9a70773b44ecb7646e9a21b98553b042600b9a0b933f3a3dd69c5abd3", "card")
        rows = [execute(base, runner, "cold", ["coldread2"], folder, 0, True)]
    else:
        meta, ram = snapshot("spire6")
        require(meta["state"] == "e03ed368af08e8f3d268ed3ad16c79baa15f8a45024d9848db78e35b734d028d",
                "seed changed")
        seed = base / "seed"
        seed.mkdir()
        (seed / "end.state").write_bytes(ram.obj)
        card(seed).write_bytes(card(segment("spire6")).read_bytes())
        require(sha(card(seed)) == meta["card"], "card")
        a = execute(base, runner, "A", ["spire7"], seed, meta["end"])
        ab = execute(base, runner, "AB", ["spire7", "spire8"], seed, meta["end"])
        b = execute(base, runner, "B", ["spire8"], base / "A", 138073)
        rows = [a, ab, b]
        print("continuous minus split cycles", ab["cycles"] - b["cycles"])
    require(sha(runner) == build, "runner changed during probe")
    # The continuous run has its own reference. The archived spire8 is split.
    continuous = "58c9c6790e92596852fc1bb52eed32e12a89f5122382f08f2bf8db4abdbeea59"
    for row in rows:
        if not row["card_match"] or not all(f["match"] for f in row["frames"].values()):
            raise SystemExit("card or RGB mismatch in " + row["case"])
        if row["case"] == "AB":
            if row["state"] != continuous:
                raise SystemExit("continuous state changed")
        elif not args.cold and not row["state_match"]:
            raise SystemExit("split state changed in " + row["case"])


if __name__ == "__main__":
    main()
