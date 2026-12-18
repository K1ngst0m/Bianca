"""Compare the JP QA and candidate programs using the fifth church slot and fake73."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile

from observe import DISC, EE, JP_MARKER, bound_view, enemies, party, segment, snapshot, time_of_day
from probe import ISO, PRIVATE, SETTINGS, card, require, rgb, sha

RUN = PRIVATE.parent / "run"
QA = RUN / "jp/build/ps2run"
RC = RUN / "rc/ja/ps2run"
QA_SHA = "2091dd3904d34afe12d7120ae4472aa865d10d43787183c20c1dff5159ef59f0"
CARD = "7dc923d9aaeba3720b2d861a9347de44f97b5b611b73df6ef2a2794097e0316f"
SEED = "ca98a9753a141a9aa561545d4dd63180194c73a3e9c5e32eed98ddcfe25a17dc"
COLD_LOG = "4cb4d99c0e5e5536c0789a6e66242b626eea5e4fc80023b6d4e07290c513ace5"
TRACK = "746034,e10"


def proof(name):
    return json.loads((segment(name) / "proof.json").read_bytes())


def inputs(case):
    folder = segment(case)
    recorded = folder / "log"
    cold = case == "mariacold"
    require(sha(recorded) == (COLD_LOG if cold else proof(case)["log"]), "reference log")
    line = recorded.read_text(errors="replace").splitlines()[0]
    buttons = re.findall(r"--press (\d+:\w+:\d+)", line)
    frames = [int(f) for f in re.findall(r"--frame-at (\d+)", line)]
    require(len(buttons) == (11 if cold else 99) and "--rtc 1000000000" in line, "input")
    require(frames == ([2066, 3190, 4500] if cold else
                       [1022525, 1022981, 1023448, 1023804, 1024198, 1024544]), "sampling")
    return buttons, frames


def record(root, runner, case):
    cold = case == "mariacold"
    buttons, frames = inputs(case)
    dest = root / case
    dest.mkdir()
    work = root / "work"
    work.mkdir(exist_ok=True)
    src = segment("rh168") if cold else root / "mariacold"
    shutil.copyfile(card(src), card(dest))
    require(sha(card(dest)) == CARD, "starting card")
    end = frames[-1]
    cmd = [runner, "--disc", ISO, "--game-dir", work, "--memcard", card(dest),
           "--rtc", "1000000000", "--frames", str(end + 1), "--frames-dir", dest,
           "--frame-every", "0", "--save-state", f"{end}:{dest}/end.state"]
    if not cold:
        prior, ram = snapshot("fake72")
        require(prior["state"] == SEED and prior["card"] == CARD, "battle seed")
        seed = root / "fake72.state"
        seed.write_bytes(ram.obj)
        cmd.extend(["--load-state", seed])
    for p in buttons:
        cmd.extend(["--press", p])
    for f in frames:
        cmd.extend(["--frame-at", str(f)])
    env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2_", "XDG_"))
           and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update(SETTINGS, HOME=str(root), TMPDIR=str(root), SDL_AUDIODRIVER="dummy",
               PS2_VU_LIVE=str(work / "vu1-live"))
    if not cold:
        env["PS2_TRACK"] = TRACK
    print(root.name, case, flush=True)
    with (dest / "log").open("wb") as log:
        subprocess.run(cmd, cwd=dest, env=env, stdout=log, stderr=subprocess.STDOUT,
                       check=True, timeout=240)
    require(sha(card(dest)) == CARD, "end card")


def collect(candidate):
    base = Path(tempfile.mkdtemp(prefix="bridge-", dir=PRIVATE))
    print(base, flush=True)
    require(sha(ISO) == DISC and sha(QA) == QA_SHA, "ISO or QA runner changed")
    for key, path in (("rc", candidate), ("qa", QA)):
        root = base / key
        root.mkdir()
        local = root / "ps2run"
        shutil.copy2(path, local)
        digest = sha(local)
        require(sha(path) == digest and (key != "rc" or digest != QA_SHA), "runner identity")
        (root / "runner.sha256").write_text(digest + "\n")
        print(key, digest, flush=True)
        for case in ("mariacold", "fake73"):
            record(root, local, case)
    return base


def connected():
    """Check the archived links only. Never inject intermediate states."""
    child = "fake73"
    count = 0
    while child != "rh168" and count < 100:
        m = proof(child)
        parent = m["parent"]
        before = proof(parent)
        require(m["runner"] == QA_SHA and m["source"] == DISC and m["id"] == child and
                m["card"] == m["start_card"] == before["card"] == CARD and
                (m["start_state"], m["start"]) == (before["state"], before["end"]), child)
        child = parent
        count += 1
    require(count == 99 and child == "rh168", "unexpected parent chain")
    for name in ("rh168", "mariacold", "fake72", "fake73", "fake73check"):
        require(sha(card(segment(name))) == CARD, name)
    require(proof("fake73")["input"] == sha(segment("fake73") / "input.txt")
            and proof("fake73")["start_state"] == SEED, "input or state changed")
    return count


def battle_samples(log, frames):
    # track_words prints changes, including non-zero initial words on the first frame.
    # Each battle record is 0x12c bytes. Four allies precede eight enemy records.
    events = [(int(f), int(a, 16), int(v, 16)) for f, a, v in
              re.findall(r"^\[track\] frame (\d+) ([0-9A-F]+) ([0-9A-F]+)$", log, re.M)]
    require(events and events[0][0] == 1022159, "missing track origin")
    words, rows, cursor = {}, {}, 0
    for f in frames:
        while cursor < len(events) and events[cursor][0] <= f:
            _, a, v = events[cursor]
            words[a] = v
            cursor += 1
        allies, hp = [], {}
        for i in range(12):
            p = 0x746034 + i * 0x12C
            if i < 4:
                slot, rem = divmod(words[p] - 0x788030, 0x15C)
                require(rem == 0 and slot in (0, 4, 11, 14), "party pointer")
                allies.append([slot, words.get(p + 24, 0), words.get(p + 28, 0)])
            elif words.get(p + 12, 0):
                hp[i-4] = words.get(p + 24, 0)
        rows[f] = dict(allies=allies, enemies=hp)
    return rows, hashlib.sha256(str(events).encode()).hexdigest()


def details(ram):
    row = dict(view=bound_view(ram), clock=time_of_day(ram), party=party(ram))
    if row["view"] == "local":
        row.update(room=bytes(ram[0x7B7840:0x7B7850]).split(b"\0")[0].decode("ascii"),
                   xyz=list(struct.unpack_from("<3f", ram, 0x7B7B00)))
    elif row["view"] == "battle":
        row["enemies"] = enemies(ram)
    return row


def examine(root, case):
    folder = root / case
    cold = case == "mariacold"
    buttons, frames = inputs(case)
    log = (folder / "log").read_text(errors="replace")
    line = log.splitlines()[0]
    require(re.findall(r"--press (\d+:\w+:\d+)", line) == buttons and
            "--rtc 1000000000" in line and ("--load-state" in line) != cold, "command")
    loaded = re.findall(r"^\[state\] loaded frame (\d+)", log, re.M)
    require(loaded == ([] if cold else ["1022158"]), "load")
    require(sha(card(folder)) == CARD, "card changed")
    stops = re.findall(r"^\[ee\] stopped after (\d+) frames, (\d+) cycles: frame limit reached$", log, re.M)
    require(len(stops) == 1 and int(stops[0][0]) == frames[-1] + 1, "stop")
    raw = (folder / "end.state").read_bytes()
    ram = memoryview(raw)[EE:EE + 0x2000000]
    require(raw[:12] == b"PS2STATE\x0c\0\0\0" and
            hashlib.sha256(ram[0x6DB880:0x6DB900]).hexdigest() == JP_MARKER, "layout")
    row = dict(state=hashlib.sha256(raw).hexdigest(), ee=hashlib.sha256(ram).hexdigest(),
               card=sha(card(folder)), cycles=int(stops[0][1]), end=details(ram), rgb={})
    if cold:
        row["card_io"] = re.findall(r"\[mc\] card use so far: (.*)", log)
    else:
        require(sha(root / "fake72.state") == SEED, "seed")
        row["samples"], row["track_digest"] = battle_samples(log, frames)
    for f in frames:
        pic = folder / f"frame_{f:05}.ppm"
        reference = rgb(segment(case) / pic.with_suffix(".png").name)
        if cold:
            require(rgb(segment(case) / pic.name) == reference, "cold export")
        else:
            original = proof(case)["frames"][str(f)]
            require(reference == [original["size"], original["rgb"]], "QA image")
        actual = rgb(pic)
        row["rgb"][f] = dict(size=actual[0], sha256=actual[1], matches=actual == reference)
    return row


def verify(base):
    require(base.parent == PRIVATE and base.name.startswith("bridge-"), "private bridge path")
    data = {"links": connected()}
    cases = ("mariacold", "fake73")
    for key in ("qa", "rc"):
        root = base / key
        digest = sha(root / "ps2run")
        require((root / "runner.sha256").read_text().strip() == digest, "runner copy changed")
        require((digest == QA_SHA) == (key == "qa"), "runner identity")
        data[key] = dict(runner=digest)
        for case in cases:
            row = examine(root, case)
            data[key][case] = row
            print(key, case, row["state"], "cycles", row["cycles"],
                  "RGB", [f for f, v in row["rgb"].items() if v["matches"]])
    # Compare raw files before interpreting the one observed difference in Cpu::base.
    a, b = [(base / k / "mariacold/end.state").read_bytes() for k in ("qa", "rc")]
    data["cold_base"] = [hex(struct.unpack_from("<I", v, 0x240)[0]) for v in (a, b)]
    data["outside_base_equal"] = a[:0x240] == b[:0x240] and a[0x244:] == b[0x244:]
    print("cold Cpu::base", data["cold_base"], "other bytes equal", data["outside_base_equal"])
    report = base / "results.json"
    if not report.exists():
        with report.open("x") as stream:
            json.dump(data, stream, indent=2)
    else:
        require(json.loads(report.read_text()) == json.loads(json.dumps(data)), "report changed")
    for key in ("qa", "rc"):
        for case in cases:
            row = data[key][case]
            require(all(frame["matches"] for frame in row["rgb"].values()), f"{key} {case} RGB")
    qa, rc = data["qa"], data["rc"]
    require(qa["fake73"] == rc["fake73"], "battle comparison")
    require(rc["fake73"]["state"] == proof("fake73")["state"] == proof("fake73check")["state"],
            "battle reference changed")
    require(rc["fake73"]["cycles"] == 5040886109651, "battle cycles")
    cold = rc["mariacold"]
    require(cold["card_io"] == ["295 page reads, 0 page writes, 0 block erases"] and
            cold["cycles"] == 22148410720, "cold card IO or cycles")
    for field in cold.keys() - {"state"}:
        require(cold[field] == qa["mariacold"][field], "cold " + field)
    _, ram = snapshot("rh168")
    original = details(ram)
    require(all(cold["end"][k] == original[k] for k in ("view", "room", "clock", "party")),
            "fifth slot vs rh168")
    require(data["outside_base_equal"], "cold state changed outside Cpu::base")
    if a != b:
        require(data["cold_base"] == ["0x4f9480", "0x0"], "unexpected Cpu::base")
        print("Cold states differ at Cpu::base. See", report)
    print("Battle matches all samples and the original end state.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", type=Path, help="only examine a prior local bridge directory")
    mode.add_argument("--candidate", type=Path, default=RC)
    args = parser.parse_args()
    verify(args.check.resolve() if args.check else collect(args.candidate.resolve(strict=True)))
