"""Print private page IDs or compile a spoiler-free, text-only translation pack."""

import argparse
from collections import Counter
from pathlib import Path
import re
import struct
import tempfile
import unicodedata


def read_catalog(path):
    """Read page identities and required name tokens, never export the script."""
    with path.open("rb") as f:
        def read(fmt):
            return struct.unpack("<" + fmt, f.read(struct.calcsize("<" + fmt)))

        magic, ja, rules, pages, links, letters, size = read("8s6I")
        if (magic not in (b"B5TALK01", b"B5TALK02") or ja > 1 or pages > 16000 or
                rules != 14444 or links > 50000 or letters > 9000 or size != 48):
            raise ValueError("Unknown companion library")
        f.seek(96 * 48 * 48 * 4 + 88 + 3600 + letters * 3144 + links * 24 + rules * 56, 1)
        result = {}
        for _ in range(pages):
            key, = read("I")
            if key in result:
                raise ValueError("Duplicate page")
            result[key] = []
            for _ in range(2):
                n, = read("H")
                if n > 2048:
                    raise ValueError("Bad page")
                result[key].append(Counter(c for c in read(f"{n}H") if c < 8))
        return "ja" if ja else "en", result


def encode(target, text, expected):
    if any(unicodedata.category(c).startswith("C") for c in text):
        raise ValueError("Control and private characters are not allowed")
    text = re.sub(r"\{([1-7])\}", lambda m: chr(0xe000 + int(m[1])), text)
    if "{" in text or "}" in text:
        raise ValueError("Write name placeholders as {1} through {7}")
    if target == "ar":
        # Shape each authored row separately so line order and names survive.
        import arabic_reshaper
        from bidi.algorithm import get_display
        text = "|".join(get_display(arabic_reshaper.reshape(row), base_dir="R") for row in text.split("|"))
    values = [n - 0xe000 if 0xe001 <= n <= 0xe007 else n for n in map(ord, text.replace("|", "\n"))]
    if Counter(c for c in values if c < 8) != expected:
        raise ValueError("Keep the original name placeholders in each field")
    return values


def compile_rows(source, target, catalog, lines):
    pages = {}
    total = 0
    for n, line in enumerate(lines, 1):
        line = line.rstrip("\r\n")
        if not line or line.startswith("#"):
            continue
        try:
            key, speaker, text = line.split("\t")
            key = int(key)
            if key not in catalog or key in pages:
                raise ValueError("Unknown or duplicate page")
            if "|" in speaker or not text.strip() or text[0] == "|" or text[-1] == "|" or "||" in text:
                raise ValueError("Empty line or break inside a speaker name")
            name = encode(target, speaker, catalog[key][0])
            words = encode(target, text, catalog[key][1])
            total += len(name) + len(words)
            if len(name) > 16 or len(words) > 2048 or total > 4000000:
                raise ValueError("Text too long")
            pages[key] = struct.pack("<IHH", key, len(name), len(words)) + struct.pack(
                f"<{len(name) + len(words)}I", *name, *words)
        except ValueError as exc:
            raise ValueError(f"Row {n}: {exc}") from exc
    if not pages:
        raise ValueError("No translations found")
    language = {"ar": 2, "zh": 1, "ko": 3}[target] + 256 * (source == "ja")
    return struct.pack("<8sII", b"B5TEXT01", language, len(pages)) + b"".join(pages[k] for k in sorted(pages))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    parser.add_argument("--target", choices=("zh", "ar", "ko"))
    parser.add_argument("--input", type=Path)
    parser.add_argument("--out", type=Path, default=Path("."))
    args = parser.parse_args()
    source, catalog = read_catalog(args.library)
    if not args.input:
        for key, fields in catalog.items():
            print(key, *("".join("{" + str(c) + "}" for c in row.elements()) for row in fields), sep="\t")
        return
    if not args.target:
        parser.error("Provide --target zh, ar or ko")
    with args.input.open(encoding="utf-8-sig") as f:
        data = compile_rows(source, args.target, catalog, f)
    args.out.mkdir(parents=True, exist_ok=True)
    dest = args.out / f"party-{args.target}-{source}.btext"
    if args.input.resolve() == dest.resolve() or args.library.resolve() == dest.resolve():
        raise ValueError("Keep the input and output files separate")
    with tempfile.TemporaryDirectory(dir=args.out) as folder:
        tmp = Path(folder) / "translation"
        tmp.write_bytes(data)
        tmp.replace(dest)
    print(dest)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, struct.error, ImportError) as exc:
        raise SystemExit(f"Cannot build translation: {exc}") from exc
