"""Build platform-independent coverage masks from open fonts, without any game files."""

import argparse
import functools
import hashlib
from pathlib import Path
import struct
import unicodedata
from PIL import Image, ImageDraw, ImageFont
from han_codec import HAN


def symbol(code):
    m = Image.new("L", (400, 400))
    d = ImageDraw.Draw(m)
    if code in (0x1005, 0x1006, 0x1007):
        d.polygon(
            [
                (8, 192),
                (200, 5),
                (392, 192),
                (280, 192),
                (280, 398),
                (120, 398),
                (120, 192),
            ],
            fill=255,
        )
        return m.rotate({0x1005: 0, 0x1006: 180, 0x1007: 270}[code])
    if code == 0x1008:
        d.polygon([(0, 0), (400, 200), (0, 400)], fill=255)
    if code == 0x1009:
        d.rectangle((170, 0, 230, 400), 255)
        d.rectangle((0, 117, 400, 173), 255)
    if code == 0x100A:
        d.ellipse((0, 0, 399, 399), 255)
        for x, y, r in [(108, 190, 62), (293, 190, 62), (200, 310, 39)]:
            d.ellipse((x - r, y - r, x + r, y + r), 0)
    if code == 0x100B:
        for y in [40, 234]:
            d.line(
                [(19, y), (142, y + 114), (260, y), (382, y + 114)],
                255,
                width=74,
                joint="curve",
            )
    if code == 0x100C:
        d.ellipse((0, 0, 399, 399), outline=255, width=49)
        d.ellipse((132, 128, 268, 272), 255)
    return m


def glyph(l, n, c, t):
    if n == 0xA2:
        return "\u300c"
    if n == 0xA5:
        return "\u30fb"
    if 0x1001 <= n <= 0x100C:
        return (
            " ",
            "E",
            "Ex",
            "Lv",
            "\u2191",
            "\u2193",
            "\u2192",
            "\u25b6",
            "\u2020",
            "\u25ce",
            "\u2248",
            "\u2299",
        )[n - 0x1001]
    if l == "zh" and n in HAN:
        return chr(HAN[n])
    if l == "en":
        special = {0x8392: "\u2019", 0x82C0: "*", 0x8141: ",", 0x8341: "{", 0x814F: "^"}
        if n in special:
            return special[n]
        if t == 48:
            special = {
                0x82AD: "Lv",
                0x8176: '"',
                0x8340: "(",
                0x8342: ")",
                0x8344: "*",
                0x8346: "+",
                0x8348: ",",
                0x8383: "-",
                0x8385: ".",
                0x8387: "/",
                0x7C: "\u25b6",
            }
            if n in special:
                return special[n]
    if c in "\u300c\u300d\u3002\u3001\uff0a\uff0c\uff1b\u300a\u300b\u3014\u3015":
        return c
    return unicodedata.normalize("NFKC", c)


def box(c):
    im = Image.new("L", (1060, 720))
    ImageDraw.Draw(im).text((90, 540), c, anchor="ls", font=rounded, fill=255)
    return im.getbbox()


def proportional(k):
    step = 15.25
    lo, top, hi, bot = box(k)
    ascii = k.isascii()
    centered = (
        k
        not in "\uff0c\uff1b\u3002\u3001\u3014\u3015\u300c\u300d\u300a\u300b\u2018\u2019\u201c\u201d"
    )
    x = (lo + hi) / 2 if centered else 290
    y = base if ascii else cen
    ww, hh = 120, 124
    if k == "\u3002":
        ww = 115
    if k in ("Lv", "Ex"):
        ww = min(ww, round(400 * 108 / (hi - lo)))
    if k in ["...", "."]:
        y = base
    scale = min(1.0, 288 / cap_height) if ascii else 1.0
    # Keep marks in a shared CJK em. Protect unusually tall tails from the cell boundary.
    if k not in "()PS2":
        scale = min(
            scale,
            60 * 400 / (ww * max(hi - x, x - lo)),
            60 * 400 / (hh * max(y - top, bot - y)),
        )
    if ascii and len(k) == 1:
        step = min(step, (hi - lo) / 400 * 14.65 * scale + (4.8 if k in "()" else 1.42))
    if k in "\uff0c\uff1b\u3002\u3001":
        step = 15.25
    w = round(64 * 400 / (ww * scale))
    h = round(64 * 400 / (hh * scale))
    img = Image.new("L", (720, 720))
    ImageDraw.Draw(img).text(
        (360 + 90 - x, 360 + 540 - y), k, font=rounded, anchor="ls", fill=255
    )
    im = img.crop((360 - w, 360 - h, 360 + w, 360 + h)).resize(
        (128, 128), Image.Resampling.LANCZOS
    )
    assert im.getbbox(), (j, k)
    return im, step, int(not ascii)


