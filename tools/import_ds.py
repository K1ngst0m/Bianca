"""Build a private companion library from an owner-supplied cartridge dump."""
import argparse
from collections import defaultdict
import hashlib
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import unicodedata

DUMPS = {
    "c042d82f33e7b0a8a58f72ff8534a9444cee67bdbd383cf6c6b2942de46dd974": "US",
    "dc30e64bebbc1f79f71082508aed0b88a13de8c53637dbc92b08519f183c0a5d": "JP",
}
SIZE = 128 << 20
# Boarding, the interruption, both answers and the engagement.
GUEST = (184, 187, 201, 202, 203, 261, 264, 266, 267, 11426, 11428, 11429, 11430, 11432, 11434, 11435,
         11436, 11438, 11439, 11442, 11443, 11444, 11446, 11447, 11449,
         11450, 11451, 11453, 11454, 11456, 11458, 11459)
# Family pages have stable script keys. The two scripts omit different rows,
# so take only keys present in the player's selected language.
FAMILY = (
    (9370, 9380), (9820, 9899), (10110, 10119), (10322, 10390), (11413, 11423), (11460, 11499),
    (11645, 11650), (12024, 12025), (12337, 12339), (12590, 12594),
    (14780, 14799), (15080, 15110), (15224, 15246), (15894, 15980), (16260, 16268),
    (16540, 16598), (16883, 16932), (24244, 24244), (24330, 24404), (25866, 25900), (27070, 27079),
    (27163, 27172), (27330, 27391), (40000, 40240),
)
NAMES = ("000090", "001240", "001250", "001210", "001230", "001260", "000100")
read = struct.unpack_from


def cartridge(path):
    if path.suffix.lower() == ".7z":
        with subprocess.Popen(["7z", "e", "-so", str(path.resolve()), "*.nds"],
                              stdout=subprocess.PIPE) as process:
            data = process.stdout.read(SIZE + 1)
            process.stdout.close()
            if process.wait():
                raise ValueError("Extract one .nds file and use it directly")
    else:
        with path.open("rb") as stream:
            data = stream.read(SIZE + 1)
    version = DUMPS.get(hashlib.sha256(data).hexdigest())
    if not version:
        raise ValueError("Expected a supported, unmodified Japanese or US cartridge dump")
    return version, data


def inventory(data):
    # Walk the verified cartridge's filename table in memory. Never materialize paths.
    table, _, fat, _ = read("<4I", data, 64)
    files = {}

    def visit(index, prefix):
        offset, number = read("<IH", data, table + 8 * (index & 4095))
        at = table + offset
        while data[at]:
            code = data[at]
            size = code & 127
            key = prefix + data[at + 1:at + 1 + size].decode("cp932", "replace")
            at += 1 + size
            if code & 128:
                visit(read("<H", data, at)[0], key + "/")
                at += 2
            else:
                start, end = read("<II", data, fat + number * 8)
                files[key] = memoryview(data)[start:end]
                number += 1
    visit(0, "")
    return files


def unpack(block):
    magic, size, base, _, count, table, length, _ = read("<4s7I", block)
    if magic != b"MPT0" or size != len(block):
        raise ValueError("Bad message container")
    for i in range(count):
        key, n, page = read("<3H", block, table + i * 6)
        p = table + length + page * 4
        yield base + key, bytes(block[p:p+n])


def messages(files, lang):
    return {key: text.rstrip(b"\0").decode("utf8")
            for path, block in files.items() if path.startswith("data/MESS5/" + lang + "/")
            for key, text in unpack(block)}


