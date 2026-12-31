"""Run local UI replay cases in private profiles, or audit a generated BFT2."""

import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def audit(path):
    """Check both directories, native bitmap bounds, aliases and ink coverage."""
    with path.open("rb") as f:
        magic, count, size = struct.unpack("<4sII", f.read(12))
        if magic != b"BFT2" or not 0 < count <= 32768 or size > 65536:
            raise ValueError("Expected a BFT2 bank")
        f.seek(12 + 16384 * count)
        hd = {}
        for key, mask, advance, flags in struct.iter_unpack("<IIfI", f.read(16 * size)):
            if key in hd or mask >= count or not 2 <= advance <= 18 or flags > 3:
                raise ValueError(f"Invalid mask {key:x}")
            hd[key] = mask
        n, length = struct.unpack("<II", f.read(8))
        if n > 262144 or length > 64 << 20:
            raise ValueError("Oversize bitmap section")
        entries = f.read(16 * n)
        data = f.read(length)
        if f.read(1) or len(entries) != 16 * n or len(data) != length:
            raise ValueError("Invalid section size")
        grids = set()
        missing, empty = [], []
        for key, offset, advance, w, h in struct.iter_unpack("<IIfHH", entries):
            stop = offset + ((w + 7) // 8) * h
            if key in grids or not (0 < w <= 128 and 0 < h <= 128 and 0 < advance <= 32 and stop <= length):
                raise ValueError(f"Invalid bitmap {key:x}")
            grids.add(key)
            if not any(data[offset:stop]):
                if key >= 0x40000000:
                    if not chr(key & 0xFFFFFF).isspace():
                        empty.append(key)
                elif key in hd:
                    f.seek(12 + 16384 * hd[key])
                    if any(f.read(16384)):
                        empty.append(key)
        for key in hd.keys() - grids:
            # Controller legends and arrows are shared graphic elements.
            if key >> 16 != 10 and not (key >> 16 <= 3 and 0x1005 <= key & 65535 <= 0x100C):
                missing.append(key)
        return dict(
            sha256=digest(path),
            masks=count,
            mappings=size,
            bitmap_mappings=n,
            bitmap_bytes=length,
            missing=sorted(missing),
            empty=sorted(empty),
        )


def translation_events(log, expected):
    # A snapshot taken after message lookup is not evidence of translation.
    results = [
        (kind, int(key)) for kind, key in re.findall(r"^\[text\] (rendered|fallback) (\d+)", log, re.M)
    ]
    keys = [int(key) for key in re.findall(r"^\[text\] lookup (\d+)", log, re.M)]
    if not keys or keys != [key for _, key in results]:
        raise ValueError("Missing translation decisions. Use a seed before dialogue starts.")
    if expected is not None and results != [("rendered", key) for key in expected]:
        raise ValueError(f"Unexpected translation sequence: {results}")
    return results


def capture(spec, player, disc, bank, out, style, named, cartridge, *, options=None):
    """--screen uses a QA player with the post-present frame hold and isolated Wayland output."""
    if os.getenv("SDL_AUDIODRIVER") != "dummy" or Path("/dev/snd").exists():
        raise ValueError("Run through qa/silent.sh")
    from PIL import Image

    frame = int(spec["frame"])
    if frame <= 0 or style not in ("raw", "hd", "ds"):
        raise ValueError("Invalid replay")
    seed = Path(spec["seed"]).resolve(strict=True)
    card = Path(spec.get("card", seed.parent / "card.ps2"))
    font = "" if style == "raw" else str(bank.resolve(strict=True))
    language = spec["lang"]
    name = f"{language}-{spec['id']}-{style}{'on' if named else ''}"
    if Path(name).name != name:
        raise ValueError("Invalid case ID")
    out.mkdir(parents=True, exist_ok=True)
    target = out / f"{name}.png"
    env = dict(
        os.environ,
        PS2_ONE_THREAD="1",
        PS2_EE_LIVE="0",
        PS2_IOP_LIVE="0",
        PS2_VU_LIVE="0",
        PS2_PAD_NO_HARDWARE="1",
        PS2_SPU2_KON_LATE="1",
        PS2_PRESENT_SKIP="0",
        PS2_NO_LOG_COPY="1",
        DQ5_EXPERIMENTAL_WIDE="1",
        DQ5_UI_LAYOUT="wide",
        PS2_SCALE="3",
        DQ5_FONT_STYLE="ds" if style == "ds" else "hd",
        DQ5_LANGUAGE=language,
        BIANCA_FONT_LANGUAGE=language,
        BIANCA_FONT_DISC=str(disc),
        BIANCA_HD_UI=font,
        BIANCA_COMMAND_FONT=font,
        BIANCA_HD_STATS="1",
    )
    if options:
        env.update(options)
    if cartridge:
        if language not in ("ja", "en"):
            raise ValueError("DS English requires a Japanese or English disc")
        env.update(
            BIANCA_TRANSLATION="ds-en",
            BIANCA_TEXT_TRACE="1",
            BIANCA_DS_DISABLED="0",
            BIANCA_COMPANIONS=str(cartridge),
            BIANCA_DS=str(cartridge / "en.bchat"),
            DQ5_PC_MENU="1",
        )
        env.pop("DQ5_LANGUAGE_FILE", None)
    else:
        env["BIANCA_TRANSLATION"] = "original"
        if "translated" in spec:
            raise ValueError("This case requires --ds-english")
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        profile = Path(tmp)
        shutil.copy(ROOT / "config/keys.ini", profile / "keys.ini")
        env["PS2_KEYS"] = str(profile / "keys.ini")
        if card.is_file():
            shutil.copy(card, profile / "card.ps2")
        (profile / "preferences.ini").write_text(f"speaker-box 0 {int(named)}\n")
        cmd = [
            player,
            "--disc",
            disc,
            "--game-dir",
            ".",
            "--memcard",
            "card.ps2",
            "--rtc",
            "1000000000",
            "--load-state",
            seed,
        ]
        for press in spec.get("keys", []):
            cmd += ["--press", press]
        log = out / f"{name}.log"
        start = time.monotonic()
        with log.open("wb") as f:
            env["QA_FRAME"] = str(frame)
            proc = subprocess.Popen(cmd + ["--fullscreen"], cwd=tmp, env=env, stdout=f, stderr=f)
            try:
                while time.monotonic() - start < 70 and proc.poll() is None:
                    text = log.read_text(errors="replace")
                    if f"[sample] presented {frame}\n" in text and "presenting through WebGPU" in text:
                        time.sleep(0.12)
                        subprocess.run(["grim", "-l", "1", target], check=True)
                        break
                    time.sleep(0.04)
                else:
                    raise RuntimeError(f"Presentation failed, see {log}")
            finally:
                proc.kill()
                proc.wait()
        text = log.read_text(errors="replace")
        if font and (
            "open-font masks" not in text
            or "invalid font data" in text
            or f"[preferences] font-style {style}" not in text
            or f"[preferences] font-size {env['DQ5_FONT_SIZE']}" not in text
        ):
            raise RuntimeError(f"Font activation failed, see {log}")
        with Image.open(target) as image:
            dimensions = image.size
            if not image.convert("RGB").getbbox():
                raise ValueError(f"Empty output {target}")
        record = dict(
            case=spec,
            image=digest(target),
            dimensions=dimensions,
            player=digest(player),
            bank=digest(bank) if font else None,
            seed=digest(seed),
            card=digest(card) if card.is_file() else None,
            style=style,
            font_size=int(env["DQ5_FONT_SIZE"]),
            named=named,
            language=language,
            frame=frame,
            capture="screen",
            elapsed=round(time.monotonic() - start, 3),
        )
        if cartridge:
            record["decisions"] = translation_events(text, spec.get("translated"))
            record["words"] = digest(cartridge / "en.bwords")
        target.with_suffix(".json").write_text(json.dumps(record, indent=2) + "\n")
        print(name, dimensions, record["elapsed"], flush=True)
        return record


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("bank", type=Path)
    ap.add_argument("--out", type=Path, default=ROOT / ".local/review/typography/runs")
    ap.add_argument("--cases", nargs="+", type=Path)
    ap.add_argument("--player", type=Path)
    ap.add_argument("--disc", type=Path)
    ap.add_argument("--styles", nargs="+", choices=["raw", "hd", "ds"], default=["hd", "ds"])
    ap.add_argument("--ds-english", type=Path, help="Companion directory containing en.bwords and en.bchat")
    ap.add_argument("--seed", type=Path, help="Starting snapshot for a single replay")
    ap.add_argument("--named", action="store_true")
    ap.add_argument("--font-size", choices=("85", "100", "110", "120"), default=os.getenv("DQ5_FONT_SIZE", "100"))
    ap.add_argument("--screen", action="store_true")
    args = ap.parse_args()
    if not args.cases:
        report = audit(args.bank)
        print(json.dumps(report, indent=2))
        return int(bool(report["empty"] or report["missing"]))
    if not args.screen:
        ap.error("Use qa/typography-screen.sh. Framebuffer dumps skip the player preferences.")
    if not args.player or not args.disc:
        ap.error("--cases requires --player and --disc")
    if args.seed and len(args.cases) != 1:
        ap.error("--seed requires one case")
    if args.ds_english:
        args.ds_english = args.ds_english.resolve(strict=True)
        if not all((args.ds_english / name).is_file() for name in ("en.bwords", "en.bchat")):
            ap.error("Missing DS English input")
    os.environ["DQ5_FONT_SIZE"] = args.font_size
    unchanged = []
    for path in args.cases:
        spec = json.loads(path.read_text())
        if args.seed:
            spec["seed"] = str(args.seed.resolve(strict=True))
        pair = {}
        for style in args.styles:
            pair[style] = capture(
                spec,
                args.player.resolve(strict=True),
                args.disc.resolve(strict=True),
                args.bank,
                args.out.resolve(),
                style,
                args.named,
                args.ds_english,
            )
        if args.ds_english and len({tuple(row["decisions"]) for row in pair.values()}) > 1:
            raise ValueError(f"Translation changed with font style in {path}")
        if "hd" in pair and "ds" in pair and pair["hd"]["image"] == pair["ds"]["image"]:
            unchanged.append(f"{spec['lang']}-{spec['id']}")
    if unchanged:
        raise ValueError(f"No visible style change, inspect these captures: {unchanged}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
