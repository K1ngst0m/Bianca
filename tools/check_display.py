"""Compare native scene, HUD and optional panel placement from a trusted idle snapshot."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from sources import DIGESTS, fingerprint

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".local/run"
MARKERS = {
    "ar": "211d4a816ef037c3d7cd870dccd1dde458a2270847411cbc2eda0afe37a76f55",
    "ja": "e2d2eef388ff733e1e40330a142ac2c04335b3abd8dd04970ef0e421ccafb15c",
    "zh": "ba58fd66897b87c54d42130a23d52e697b1e3c8c6df839a6defad30c4843daa9",
    "en": "1efb46ebb26dbe948e6dbd9a1e74dd3b6b6fb8a9f60acabab110e01eb508d401",
}
CAMERAS = {
    "field": (0x72b880, 0x81b480),
    "world": (0x72cf80, 0x81a770),
    "battle": (0x747780, 0x81a9a0),
}


def snapshot(path, lang, scene):
    raw = path.read_bytes()
    if raw[:8] != b"PS2STATE" or int.from_bytes(raw[8:12], "little") not in (12, 13) or len(raw) < 0x20045dc:
        raise ValueError("expected a native v12 snapshot")
    ram = memoryview(raw)[0x5c4:0x20005c4]
    if hashlib.sha256(ram[0x6db880:0x6db900]).hexdigest() != MARKERS[lang]:
        raise ValueError("wrong snapshot edition or unrecognized memory layout")
    owner, camera = CAMERAS[scene]
    if struct.unpack_from("<I", ram, 0x82d5f0)[0] != owner or struct.unpack_from("<I", ram, owner+0x320)[0] != camera:
        raise ValueError("snapshot is not in the requested scene")
    return struct.unpack_from("<Q", raw, 0x20045d4)[0], camera, hashlib.sha256(raw).hexdigest()


def inspect(text, camera):
    matrix = {}
    hud = []
    scissors = []
    effects = []
    for line in text.splitlines():
        if line.startswith("[track]"):
            _, _, _, addr, word = line.split()
            matrix[int(addr, 16)] = struct.unpack(">f", bytes.fromhex(word))[0]
        if (line.startswith("[gs-draw]") and "prim 6" in line and "TME ABE FST ctx0" in line
                and "| path 3 " in line):
            # Check all visible window slots, including 0xFFFF9E in a larger party.
            vertices = re.findall(r"v\d+ ([\d.-]+),([\d.-]+) z (FFFF(?:[0-9A][\dA-F]|B[0-9A-D])) "
                                  r"rgba (\w+) .*? uv ([\d.,-]+)", line)
            if vertices:
                clip = re.search(r"scissor (\d+),(\d+)-(\d+),(\d+)", line)
                if not clip:
                    raise ValueError("missing HUD scissor in draw trace")
                scissors.append(tuple(map(int, clip.groups())))
                hud.extend(vertices)
        if line.startswith("[gs-draw]") and "prim 6 IIP TME ABE FST ctx1" in line and "| path 1 " in line:
            effects.extend(re.findall(r"v\d+ ([\d.-]+),([\d.-]+) z (\w+) rgba (\w+) .*? uv ([\d.,-]+)", line))
    return matrix.get(camera+0x80), matrix.get(camera+0x94), hud, effects, scissors


def compare(label, before, after):
    if len(before) != len(after) or any(a[1:] != b[1:] for a, b in zip(before, after)):
        raise ValueError(f"{label} count, Y, depth or texture changed")
    error = max((abs(float(a[0])*.75 + 64 - float(b[0])) for a, b in zip(before, after)), default=None)
    if error is not None and error > .16:
        raise ValueError(f"{label} X discrepancy {error}")
    return error


def check_layout(reference, placed):
    x, y, hud, fx, clips = reference
    nx, ny, moved, nfx, new_clips = placed
    if (x, y) != (nx, ny) or fx != nfx:
        raise ValueError("UI layout changed the camera or effects")
    if len(hud) != len(moved) or len(clips) != len(new_clips) or len(hud) != 2 * len(clips):
        raise ValueError("UI sprite count changed")
    shifts = set()
    for i, (old, new) in enumerate(zip(clips, new_clips)):
        left, top, right, bottom = (b - a for a, b in zip(old, new))
        if not (0 <= new[0] <= new[2] < 512 and 0 <= new[1] <= new[3] < 448):
            raise ValueError(f"panel outside the framebuffer: {new}")
        if top != bottom or (left != right and left != -right):
            raise ValueError(f"unexpected resizing: {old} -> {new}")
        shifts.add((left, top, right))
        offsets = []
        for j in (2*i, 2*i+1):
            a, b = hud[j], moved[j]
            dx, dy = float(b[0])-float(a[0]), float(b[1])-float(a[1])
            if a[2:] != b[2:] or abs(dy-top) > .12:
                raise ValueError("texture, depth, color or vertical alignment changed")
            if min(abs(dx-shift) for shift in (left, right, (left+right)/2)) > .12:
                raise ValueError("sprite moved independently of its panel")
            offsets.append(dx)
        if int(hud[2*i][2], 16) & 1 and abs(offsets[0]-offsets[1]) > .21:
            raise ValueError("stretched text or cursor")
    if not shifts - {(0, 0, 0)}:
        raise ValueError("use a snapshot containing a supported panel")
    return sorted(shifts)


def check(args):
    state = args.state.resolve(strict=True)
    frame, camera, checksum = snapshot(state, args.language, args.scene)
    out = Path(tempfile.mkdtemp(prefix="display-", dir=args.scratch.resolve()))
    if args.player:
        root = args.player.resolve(strict=True)
        game = args.data.resolve(strict=True) / "game"
        iso, runner = game / "disc.iso", game / "play"
        version = (root / "version").read_text().strip()
        ready = (game / ("ready-" + version)).read_text().splitlines()
        with runner.open("rb") as f:
            if ready != [version, DIGESTS[args.language], hashlib.file_digest(f, "sha256").hexdigest()]:
                raise ValueError("prepared player does not match the requested edition and build")
    else:
        iso = Path((WORK / (args.language+".path")).read_text())
        info = json.loads(subprocess.check_output([WORK / "build/disc-probe", "--disc", iso, "--probe"]))
        runner = WORK / "ports" / info["elf_sha256"] / "build/ps2run"
    if fingerprint(iso, args.scratch.resolve()) != DIGESTS[args.language]:
        raise ValueError("registered disc changed")
    print(out, flush=True)
    results = []
    modes = ["normal", "wide"]
    if args.layout:
        modes.append("layout")
    for mode in modes:
        folder = out / mode
        folder.mkdir()
        env = dict(os.environ, PS2_EE_LIVE=str(out / "ee"), PS2_SPU2_KON_LATE="1", PS2_TRACK=f"{camera+128:x},18",
                   PS2_TRACE_DRAWS=f"{frame},8", PS2_VU_LIVE=str(out / "vu"), DQ5_UI_LAYOUT="compat")
        if args.player:
            env.update(PS2_VU_CXX=str(root/"libexec/cxx"), LD_LIBRARY_PATH=str(root/"usr/lib"),
                       XDG_CACHE_HOME=str(out/"cache"), TMPDIR=str(out))
        env.pop("DQ5_EXPERIMENTAL_WIDE", None)
        env.pop("DQ5_COMPAT", None)
        if mode != "normal":
            env["DQ5_EXPERIMENTAL_WIDE"] = "1"
        if mode == "layout":
            env["DQ5_UI_LAYOUT"] = "wide"
        log = folder / "trace"
        end = frame + 9
        with log.open("wb") as fp:
            subprocess.run([runner, "--load-state", state, "--disc", iso, "--game-dir", folder,
                            "--memcard", folder / "card.ps2", "--rtc", "1000000000", "--frames", str(end),
                            "--frames-dir", folder, "--frame-at", str(end), "--frame-every", "0"],
                           env=env, stdout=fp, stderr=subprocess.STDOUT, cwd=folder, check=True, timeout=90)
        text = log.read_text(errors="replace")
        if f"stopped after {end} frames" not in text or "frame limit reached" not in text:
            raise ValueError("runner did not reach the specified frame")
        results.append(inspect(text, camera))
    (x, y, hud, fx, clips), (wx, wy, wide, wfx, wide_clips) = results[:2]
    if not x or not wx or not y or wy != y or abs(wx/x - .75) > 1e-5:
        raise ValueError(f"projection mismatch {(x, y)} -> {(wx, wy)}")
    error = compare("HUD", hud, wide)
    # Inclusive pixel bounds. Round outward so edge glyphs remain visible.
    if wide_clips != [(l*3//4+64, t, (r*3+2)//4+64, b) for l, t, r, b in clips]:
        raise ValueError("HUD clipping changed")
    if not hud and args.scene == "battle":
        raise ValueError("use a battle snapshot with a visible command or message window")
    if args.effects and not fx:
        raise ValueError("no hit sprites in trace")
    fx_error = compare("hit sprites", fx, wfx) if args.effects else None
    report = dict(language=args.language, disc=DIGESTS[args.language], scene=args.scene,
                  state=checksum, frame=frame, camera=hex(camera), x=x, wide_x=wx, y=y,
                  effect_vertices=len(fx), max_effect_x_error=fx_error,
                  hud_vertices=len(hud), hud_scissors=len(clips), max_hud_x_error=error)
    if args.layout:
        report["layout_offsets"] = check_layout(results[1], results[2])
    (out / "result.json").write_text(json.dumps(report, indent=2)+"\n")
    print(json.dumps(report))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("language", choices=MARKERS)
    p.add_argument("scene", choices=CAMERAS)
    p.add_argument("--effects", action="store_true", help="require and check first-hit sprites")
    p.add_argument("--layout", action="store_true", help="also check Wide layout on a supported panel")
    p.add_argument("--player", type=Path, help="unpacked Linux player directory")
    p.add_argument("--data", type=Path, help="prepared data folder for --player")
    p.add_argument("--scratch", type=Path, default=WORK, help="existing private output directory")
    p.add_argument("state", type=Path)
    try:
        args = p.parse_args()
        if bool(args.data) != bool(args.player):
            p.error("use --player and --data together")
        check(args)
    except (ValueError, OSError, subprocess.SubprocessError) as exc:
        p.error(str(exc))
