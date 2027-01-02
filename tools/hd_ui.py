"""Build platform-independent coverage masks from open fonts, without any game files."""

import argparse
import functools
import hashlib
import json
from pathlib import Path
import struct
import unicodedata
from PIL import Image, ImageDraw, ImageFont
from han_codec import HAN
import arabic
import korean
import bitmap_bank as dots
import companion_fonts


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
    if ascii and k.isdigit():
        step = 9.5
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
    assert im.getbbox(), k
    return im, step, int(not ascii)


@functools.lru_cache(None)
def face(family, weight):
    return ImageFont.truetype(
        family + "-" + weight + (".ttc" if "CJK" in family else ".ttf"), 280
    )


@functools.lru_cache(maxsize=512)
def square_cell(label):
    # One Japanese em retains small kana, punctuation, dakuten and the space
    # above a short horizontal stroke. Fitting each ink box loses those cues.
    font = face("NotoSansCJK", "Regular")
    side = round(font.size * 1.08)
    ink = Image.new("L", (side, side))
    top, bottom = font.getbbox("\u56fd", anchor="ms")[1::2]
    ImageDraw.Draw(ink).text((side / 2, (side - top - bottom) / 2), label,
                             font=font, anchor="ms", fill=255)
    return ink.resize((128, 128), Image.Resampling.LANCZOS)


def menu_cell(label, narrow):
    # The English patch places two letters in one full-width menu cell.
    # Center on the 8-unit advance and keep descenders below the baseline.
    font = face("NotoSansMono" if narrow else "NotoSans", "Regular")
    ink = Image.new("L", (340 if narrow else 312, 360))
    ImageDraw.Draw(ink).text((91 if narrow else 156, 278), label, font=font, anchor="ms", fill=255)
    return ink.resize((128, 128), Image.Resampling.LANCZOS)


def cell(label, code, lang, group):
    if 0x1005 <= code <= 0x100C:
        ink = symbol(code)
    else:
        weight = "Medium" if lang == "en" and group == 32 else "Regular"
        family = "NotoSansCJK"
        if label.isascii() or (lang == "en" and label in (*SPANISH.values(), *ITALIAN.values())):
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


