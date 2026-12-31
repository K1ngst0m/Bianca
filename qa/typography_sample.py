"""Compare two QA players on a reproducible sample of dialogue and menu frames."""

import argparse
import csv
import json
import re
from pathlib import Path

from PIL import ImageChops

from typography import capture, digest
from typography_report import verify

LANGUAGES = ("en", "ja", "zh", "ar", "es")
FACES = (("ds", 100), ("hd", 120), ("ds", 120), ("hd", 85),
         ("ds", 85), ("hd", 110), ("ds", 110), ("hd", 100))
GROUPS = ("dialogue", "choice", "system", "field", "items", "command", "feedback", "services")


def plan(config, rotation, focus=False):
    """One slot per language and group. Shift faces, then advance through each pool."""
    if rotation < 0:
        raise ValueError("Rotation must be nonnegative")
    for lang, scene, style, size, named in config["pinned"]:
        if lang not in LANGUAGES or (style, size) not in FACES or type(named) is not bool:
            raise ValueError(f"Invalid pinned sample for {lang}")
        yield "pinned", lang, scene, style, size, named
    if focus:
        return
    cycle, step = divmod(rotation, len(FACES))
    for lang in LANGUAGES:
        pools = config[lang]["groups"]
        for i, group in enumerate(GROUPS):
            pool = pools.get(group)
            if not pool or len(pool) != len(set(pool)):
                raise ValueError(f"Missing or repeated cases in {lang}/{group}")
            # Across eight rounds each group gets every face and size.
            # Each new cycle also changes which case sees a particular face.
            offset = cycle // 2 + (cycle % 2) * (len(pool) // 2)
            scene = pool[(step + offset) % len(pool)]
            style, size = FACES[(i + step) % len(FACES)]
            named = (i + step // 2 + cycle) % 2 == 0
            yield group, lang, scene, style, size, named


def case_id(item):
    group, lang, scene, style, size, named = item
    return f"{group}-{lang}-{scene}-{style}-{size}-{'named' if named else 'inline'}"


def replay(config, item, out):
    group, lang, scene, style, size, named = item
    edition = config[lang]
    spec = dict(edition["cases"][scene], id=scene, lang=lang)
    folder = out / case_id(item)
    pair = []
    for side in ("baseline", "candidate"):
        dest = folder / side
        options = {"DQ5_FONT_SIZE": str(size), "DQ5_PC_MENU": "1", "PS2_SCALE": "2", "PS2_NO_LIMIT": "1"}
        if spec.get("max_encounters"):
            options["DQ5_ENCOUNTER_RATE"] = "max"
        if "companions" in edition:
            library = Path(edition["companions"]).resolve(strict=True)
            options.update(BIANCA_COMPANIONS=str(library), BIANCA_DS=str(library / f"{lang}.bchat"),
                           BIANCA_COMPANION_FONT=str(Path(config["companion_font"]).resolve(strict=True)))
        capture(spec, Path(edition[side]).resolve(strict=True), Path(edition["disc"]).resolve(strict=True),
                Path(config["bank"]), dest, style, named, None, options=options)
        path, = dest.glob("*.json")
        meta, image = verify(path)
        pair.append((meta, image, path.with_suffix(".png").relative_to(out).as_posix()))
    (a, old, left), (b, new, right) = pair
    for key in ("case", "frame", "seed", "card", "style", "font_size", "named", "dimensions", "bank", "language"):
        if a[key] != b[key]:
            raise ValueError(f"{folder.name}: mismatched {key}")
    if a["player"] == b["player"]:
        raise ValueError(f"{lang}: both players are identical")
    diff = ImageChops.difference(old, new)
    bounds = diff.getbbox()
    if bounds:
        diff.save(folder / "diff.png")
    return dict(id=folder.name, group=group, language=lang, scene=scene, style=style, size=size,
                named=named, frame=a["frame"], baseline=left, candidate=right,
                before=a["image"], after=b["image"], bounds=bounds)


def report(out, rows):
    (out / "pairs.json").write_text(json.dumps(rows, indent=2) + "\n")
    with (out / "review.tsv").open("x", newline="") as f:
        writer = csv.writer(f, delimiter="\t")
        writer.writerow(["case", "frame", "pixels", "review", "notes"])
        for row in rows:
            writer.writerow([row["id"], row["frame"], "changed" if row["bounds"] else "same", "pending", ""])
    cards = []
    for r in sorted(rows, key=lambda row: not row["bounds"]):
        change = f'<a href="{r["id"]}/diff.png">Pixel difference</a>' if r["bounds"] else "Same pixels"
        cards.append(f'<h2>{r["id"]} · frame {r["frame"]} · {change}</h2><div>' +
                     "".join(f'<a href="{r[k]}"><img loading="lazy" src="{r[k]}" alt="{k}"></a>'
                             for k in ("baseline", "candidate")) + "</div>")
    changed = sum(bool(r["bounds"]) for r in rows)
    (out / "index.html").write_text(f"""<!doctype html><meta charset="utf-8"><title>Typography sample</title>
<style>body{{background:#151c23;color:white;font:16px system-ui;margin:2%}}a{{color:#87edce}}
h2{{font-size:16px;margin-top:2em}}div{{display:grid;grid-template-columns:1fr 1fr;gap:8px}}img{{width:100%}}</style>
<h1>{len(rows)} pairs · {changed} changed</h1>
<p>Baseline on the left, candidate on the right. Click an image to inspect at full size.
Review every pair for overlap, clipping, missing glyphs and speaker attribution.
Record decisions in <a href="review.tsv">review.tsv</a>.</p>""" + "\n".join(cards))


def coverage(directories):
    """Count distinct candidate pictures, keeping pinned regressions separate."""
    seen, cells, passed, pending, failures = set(), set(), set(), [], []
    duplicates, scenes, toggles = [], set(), set()
    players = {}
    for out in directories:
        plan_rows = json.loads((out / "plan.json").read_text())
        rows = json.loads((out / "pairs.json").read_text())
        with (out / "review.tsv").open(newline="") as f:
            reviews = list(csv.DictReader(f, delimiter="\t"))
        by_id = {row["case"]: row for row in reviews}
        ids = [case_id(item) for item in plan_rows]
        if (not ids or ids != [r["id"] for r in rows] or len(ids) != len(set(ids))
                or len(ids) != len(reviews) or set(ids) != set(by_id)):
            raise ValueError(f"Incomplete sample or review in {out}")
        for item, r in zip(plan_rows, rows):
            group, lang, scene, style, size, named = item
            key = r["id"]
            review = by_id[key]
            for side, field in (("baseline", "before"), ("candidate", "after")):
                if digest(out / r[side]) != r[field]:
                    raise ValueError(f"Changed capture in {out}: {key}")
                metadata = (out / r[side]).with_suffix(".json")
                info = json.loads(metadata.read_text())
                build = (info["player"], info["bank"], info["dimensions"])
                if players.setdefault((lang, side), build) != build:
                    raise ValueError(f"Changed player, bank or resolution for {lang}/{side}")
            if review["frame"] != str(r["frame"]):
                raise ValueError(f"Wrong review frame: {key}")
            if review["review"] == "pending":
                pending.append(key)
            elif review["review"] != "pass":
                failures.append(key)
            if group == "pinned" or review["review"] == "wrong-scene":
                continue
            if r["after"] in seen:
                duplicates.append(key)
                continue
            seen.add(r["after"])
            cell = lang, group, style, size
            cells.add(cell)
            scenes.add((lang, scene))
            toggles.add((*cell, named))
            if review["review"] == "pass":
                passed.add(cell)
    expected = {(l, g, f, s) for l in LANGUAGES for g in GROUPS for f, s in FACES}
    return dict(captured=len(cells), reviewed_pass=len(passed), total=len(expected),
                scenes=len(scenes), with_name_setting=len(toggles), total_with_name_setting=2 * len(expected),
                language_groups=len({(l, g) for l, g, _, _ in cells}),
                language_faces=len({(l, f, s) for l, _, f, s in cells}),
                pending=pending, failures=failures, duplicates=duplicates, missing=sorted(expected - cells))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path, nargs="?")
    parser.add_argument("--coverage", type=Path, nargs="+", help="Audit one or more completed rounds")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--rotation", type=int, default=0)
    parser.add_argument("--focus", action="store_true", help="Only the fixed regression cases")
    parser.add_argument("--plan", action="store_true", help="Check inputs without starting the players")
    args = parser.parse_args()
    if args.coverage:
        result = coverage(args.coverage)
        print(json.dumps(result, indent=2))
        return int(bool(result["pending"] or result["failures"] or result["duplicates"]))
    if not args.config:
        parser.error("Specify a local replay configuration")
    config = json.loads(args.config.read_text())
    items = list(plan(config, args.rotation, args.focus))
    if not items or len(set(items)) != len(items):
        parser.error("Empty or repeated samples")
    sources = set()
    for group, lang, scene, *_ in items:
        if not re.fullmatch(r"[A-Za-z0-9_-]+", scene):
            parser.error(f"Invalid scene ID {scene!r}")
        edition = config[lang]
        case = edition["cases"][scene]
        if group != "pinned":
            source = lang, Path(case["seed"]).resolve(), case["frame"], tuple(case.get("keys", []))
            if source in sources:
                parser.error(f"Repeated replay in {lang}/{group}")
            sources.add(source)
        paths = [config["bank"], edition["disc"], edition["baseline"], edition["candidate"], case["seed"]]
        if "companions" in edition:
            paths.extend([config["companion_font"], Path(edition["companions"]) / f"{lang}.bchat"])
        for path in paths:
            if not Path(path).is_file():
                parser.error(f"Missing {path}")
        if "card" in case and not Path(case["card"]).is_file():
            parser.error(f"Missing {case['card']}")
    if args.plan:
        print(json.dumps(items, indent=2))
        return
    if not args.out:
        parser.error("Specify a new --out directory")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    (out / "plan.json").write_text(json.dumps(items, indent=2) + "\n")
    report(out, [replay(config, item, out) for item in items])
    print(f"Captured {len(items)} pairs. Review {out / 'index.html'}")


if __name__ == "__main__":
    raise SystemExit(main())
