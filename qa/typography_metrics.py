"""Measure the standard 1080p save panel and night dialogue replay fixtures."""

import argparse
import json
from pathlib import Path
from statistics import mean

from PIL import Image, ImageChops


def load(folder, stem):
    with Image.open(folder / (stem + ".png")) as shot:
        if shot.size != (1920, 1080):
            raise ValueError(f"{stem}: use a 1920 × 1080 wide capture")
        return shot.convert("RGB")


def profile(image, x, y, width):
    # Average across a straight section, avoiding text and the name tab.
    lines = [mean(sum(image.getpixel((i, j))) / 3 for i in range(x, x + width)) for j in range(y, y + 25)]
    return [round(v, 2) for v in lines]


def visible(image):
    r, g, b = image.split()
    return ImageChops.darker(ImageChops.darker(r, g), b).point(lambda v: 255 if v > 211 else 0)


def ink(image, rect):
    bounds = image.crop(rect).getbbox()
    if not bounds:
        raise ValueError(f"Expected text within {rect}")
    return tuple(rect[i % 2] + value for i, value in enumerate(bounds))


def measure(folder, inline, face):
    save = load(folder, "en-01-01-" + face + "on")
    scene = load(inline, "en-02-02-" + face)
    black = profile(save, 300, 35, 30)
    bright = profile(scene, 484, 748, 24)
    dark = profile(scene, 1040, 748, 24)
    result = dict(
        black=max(black),
        half_width=sum(y > max(black) / 2 for y in black),
        bright=max(bright[3:13]),
        dark=max(dark[3:13]),
        name_gaps={},
    )
    for lang in ("ja", "zh", "en", "ar"):
        image = visible(load(folder, lang + "-02-02-" + face + "on"))
        x0, x1 = (1330, 1580) if lang == "ar" else (330, 710)
        name = ink(image, (x0, 690, x1, 765))
        body = ink(image, (310, 777, 1610, 865))
        result["name_gaps"][lang] = body[1] - name[3]
        if lang == "ja":
            left = ink(image, (320, 790, 390, 850))
            right = ink(image, (390, 790, 453, 850))
            result["word_gap"] = right[0] - left[2]
    return result


def history_check(folder):
    # Exclude the moving field and history controls above the message panel.
    def text(mode):
        return visible(load(folder, "en-log-" + mode).crop((325, 690, 1540, 1025)))

    result = {}
    for original, current in (("hdon", "dson"), ("hd", "ds"), ("dson", "hdon")):
        direct = text(current)
        switched = text("switched-" + original)
        count = direct.histogram()[255]
        if count < 5000 or ImageChops.difference(direct, switched).getbbox():
            raise ValueError(f"History ink mismatch after {original} to {current}")
        result[f"{original} to {current}"] = count
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("directory", type=Path)
    ap.add_argument("--inline", type=Path, help="Directory of inline English captures for the exposed rim")
    ap.add_argument("--history", type=Path, help="Compare the English F10 night page across live switches")
    args = ap.parse_args()
    results = {style: measure(args.directory, args.inline or args.directory, style) for style in ("hd", "ds")}

    for style, row in results.items():
        # PS2 straight-edge reference, and approved half-cell spacing in 夜 こっそり.
        for key, target in [("black", 169), ("bright", 187.5), ("dark", 178.1)]:
            if abs(row[key] - target) > 3:
                raise ValueError(f"{style} {key}: rim profile changed")
        if row["half_width"] != 11 or not 25 <= row["word_gap"] <= 31:
            raise ValueError(f"{style}: check edge width and Japanese word gap")
        if not all(33 <= gap <= 53 for gap in row["name_gaps"].values()):
            raise ValueError(f"{style}: check vertical separation of name and dialogue")

    if args.history:
        results["history_pixels"] = history_check(args.history)
    print(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