# Localized PC commands use the same faces as the game. Separate BFT
# ranges keep these labels independent of the original disc encodings.
COMMANDS = (
    ('Resume adventure', '\u7ee7\u7eed\u5192\u9669', '\u524d\u56de\u306e\u7d9a\u304d\u304b\u3089'),
    ('Choose a log', '\u9009\u62e9\u5192\u9669\u4e4b\u4e66', '\u5192\u967a\u306e\u66f8\u3092\u9078\u3076'),
    ('New adventure', '\u5236\u4f5c\u5192\u9669\u4e4b\u4e66', '\u5192\u967a\u306e\u66f8\u3092\u3064\u304f\u308b'),
    ('Manage logs', '\u6574\u7406\u5192\u9669\u4e4b\u4e66', '\u5192\u967a\u306e\u66f8\u3092\u6574\u7406\u3059\u308b'),
    ('Settings', '\u6e38\u620f\u8bbe\u7f6e', '\u30b2\u30fc\u30e0\u306e\u8a2d\u5b9a'),
    ('Quit game', '\u7ed3\u675f\u6e38\u620f', '\u30b2\u30fc\u30e0\u3092\u304a\u308f\u308b'),
    ('Loading...', '\u6b63\u5728\u8bfb\u53d6\u2026', '\u30ed\u30fc\u30c9\u4e2d\u2026'),
    ('Saving...', '\u6b63\u5728\u4fdd\u5b58\u2026', '\u30bb\u30fc\u30d6\u4e2d\u2026'),
    ('Delete an adventure log', '\u5220\u9664\u5192\u9669\u4e4b\u4e66', '\u5192\u967a\u306e\u66f8\u3092\u6d88\u3059'),
    ('No free space', '\u6ca1\u6709\u7a7a\u4f4d', '\u7a7a\u304d\u304c\u3042\u308a\u307e\u305b\u3093'),
    ('Backup failed. Nothing deleted.', '\u5907\u4efd\u5931\u8d25\uff0c\u672a\u5220\u9664\u3002', '\u30d0\u30c3\u30af\u30a2\u30c3\u30d7\u5931\u6557\u3002\u524a\u9664\u3092\u4e2d\u6b62\u3057\u307e\u3057\u305f\u3002'),
    ('Name your hero', '\u4e3a\u4e3b\u89d2\u8d77\u540d', '\u4e3b\u4eba\u516c\u306e\u540d\u524d'),
    ('Select a save destination', '\u9009\u62e9\u4fdd\u5b58\u4f4d\u7f6e', '\u30bb\u30fc\u30d6\u5148\u3092\u9078\u3076'),
    ('Reading adventure logs...', '\u6b63\u5728\u8bfb\u53d6\u5192\u9669\u4e4b\u4e66\u2026', '\u5192\u967a\u306e\u66f8\u3092\u78ba\u8a8d\u4e2d\u2026'),
    ('No adventure logs', '\u5c1a\u65e0\u5192\u9669\u4e4b\u4e66', '\u5192\u967a\u306e\u66f8\u304c\u3042\u308a\u307e\u305b\u3093'),
    ('Cannot read save data', '\u65e0\u6cd5\u8bfb\u53d6\u5b58\u6863', '\u30bb\u30fc\u30d6\u30c7\u30fc\u30bf\u3092\u8aad\u307f\u8fbc\u3081\u307e\u305b\u3093'),
    ('Deleting...', '\u6b63\u5728\u5220\u9664\u2026', '\u524a\u9664\u4e2d\u2026'),
    ('Adventure log saved', '\u5192\u9669\u4e4b\u4e66\u5df2\u4fdd\u5b58', '\u30bb\u30fc\u30d6\u3057\u307e\u3057\u305f'),
    ('Adventure log deleted', '\u5df2\u5220\u9664\u5192\u9669\u4e4b\u4e66', '\u5192\u967a\u306e\u66f8\u3092\u6d88\u3057\u307e\u3057\u305f'),
    ('Continue from log ', '\u7ee7\u7eed\u5192\u9669\u4e4b\u4e66 ', '\u5192\u967a\u306e\u66f8 '),
    ('0123456789', '0123456789', '0123456789'),
    ('Which adventure will you continue?', '\u8981\u4ece\u54ea\u672c\u5192\u9669\u4e4b\u4e66\u7ee7\u7eed\u5462\uff1f', '\u3069\u306e\u5192\u967a\u306e\u66f8\u3067\u3000\u5192\u967a\u3092\u3057\u307e\u3059\u304b\uff1f'),
    ('Which adventure log will you erase?', '\u8981\u5220\u9664\u54ea\u672c\u5192\u9669\u4e4b\u4e66\u5462\uff1f', '\u3069\u306e\u5192\u967a\u306e\u66f8\u3092\u3000\u6d88\u3057\u307e\u3059\u304b\uff1f'),
)


# The Spanish patch reassigns 16 single-byte cells in both text tables.
SPANISH = dict(zip([*range(0xb1, 0xbf), 0xc0, 0xc1],
                    "\u00e1\u00e9\u00ed\u00f3\u00fa\u00f1\u00fc\u00bf\u00a1"
                    "\u00c1\u00c9\u00cd\u00d3\u00da\u00d1\u00dc", strict=True))
# The Italian v1.3 disc uses different cells from the Spanish patch.
ITALIAN = dict(zip([*range(0x82da, 0x82ec), 0x82ed, 0x82f0, 0x82f1],
                   "ú♪àèéìòùÀÈÉÌÒÙ¡¿ñíáóê", strict=True))
