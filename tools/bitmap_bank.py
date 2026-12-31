"""Build the packed native-grid section of BFT2. No game files are inputs."""

from functools import lru_cache
from pathlib import Path
import hashlib
import struct
import unicodedata as ud

from PIL import Image, ImageFont
import ds_font

SOURCES = {
    "unifont.otf": "88d0a14d4aa9a96419720b39ba5da921a59560d76d4ec7d523acc06ed85cd3c2",
    "unifont_jp.otf": "b411e78488d861f6b41fba514381123abb01ba7adeac8d0df8801a61891a14d3",
}
CHAT = 0x40000000
JAPANESE = 0x50000000


@lru_cache(None)
def face(jp):
    name = "unifont_jp.otf" if jp else "unifont.otf"
    font = ImageFont.truetype(name, 16, layout_engine=ImageFont.Layout.BASIC)
    if hashlib.sha256(Path(font.path).read_bytes()).hexdigest() != SOURCES[name]:
        raise ValueError(f"Expected GNU Unifont 18.0.01 ({name})")
    return font


@lru_cache(32768)
def cell(ch, jp=False):
    font = face(jp)
    mask = font.getmask(ch)
    x, y, _, _ = font.getbbox(ch)
    grid = Image.new("L", (int(font.getlength(ch)) or max(mask.size[0], 8), 16))
    if mask.size[0] and mask.size[1]:
        grid.paste(Image.frombytes("L", mask.size, bytes(mask)), (max(0, x), y))
    if any(value not in (0, 255) for _, value in grid.getcolors()):
        raise ValueError(f"Non-bitmap source for {ch!r}")
    return grid


def visual(text):
    from bidi.algorithm import get_display

    return get_display(shaper().reshape(text), base_dir="R")


@lru_cache(None)
def shaper():
    from arabic_reshaper import ArabicReshaper

    return ArabicReshaper(configuration={"delete_harakat": False, "shift_harakat_position": True})


def joined(text, shaped=False):
    # Game cells already have contextual forms. Logical labels are shaped
    # once as complete lines, keeping numbers and punctuation in visual order.
    if not shaped:
        text = visual(text)
    pen, ink = 0, Image.new("L", (max(1, len(text)) * 20, 16))
    for c in text:
        if c == "\u200d":
            continue
        tile = cell(c)
        if ud.combining(c):
            ink.paste(255, (max(0, pen - 8), 0), tile)
            continue
        if c.isspace():
            pen += 4
            continue
        box = tile.getbbox()
        if not box:
            raise ValueError(f"Empty Arabic glyph {ord(c):04x}")
        form = ud.name(c, "")
        left = "INITIAL FORM" in form or "MEDIAL FORM" in form
        right = "FINAL FORM" in form or "MEDIAL FORM" in form
        x0, x1 = box[0], box[2]
        if not left:
            pen += 1
        ink.paste(tile.crop((x0, 0, x1, 16)), (pen, 0))
        pen += x1 - x0
        if not right:
            pen += 1
    return ink.crop((0, 0, max(1, pen), 16))


def command_tiles(label, count):
    line = joined(label)
    # Preserve the indexed command rows while giving DS its own advances.
    for i in range(count):
        lo, hi = round(i * line.width / count), round((i + 1) * line.width / count)
        step = max(2, hi - lo)
        tile = Image.new("L", (max(16, step), 16))
        tile.paste(line.crop((lo, 0, hi, 16)))
        yield tile, min(step, 16)


def bitmap(label, role, jp=False):
    small = role not in ("dialogue", "chat")
    if len(label) == 1 and not label.isspace() and ds_font.points(label, small):
        em = 12 if small else 14
        width, points = ds_font.points(label, small)
        # A half-cell grid preserves centring of odd widths.
        grid = Image.new("L", (em * 2, em * 2))
        left = 2 if role == "command" else 3 if role == "chat" else em - width
        if role == "narrow":
            left -= 6
        for x, y in points:
            l, t = left + x * 2, (y + 3) * 2
            grid.paste(255, (l, t, l + 2, t + 2))
        if role == "crop":
            grid = grid.crop(grid.getbbox())
        if role == "number":
            # Tabular sprites already have a narrow horizontal advance.
            grid = grid.crop((em - 6, 0, em + 6, em * 2))
        return grid, (width + 1) * (18 if role == "dialogue" else 16) / em
    if role == "arabic":
        g = joined(label, len(label) == 1)
        # The game uses an extended sprite with the pen boundary at 1/1.26.
        side = max(1, round(g.width * 1.26))
        tile = Image.new("L", (side, 16))
        tile.paste(g)
        if any(s in ud.name(label[-1], "") for s in ("FINAL FORM", "MEDIAL FORM")) or label.startswith(
            "\u200d"
        ):
            tile.paste(
                g.crop((g.width - 1, 0, g.width, 16)).resize((side - g.width, 16), Image.Resampling.NEAREST),
                (g.width, 0),
            )
        return tile, 16 * g.width / side
    if len(label) > 1 and any(0x600 <= ord(c) < 0x700 for c in label):
        g = joined(label)
    else:
        tiles = [cell(c, jp) for c in label]
        g = Image.new("L", (sum(t.width for t in tiles), 16))
        x = 0
        for tile in tiles:
            g.paste(tile, (x, 0))
            x += tile.width
    if role in ("chat", "command"):
        padded = Image.new("L", (max(18, g.width + 2), 18))
        padded.paste(g, (1, 1))
        return padded, min(16, (g.width + 1) * 16 / 18)
    if role in ("syllable", "compact"):
        # Match the pen of the Korean sprites. One dialogue step is 19 of 21
        # units, a menu step is one unit wider than its sprite.
        padded = Image.new("L", (18 if role == "syllable" else 16, 18))
        padded.paste(g, (0, 1))
        return padded, 16
    if role == "cell" and g.width == 16:
        padded = Image.new("L", (18, 18))
        padded.paste(g, (1, 1))
        return padded, 16
    if role == "crop" and g.getbbox():
        g = g.crop(g.getbbox())
    return g, 16


class Bank:
    def __init__(self):
        self.entries = {}
        self.images = {}
        self.data = bytearray()

    def put(self, key, grid, advance):
        if key in self.entries:
            raise ValueError(f"Duplicate dot record {key:x}")
        w, h = grid.size
        if not 0 < w <= 128 or not 0 < h <= 128 or not 0 < advance <= 32:
            raise ValueError((key, grid.size, advance))
        bits = grid.convert("1", dither=Image.Dither.NONE).tobytes()
        image = (w, h, bits)
        if image not in self.images:
            self.images[image] = len(self.data)
            self.data.extend(bits)
        self.entries[key] = struct.pack("<IIfHH", key, self.images[image], advance, w, h)

    def write(self, f):
        f.write(struct.pack("<II", len(self.entries), len(self.data)))
        f.writelines(self.entries.values())
        f.write(self.data)
        print(
            "Bitmap mappings:", len(self.entries), "unique grids:", len(self.images), "bytes:", len(self.data)
        )
