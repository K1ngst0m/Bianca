"""Build an offline typeface for the optional cartridge importer. No game input."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import argparse
import struct
import arabic
from han_codec import HAN
from hangul_codec import HANGUL


def face(pattern):
    return ImageFont.truetype(pattern, 46)


def repertoire():
    chars = set(range(32, 127)) | set(range(161, 256))
    for start, end in ((0x600, 0x6FF), (0x2010, 0x2040), (0x3000, 0x3100),
                       (0xFE70, 0xFEFC), (0x3220, 0x3229)):
        chars.update(range(start, end + 1))
    for codec in ("cp932", "gb2312"):
        for a in range(0x81, 0xff):
            for b in range(0x40, 0xff):
                try:
                    word = bytes((a, b)).decode(codec)
                except UnicodeDecodeError:
                    continue
                if len(word) == 1 and not 0xe000 <= ord(word) <= 0xf8ff:
                    chars.add(ord(word))
    # The Korean cartridge text uses more syllables than the PS2 patch.
    for a in range(0xb0, 0xc9):
        for b in range(0xa1, 0xff):
            word = bytes((a, b)).decode("euc_kr", "ignore")
            if word:
                chars.add(ord(word))
    chars.difference_update({0xad, 0x61c, 0x2028, 0x2029, *range(0x202a, 0x202f)})
    # Preserve compact name cells in each PS2 patch, including cells which
    # stand for multiple connected letters. The extra bitmap is open-font ink.
    aliases = [(1, key, value) for key, value in HAN.items()]
    aliases += [(3, key, ord(value)) for key, value in HANGUL.items()]
    clusters = {}
    for key, label in arabic.forms():
        if len(label) == 1:
            code = ord(label)
        else:
            code = 0xf0000 + key
            clusters[code] = label
        aliases.append((2, key, code))
    chars.update(value for _, _, value in aliases)
    return chars, aliases, clusters


def build(target):
    jp = face("NotoSansCJK-Regular.ttc")
    ar = face("NotoSansArabic-Medium.ttf")
    if "CJK" not in jp.getname()[0] or "Arabic" not in ar.getname()[0]:
        raise ValueError("Install Noto Sans CJK JP and Noto Sans Arabic")
    chars, aliases, clusters = repertoire()
    with target.open("wb") as out:
        out.write(struct.pack("<4sI", b"BCF2", len(chars)))
        for code in sorted(chars):
            ch = clusters.get(code, chr(code))
            font = ar if code in clusters or 0x600 <= code <= 0x6ff or 0xfe70 <= code <= 0xfefc else jp
            try:
                sjis = int.from_bytes(ch.encode("cp932"), "big") if len(ch) == 1 else 0
            except UnicodeEncodeError:
                sjis = 0
            advance = max(1, round(font.getlength(ch)))
            mask = Image.new("L", (max(56, advance + 6), 56))
            ImageDraw.Draw(mask).text((3, 44), ch, font=font, fill=255, anchor="ls")
            if mask.width > 56:
                mask = mask.resize((56, 56), Image.Resampling.LANCZOS)
            out.write(struct.pack("<IHH", code, sjis, min(50, advance)))
            out.write(mask.tobytes())
        out.write(struct.pack("<I", len(aliases)))
        for record in aliases:
            out.write(struct.pack("<HHI", *record))
    print("Companion font masks:", len(chars))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    build(parser.parse_args().output)