SPANISH_COMMANDS = (
    "Continuar aventura", "Elegir partida", "Nueva aventura", "Gestionar partidas",
    "Ajustes", "Salir del juego", "Cargando...", "Guardando...", "Borrar una aventura",
    "No hay espacio", "Error de copia. No se ha borrado nada.", "Nombre del h\u00e9roe",
    "Elige d\u00f3nde guardar", "Leyendo partidas...", "No hay partidas", "Error de lectura",
    "Borrando...", "Partida guardada", "Partida borrada", "Continuar la partida ", "0123456789",
    "\u00bfQu\u00e9 aventura quieres continuar?", "\u00bfQu\u00e9 partida quieres borrar?",
)


def menu_labels():
    for texts, *labels in zip(COMMANDS, arabic.COMMANDS, SPANISH_COMMANDS, korean.COMMANDS, strict=True):
        yield (*texts, *labels)
    alphabet = "".join(map(chr, range(32, 127)))
    yield (alphabet,) * 6
    path = Path(__file__).resolve().parents[1] / "pc/words.hpp"
    for line in path.read_text(encoding="ascii").splitlines():
        if line.startswith("BIANCA_LABEL("):
            row = json.loads("[" + line.split(",", 1)[1][:-1] + "]")
            if len(row) != 4 or not all(0 < len(s) < 128 for s in row):
                raise ValueError(line)
            key = line.split("(", 1)[1].split(",", 1)[0]
            yield (*row[:3], arabic.SETTINGS[key], row[3], korean.SETTINGS[key])