def icon(block, index, side=48):
    # Icon rows are tiled. Entry 9999 is the common RGB555 palette.
    palette = read("<256H", block[9999])
    pixels = block[index]
    out = bytearray()
    for y in range(side):
        for x in range(side):
            i = pixels[(y // 8 * (side // 8) + x // 8) * 64 + (y % 8) * 8 + x % 8]
            out.extend(((palette[i] >> bit & 31) * 255 // 31 for bit in (0, 5, 10)))
            out.append(255 if i else 0)
    return out


def item_icons(files):
    # The 16-bit MPT word offset wraps at tile 256 in this dense bank.
    bank = files["data/G2D/ICON/item32.mpt"]
    count, table, length, size = read("<4I", bank, 16)
    if count != 337 or size != 336 * 1024 + 512 or table + length + size != len(bank):
        raise ValueError("Invalid icon bank")
    tiles = {i: bank[table + length + i * 1024:table + length + (i + 1) * 1024] for i in range(336)}
    tiles[9999] = bank[-512:]
    return b"B5ICON01" + b"".join(icon(tiles, i, 32) for i in range(264))


def inflate(src):
    # A3 scene dictionary. Only the Japanese reference image reaches this reader.
    if src[:6] != b"A3DATA":
        raise ValueError("Missing scene archive")
    size, = read("<I", src, 16)
    if size > 32 << 20:
        raise ValueError("Scene too large")
    out = bytearray(4096)
    at = 24
    while len(out) - 4096 < size:
        control = src[at]
        at += 1
        for i in range(8):
            if len(out) - 4096 >= size:
                break
            a = src[at]
            at += 1
            if control >> i & 1:
                out.append(a)
            else:
                b = src[at]
                at += 1
                delta = (len(out) - 18 - (a | (b & 240) << 4)) % 4096 or 4096
                for _ in range((b & 15) + 3):
                    out.append(out[-delta])
    return out[4096:]


def party_references(japanese, records):
    # Find the other sister's response to the same stimulus, at the
    # same location and time of day. A repeated generic greeting in
    # several towns must not select a different town's conversation.
    def clean(s):
        return re.sub(r"[^\u3041-\u3096\u30a1-\u30fa\u30fc\u4e00-\u9fa5]", "",
                      re.sub(r"@[^@]*@", "", s.split("\u300c")[-1]))

    blocks = defaultdict(lambda: (set(), set()))
    for r in records:
        if r[2] in (6, 7):
            key = r[:2] + r[3:5] + r[11:12]
            blocks[key][r[2] - 6].add((r[13], r[12]))
    pairs = defaultdict(set)
    for key, (left, right) in blocks.items():
        if not right:
            continue
        for pos, (_, old) in enumerate(sorted(left)):
            if len(right) == len(left):
                new = sorted(right)[pos][1]
            elif len(right) == 1:
                new = next(iter(right))[1]
            else:
                continue
            text = clean(japanese[old])
            if len(text) >= 3:
                pairs[(key[0], text)].add(new)

    def match(area, line):
        if "\u30d5\u30ed\u30fc\u30e9\u300c" not in line:
            return None
        candidates = pairs.get((area, clean(line)))
        if candidates and len(candidates) == 1:
            return next(iter(candidates))
        return None
    return match


def sentence(s):
    """Retain the full spoken line. Skip layout, speaker and name markers."""
    s = re.sub(r"%[a-z][0-9]{6}|@[a-z][0-9]?@?|@[^@\n]{1,5}@", "", s)
    return re.sub(r"[^\u3041-\u30ff\u4e00-\u9fa5]", "",
                  unicodedata.normalize("NFKC", s).split("\u300c")[-1])


def anchors(japanese, records):
    # The same greeting is repeated for different chapters. A global
    # uniqueness test loses those conversations. Resolve occurrences in
    # room order only when both editions have exactly the same count.
    by_room = defaultdict(set)
    directory = defaultdict(set)
    for k, text in japanese.items():
        if k < 500000 and len(key := sentence(text)) >= 5:
            directory[key].add(k)
    for row in records:
        k = row[11]
        if 0 < k < 500000 and k in japanese:
            by_room[row[0], sentence(japanese[k])].add(k)

    def match(area, lines):
        originals = defaultdict(set)
        for k, line in lines:
            originals[sentence(line)].add(k)
        for text, keys in originals.items():
            if not (ids := directory.get(text)):
                continue
            local = by_room.get((area, text))
            if len(ids) == 1 and len(text) >= 7:
                for key in sorted(keys):
                    yield area, key, next(iter(ids))
            elif local:
                if len(ids) == len(keys):
                    ordered = ids
                elif len(local) > 1 and len(local) == len(keys):
                    ordered = local
                elif len(local) == 1:
                    for key in sorted(keys):
                        yield area, key, next(iter(local))
                    continue
                else:
                    continue
                for key, target in zip(sorted(keys), sorted(ordered)):
                    if target in local:
                        yield area, key, target

    return match


def references(path, japanese, records):
    counterpart = party_references(japanese, records)
    match_room = anchors(japanese, records)
    with path.open("rb") as disc:
        if hashlib.file_digest(disc, "sha256").hexdigest() != (
                "d878416ff6f135de5ea98ef08f2b28e94f5705c75b86d2e1f360a2c86d1864a1"):
            raise ValueError("The optional context index needs the original Japanese PS2 ISO")
        pack = 629992 * 2048
        disc.seek(pack)
        count = read("<I", disc.read(2048), 16)[0]
        table = disc.read(count * 64)
        for i in range(count):
            raw, offset, size = read("<48sII", table, i * 64)
            match = re.fullmatch(rb"DATA/MAP/([a-zA-Z0-9]+)\.chaindata\.lz", raw.rstrip(b"\0"))
            if not match:
                continue
            disc.seek(pack + offset)
            scene = inflate(disc.read(size))
            p, n = read("<II", scene, 16 + 5 * 8)
            block = scene[p:p+n]
            if block[:4] != b"MSDA":
                continue
            spoken = []
            for j in range(read("<I", block, 8)[0]):
                key, _, pos = read("<3I", block, 16 + 12 * j)
                line = block[pos:block.find(0, pos)].decode("cp932", "replace")
                # High museum keys are visitors and the curator, not party
                # reactions. Classify by content before matching triggers.
                if key >= 500000 and (reply := counterpart(match[1], line)):
                    yield match[1], key, reply
                elif key < 500000 or key >= 900000:
                    spoken.append((key, line))
            yield from match_room(match[1], spoken)


def page(source):
    tag, _, body = source.removeprefix("@a").partition("@b")
    if not tag and "\u300c" in body:
        tag, body = body.split("\u300c", 1)
    def clean(text):
        for i, code in enumerate(NAMES):
            text = text.replace("%a" + code, chr(i + 1))
        text = re.sub(r"%A1260%X.*?%Z%B1260%X.*?%Z%C1260%X(.*?)%Z", r"\1", text)
        text = re.sub(r"%0|@c0@|[\u24d7-\u24db]", "", text)
        text = text.replace("\u24c6", "?").replace("\u24c7", "!").replace("\r", "")
        return re.sub(r"[ \t\n\u3000]+", " ", re.sub(r"\n\t", "", text)).strip(" ")
    return clean(tag), clean(body)


def family_page(source, japanese):
    # Only carry printable text and supported name tokens into the field
    # renderer. Remove cartridge pauses, alignment and the party-order fork.
    source = re.sub(r"%O0960%X(.*?)%Y.*?%Z", r"\1", source)
    source = re.sub(r"%[34]|\u3222", "", source)
    source = source.replace("%a000120", "%a000090")
    if japanese:
        # Kana readings where the original field font has no matching kanji.
        for a,b in (("\u81ea\u6162","\u3058\u307e\u3093"),("\u670d\u5f93","\u3075\u304f\u3058\u3085\u3046"),
                    ("\u5feb\u9069","\u304b\u3044\u3066\u304d"),
                    ("\u5c3d","\u3064"),("\u72ed","\u305b\u307e"),
                    ("\u72d9","\u306d\u3089"),):
            source = source.replace(a, b)
    else:
        source = "".join(c for c in unicodedata.normalize("NFD", source) if not unicodedata.combining(c))
    return page(source)


def wardrobe(files, lang):
    # Match the shared IDs before the missing hat. The carved figure
    # moved twice. Ignore keys, consumables and unowned equipment.
    raw = files["data/LEVELDATA/dq5ds_item_list.dat"]
    if read("<II", raw, 4) != (264, 44):
        raise ValueError("Unsupported article table")
    def row(index):
        return raw[20 + index * 44:20 + (index + 1) * 44]
    mask = bytearray(260)
    for index in [*range(1, 161), 225]:
        target = 227 if index == 225 else index + (index >= 144)
        mask[target] = int(bool(row(index)[36] & 16))
    yield bytes(mask)
    labels = dict(unpack(files[f"data/MENULIST/{lang}/b1000000.mpt"]))
    for i in (258, 259, 260, 261):
        parts = labels[1000000 + i].decode("utf8").split("@")
        key = "1" if lang == "JA" else "4"
        label = next(x[1:] for x in parts if x.startswith(key)).replace(";", "")
        if lang != "JA":
            label = label.capitalize()
        name = label.encode("cp932")
        cost, sell, _, power = read("<4H", row(i), 16)
        if not 0 < len(name) < 24 or not row(i)[36] & 16:
            raise ValueError("Missing equipment definition")
        yield struct.pack("<24s3H", name, cost, sell, power)


def write(out, files, lang, font_path, context):
    from PIL import Image, ImageDraw, ImageFont
    font = ImageFont.truetype(str(font_path), 46)
    def table(name):
        return files["data/LEVELDATA/dq5ds_" + name + ".dat"]
    levels = table("floor_list")
    areas = {i: text.split(b"\0")[0] for i, _, text in struct.iter_unpack("<HH12s", levels[20:])}
    areas.update({901: b"world", 902: b"fairy", 903: b"fairy", 904: b"dark"})
    strings = messages(files, lang)
    records = []
    for era, group in enumerate(("younen", "seinen", "sounen", "ending", "monster")):
        for row in struct.iter_unpack("<7I4H8B", table("partytalk_" + group)[20:]):
            trigger, message, index, a, b, c, priority, start, stop, floor, kind, test, test2, actor, arg, alt, *_ = row
            records.append((areas.get(floor, b""), era, actor, kind & 255, kind >> 8,
                            test, test2, arg, alt, start, stop, trigger, message, index, a, b, c, priority))
    refs = list(references(context, messages(files, "JA"), records)) if context else []
    family = {n for a, b in FAMILY for n in range(a, b + 1) if n in strings}
    # A topic owns a run of successive message keys up to the first
    # missing key or the start of another topic. Three speakers can
    # take turns within a run. Keep the original page breaks.
    heads = {r[12] for r in records}
    topics = set(heads)
    for first in heads:
        end = first + 1
        while end in strings and end not in heads:
            if end - first >= 12:
                raise ValueError("Invalid conversation boundary")
            topics.add(end)
            end += 1
    ids = sorted(topics.union(GUEST, family))
    pages = {k: family_page(strings[k], lang == "JA") if k in family else page(strings[k]) for k in ids}
    alphabet = set("".join(a + b for a, b in pages.values()))
    alphabet.update(chr(i) for i in range(32, 127))
    alphabet.update(chr(i) for i in range(0x3041, 0x3100))
    alphabet.update("\u306f\u3044\u3044\u3044\u3048\u5de6\u8a71\u76f8\u624b\u9078\u82b1\u5ac1\u5909\u66f4")
    alphabet = sorted(ch for ch in alphabet if ord(ch) >= 32)
    glyphs = {ch: n + 16 for n, ch in enumerate(alphabet)}
    def put(fmt, *values):
        out.write(struct.pack("<" + fmt, *values))
    put("8s6I", b"B5TALK02", lang == "JA", len(records), len(pages), len(refs), len(alphabet), 48)
    faces = dict(unpack(files["data/G2D/ICON/face48.mpt"]))
    for i in range(96):
        out.write(icon(faces, i))
    out.write(table("character_init")[20+10*88:20+11*88])
    out.write(table("player_level10")[20:20+100*36])
    for ch in alphabet:
        try:
            encoded = int.from_bytes(ch.encode("cp932"), "big")
        except UnicodeEncodeError:
            encoded = 0
        advance = min(64, max(1, round(font.getlength(ch))))
        image = Image.new("L", (56, 56))
        ImageDraw.Draw(image).text((3, 44), ch, font=font, fill=255, anchor="ls")
        put("IHH", ord(ch), encoded, advance)
        out.write(image.tobytes())
    for row in records:
        put("16s8B2H7I", *row)
    for area, ps, ds in refs:
        put("16sII", area, ps, ds)
    for key, pair in pages.items():
        put("I", key)
        for text in pair:
            indices = [glyphs[ch] if ch in glyphs else ord(ch) for ch in text]
            put("H" + "H" * len(indices), len(indices), *indices)
    for block in wardrobe(files, lang):
        out.write(block)
    print(lang, len(records), "rules,", len(pages), "pages,", len(refs), "context links")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("dump", type=Path)
    ap.add_argument("output", nargs="?", type=Path)
    ap.add_argument("--install", type=Path, help="Install as ja.bchat or en.bchat")
    ap.add_argument("--language", choices=("ja", "en"))
    ap.add_argument("--font", type=Path, help="Japanese-capable TTF, OTF or TTC")
    ap.add_argument("--jp-iso", type=Path, help="Match PS2 conversations to DS responses")
    args = ap.parse_args()
    if bool(args.output) == bool(args.install):
        ap.error("Specify either an output file or --install DIRECTORY")
    if not args.font and shutil.which("fc-match"):
        args.font = Path(subprocess.check_output(
            ["fc-match", "-f", "%{file}", "Noto Sans CJK JP:lang=ja"], text=True))
    if not args.font or not args.font.is_file():
        ap.error("Provide a Japanese font with --font FONT.ttf")
    version, data = cartridge(args.dump)
    lang = (args.language or ("en" if version == "US" else "ja")).upper()
    if lang == "EN" and version == "JP":
        ap.error("English requires the US version")
    if args.install:
        args.output = args.install / (lang.lower() + ".bchat")
    if args.output.suffix != ".bchat":
        ap.error("Choose a new .bchat file")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.output.parent) as folder:
        tmp = Path(folder) / "import"
        files = inventory(data)
        with tmp.open("wb") as out:
            write(out, files, lang, args.font, args.jp_iso)
        if args.install:
            icons = Path(folder) / "items.bicons"
            icons.write_bytes(item_icons(files))
            icons.replace(args.install / icons.name)
        tmp.replace(args.output)
    print("Installed", args.output)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ImportError, subprocess.CalledProcessError) as exc:
        raise SystemExit(f"Cannot import cartridge: {exc}") from exc