@functools.lru_cache(None)
def face(family, weight):
    return ImageFont.truetype(
        family + "-" + weight + (".ttc" if "CJK" in family else ".ttf"), 280
    )


def cell(label, code, lang, group):
    if 0x1005 <= code <= 0x100C:
        ink = symbol(code)
    else:
        weight = "Medium" if lang == "en" and group == 32 else "Regular"
        family = "NotoSansCJK"
        if label.isascii():
            family = "NotoSansMono" if lang == "en" and group == 48 else "NotoSans"
        ink = Image.new("L", (800, 540))
        ImageDraw.Draw(ink).text(
            (10, 10), label, font=face(family, weight), anchor="lt", fill=255
        )
    if not ink.getbbox():
        return None
    return ink.crop(ink.getbbox()).resize((128, 128), Image.Resampling.LANCZOS)


def characters(lang):
    # Enumerate standard single-byte characters, punctuation, kana and JIS level one.
    for n in [*range(33, 127), 0xA2, 0xA5]:
        yield n, chr(n)
    for n in range(0x1002, 0x100D):
        yield n, ""
    for lead in [0x81, 0x82, 0x83, *range(0x88, 0x99), 0x9F, 0xE1, 0xE2, 0xE3]:
        for trail in range(0x40, 0xFD):
            key = lead * 256 + trail
            if lang == "zh" and key >= 0x8800 and key not in HAN:
                continue
            try:
                text = bytes([lead, trail]).decode("cp932")
            except UnicodeDecodeError:
                continue
            yield key, text


def build(output, font):
    global rounded, base, cen
    if (
        hashlib.sha256(font.read_bytes()).hexdigest()
        != "b2ec1727fbc04b70255db6cb71be0eca3b7a7167ef11655059c5576cc920143f"
    ):
        raise ValueError("Expected Resource Han Rounded CN Medium v0.990")
    rounded = ImageFont.truetype(str(font), 400)
    cap = box("H")
    global cap_height
    cap_height = cap[3] - cap[1]
    base = (cap[1] + cap[3]) / 2
    samples = [box(chr(c)) for c in (0x56FD, 0x9053, 0x5192, 0x8BF7, 0x64CD, 0x8BB0)]
    cen = (min(b[1] for b in samples) + max(b[3] for b in samples)) / 2
    # Three styles, plus the smaller English menus. Share identical masks.
    ids = {}
    rows = []
    with output.open("wb") as f:
        f.write(b"BFT1" + bytes(8))
        for style, (lang, group) in enumerate(
            [("ja", 32), ("en", 32), ("en", 48), ("zh", 48)]
        ):
            for code, text in characters(lang):
                k = glyph(lang, code, text, group)
                if not k.strip():
                    continue
                step, flag = 15.25, 0
                if lang == "zh" and not (0x1005 <= code <= 0x100C or code == 0x814B):
                    ink, step, flag = proportional(k)
                    flag |= 2
                else:
                    ink = cell(k, code, lang, group)
                    if ink is None:
                        continue
                raw = ink.tobytes()
                key = hashlib.sha256(raw).digest()
                if key not in ids:
                    ids[key] = len(ids)
                    f.write(raw)
                rows.append(
                    struct.pack("<IIfI", code + (style << 16), ids[key], step, flag)
                )
        f.write(b"".join(rows))
        f.seek(4)
        f.write(struct.pack("<II", len(ids), len(rows)))
    print("Open font masks:", len(ids), "mappings:", len(rows))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("face", type=Path)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    build(args.output, args.face)