def button_masks():
    # ASCII uses its own value. Extended labels are shared with the input mapper.
    caps = {n: chr(n) for n in range(33, 127)}
    header = Path(__file__).resolve().parents[1] / "pc/prompts.hpp"
    for line in header.read_text(encoding="ascii").splitlines():
        if line.startswith("PROMPT_KEY("):
            index, _, label = json.loads("[" + line[11:-1] + "]")
            caps[index] = label
    for i in range(1, 25):
        caps[200 + i] = f"F{i}"
    caps.update(enumerate(["A", "B", "X", "Y", "LB", "RB"], 256))
    font = face("NotoSans", "Medium")
    # Alternative PlayStation assignments and the title shortcut.
    caps.update(enumerate(["L1", "R1", "Back", "Guide", "Start", "LS", "RS", "Up", "Dn", "Lt", "Rt",
                           "LX-", "LX+", "LY-", "LY+", "RX-", "RX+", "RY-", "RY+", "LT", "RT"], 266))
    for code in (262, 263, 264, 265):
        ink = Image.new("L", (512, 512))
        draw = ImageDraw.Draw(ink)
        if code == 262:
            draw.line((80, 80, 432, 432), fill=255, width=52)
            draw.line((80, 432, 432, 80), fill=255, width=52)
        elif code == 263:
            draw.ellipse((40, 40, 472, 472), outline=255, width=47)
        elif code == 265:
            draw.rectangle((66, 66, 446, 446), outline=255, width=46)
        else:
            draw.polygon([(256, 32), (501, 454), (11, 454)], outline=255, width=43)
        yield (10 << 16) | code, ink.resize((128, 128), Image.Resampling.LANCZOS), 16
    for code, label in caps.items():
        # An opaque light key face and cut-out legend use the message window's
        # own tint, shadow and fade. Console face buttons have a round rim.
        ink = Image.new("L", (512, 512))
        draw = ImageDraw.Draw(ink)
        if 256 <= code < 260:
            draw.ellipse((7, 7, 505, 505), fill=166)
            draw.ellipse((11, 7, 501, 471), fill=255)
        else:
            draw.rounded_rectangle((8, 38, 504, 474), radius=82, fill=166)
            draw.rounded_rectangle((11, 38, 501, 440), radius=82, fill=255)
        x0, y0, x1, y1 = font.getbbox(label)
        if x1 <= x0 or y1 <= y0:
            continue
        glyph = Image.new("L", (x1 - x0, y1 - y0))
        ImageDraw.Draw(glyph).text((-x0, -y0), label, font=font, fill=255)
        height = 274 if len(label) == 1 else 237
        width = min(408, round(height * glyph.width / glyph.height))
        ink.paste(0, ((512 - width) // 2, (478 - height) // 2),
                  glyph.resize((width, height), Image.Resampling.LANCZOS))
        yield (10 << 16) | code, ink.resize((128, 128), Image.Resampling.LANCZOS), 16


def english_dialogue():
    # Leave room for overhangs and descenders. Each cell spans 1.125 em
    # with the pen centred on its advance, not its ink bounding box.
    font = face("NotoSans", "Medium")
    side = round(font.size * 1.125)
    for code, text in [*characters("en"), *((0x10000 + k, v) for k, v in SPANISH.items()),
                       *((0x20000 + k, v) for k, v in ITALIAN.items())]:
        char = text if code > 65535 else glyph("en", code, text, 32)
        if len(char) != 1 or not (code > 65535 or char.isascii() or char in "\u2018\u2019\u201c\u201d\u2026") or not char.strip():
            continue
        mask = Image.new("L", (side, side))
        ImageDraw.Draw(mask).text(
            (side / 2, side / 2 + font.size * 0.28), char, font=font, anchor="ms", fill=255
        )
        advance = font.getlength(char) * 16 / font.size
        key = ((19 if code >= 0x20000 else 16 if code > 65535 else 12) << 16) | (code & 65535)
        yield key, mask.resize((128, 128), Image.Resampling.LANCZOS), advance, char


def command_glyphs():
    yield from english_dialogue()
    for code, char in ITALIAN.items():
        for style, group in ((17, 32), (18, 48)):
            ink = menu_cell(char, True) if group == 48 else cell(char, code, "en", group)
            yield (style << 16) | code, ink, 15.25, char
    for code, char in SPANISH.items():
        for style, group in ((14, 32), (15, 48)):
            ink = menu_cell(char, True) if group == 48 else cell(char, code, "en", group)
            yield (style << 16) | code, ink, 15.25, char
    labels = list(menu_labels())
    for source in (button_masks(), arabic.command_masks(texts[3] for texts in labels), arabic.game_masks()):
        for key, ink, advance in source:
            yield key, ink, advance, ""
    for key, ink, advance in arabic.numeric_masks():
        code = key & 65535
        char = "Lv" if code == 0x1004 else code.to_bytes(2, "big").decode("cp932")
        yield key, ink, advance, unicodedata.normalize("NFKC", char)
    for language in (0, 1, 2, 4, 5):
        latin = language in (0, 4)
        font = face("NotoSans", "Medium") if latin else rounded if language == 1 else face("NotoSansCJK", "Regular")
        height = int(font.size * 1.12)
        middle = font.getbbox("H" if latin else chr(0x56FD))
        y = (height - middle[1] - middle[3]) // 2
        for row, texts in enumerate(labels):
            for i, char in enumerate(texts[language]):
                ink = Image.new("L", (height, height))
                ImageDraw.Draw(ink).text((0, y), char, font=font, fill=255)
                advance = font.getlength(char)
                if latin and row != len(COMMANDS) and char.isalpha():
                    # Static labels can use pair kerning. Keep the dynamic
                    # alphabet and numeric columns independently indexable.
                    following = texts[language][i+1:i+2]
                    if following.isalpha():
                        advance = font.getlength(char + following) - font.getlength(following)
                advance = min(18, max(2, 16 * advance / height))
                key = ({4: 13, 5: 22}.get(language, 4 + language) << 16) | (128 * row + i)
                mask = ink.resize((128, 128), Image.Resampling.LANCZOS)
                yield key, mask, advance, char
                if language == 0 and texts[3].isascii():
                    if texts[3] != texts[0]:
                        raise ValueError("Shared ASCII labels must match English")
                    yield key + (3 << 16), mask, advance, char


def build(output, font):
    global rounded, base, cen
    arabic.require_shaping()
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
    # HD masks are shared by content. A bitmap is addressed independently
    # by the original mapping ID, including aliases with identical HD ink.
    ids, rows, bank = {}, [], dots.Bank()
    forms = dict(arabic.forms())
    labels = list(menu_labels())
    chunks = {}
    for key, _, _ in arabic.command_masks(t[3] for t in labels):
        row = (key & 65535) // 128
        chunks[row] = chunks.get(row, 0) + 1
    arabic_tiles = {row: list(dots.command_tiles(labels[row][3], n)) for row, n in chunks.items()}
    with output.open("wb") as f:
        f.write(b"BFT2" + bytes(8))

        def add(key, ink, step, flag, label):
            raw = ink.tobytes()
            digest = hashlib.sha256(raw).digest()
            if digest not in ids:
                ids[digest] = len(ids)
                f.write(raw)
            rows.append(struct.pack("<IIfI", key, ids[digest], step, flag))
            group, code = key >> 16, key & 65535
            # Pictograms and button frames have no text alternative.
            if group == 10 or (group <= 3 and 0x1005 <= code <= 0x100c):
                return
            if group == 7 and code // 128 in arabic_tiles:
                grid, advance = arabic_tiles[code // 128][code % 128]
            else:
                if group == 11:
                    label, role = forms[code], "arabic"
                elif group == 9:
                    role = "number"
                elif group in (12, 16, 19):
                    role = "dialogue"
                elif group in korean.CELLS and flag & 2:
                    role = "syllable" if group == 20 else "compact"
                elif group in (4, 5, 6, 7, 13, 22):
                    role = "command"
                elif (group == 2 and flag & 2) or group in (15, 18):
                    role = "narrow"
                elif not flag & 2 and group != 9:
                    role = "crop"
                else:
                    role = "cell"
                grid, advance = dots.bitmap(label, role, group in (0, 1, 2, 6))
                if not grid.getbbox() and label.strip():
                    raise ValueError(f"Empty bitmap for {key:x} {label!r}")
            bank.put(key, grid, advance)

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
                elif len(k) == 1 and ("\u3000" <= k <= "\u30ff" or "\u4e00" <= k <= "\u9fff"):
                    ink, flag = square_cell(k), 2
                elif len(k) == 1 and k.isascii() and (
                    (lang == "en" and group == 48 and k.isalnum()) or
                    (lang == "ja" and 0x824F <= code <= 0x8258)
                ):
                    ink, flag = menu_cell(k, lang == "en"), 2
                else:
                    ink = cell(k, code, lang, group)
                    if ink is None:
                        continue
                add(code + (style << 16), ink, step, flag, k)
        for key, ink, advance, label in command_glyphs():
            add(key, ink, advance, 0, label)
        for key, ink, flag, label in korean.game_cells():
            add(key, ink, 15.25, flag, label)
        chars, _, clusters = companion_fonts.repertoire()
        for code in sorted(chars):
            ch = clusters.get(code, chr(code))
            grid, advance = dots.bitmap(ch, "chat")
            if not ch.isspace() and not grid.getbbox():
                raise ValueError(f"Empty companion glyph {code:x}")
            bank.put(dots.CHAT | code, grid, advance)
            if 0x3000 <= code <= 0x9fff or 0xf900 <= code <= 0xfaff:
                bank.put(dots.JAPANESE | code, *dots.bitmap(ch, "chat", True))
        if len(ids) > 32768 or len(rows) > 65536:
            raise ValueError("Font bank exceeds the player limits")
        f.write(b"".join(rows))
        bank.write(f)
        f.seek(4)
        f.write(struct.pack("<II", len(ids), len(rows)))
    print("Open font masks:", len(ids), "mappings:", len(rows))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("face", type=Path)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    build(args.output, args.face)
