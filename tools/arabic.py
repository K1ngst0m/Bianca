"""Arabic PC labels and the patch's visual-order glyph encoding.

Only open fonts are used here. No disc, glyph bitmaps or story text are inputs.
"""

from PIL import Image, ImageDraw, ImageFont, features

COMMANDS = [
    "\u0627\u0633\u062a\u0626\u0646\u0627\u0641 \u0627\u0644\u0645\u063a\u0627\u0645\u0631\u0629",
    "\u0627\u062e\u062a\u064a\u0627\u0631 \u0633\u062c\u0644",
    "\u0645\u063a\u0627\u0645\u0631\u0629 \u062c\u062f\u064a\u062f\u0629",
    "\u0625\u062f\u0627\u0631\u0629 \u0627\u0644\u0633\u062c\u0644\u0627\u062a",
    "\u0625\u0639\u062f\u0627\u062f\u0627\u062a \u0627\u0644\u0644\u0639\u0628\u0629",
    "\u0625\u0646\u0647\u0627\u0621 \u0627\u0644\u0644\u0639\u0628\u0629",
    "\u062c\u0627\u0631 \u0627\u0644\u062a\u062d\u0645\u064a\u0644...",
    "\u062c\u0627\u0631 \u0627\u0644\u062d\u0641\u0638...",
    "\u062d\u0630\u0641 \u0633\u062c\u0644 \u0645\u063a\u0627\u0645\u0631\u0629",
    "\u0644\u0627 \u062a\u0648\u062c\u062f \u0645\u0633\u0627\u062d\u0629",
    "\u062a\u0639\u0630\u0631 \u0627\u0644\u0646\u0633\u062e \u0627\u0644\u0627\u062d\u062a\u064a\u0627\u0637\u064a. \u0644\u0645 \u064a\u062d\u0630\u0641 \u0634\u064a\u0621.",
    "\u0627\u0633\u0645 \u0627\u0644\u0628\u0637\u0644",
    "\u0627\u062e\u062a\u0631 \u0645\u0648\u0636\u0639 \u0627\u0644\u062d\u0641\u0638",
    "\u062c\u0627\u0631 \u0642\u0631\u0627\u0621\u0629 \u0627\u0644\u0633\u062c\u0644\u0627\u062a...",
    "\u0644\u0627 \u062a\u0648\u062c\u062f \u0633\u062c\u0644\u0627\u062a",
    "\u062a\u0639\u0630\u0631\u062a \u0642\u0631\u0627\u0621\u0629 \u0627\u0644\u062d\u0641\u0638",
    "\u062c\u0627\u0631 \u0627\u0644\u062d\u0630\u0641...",
    "\u062a\u0645 \u062d\u0641\u0638 \u0627\u0644\u0645\u063a\u0627\u0645\u0631\u0629",
    "\u062a\u0645 \u062d\u0630\u0641 \u0627\u0644\u0633\u062c\u0644",
    "\u0645\u062a\u0627\u0628\u0639\u0629 \u0627\u0644\u0633\u062c\u0644",
    "0123456789",
    "\u0623\u064a \u0645\u063a\u0627\u0645\u0631\u0629 \u062a\u0631\u064a\u062f \u0623\u0646 \u062a\u062a\u0627\u0628\u0639\u061f",
    "\u0623\u064a \u0633\u062c\u0644 \u062a\u0631\u064a\u062f \u0623\u0646 \u062a\u062d\u0630\u0641\u061f"
]

SETTINGS = {
    "confirmButton": "\u0632\u0631 \u0627\u0644\u062a\u0623\u0643\u064a\u062f",
    "changeButton": "\u062a\u063a\u064a\u064a\u0631 \u0632\u0631 \u0627\u0644\u062a\u0623\u0643\u064a\u062f",
    "choosePrompt": "\u0627\u0636\u063a\u0637 \u0639\u0644\u0649 \u0627\u0644\u0632\u0631 \u0627\u0644\u0630\u064a \u062a\u0631\u064a\u062f\u0647 \u0644\u0644\u062a\u0623\u0643\u064a\u062f.",
    "padOK": "\u062a\u0623\u0643\u064a\u062f",
    "padBack": "\u0625\u0644\u063a\u0627\u0621",
    "useButton": "\u0627\u0636\u063a\u0637 \u0645\u062c\u062f\u062f\u0627 \u0644\u0644\u062d\u0641\u0638",
    "retryButton": "\u0627\u062e\u062a\u0631 \u0645\u062c\u062f\u062f\u0627",
    "padExit": "\u0631\u062c\u0648\u0639",
    "savingFailed": "\u062a\u0639\u0630\u0631 \u0627\u0644\u062d\u0641\u0638. \u062d\u0627\u0648\u0644 \u0645\u0631\u0629 \u0623\u062e\u0631\u0649 \u0623\u0648 \u0627\u0631\u062c\u0639.",
    "encounters": "\u0627\u0644\u0645\u0648\u0627\u062c\u0647\u0627\u062a",
    "drops": "\u0627\u0644\u063a\u0646\u0627\u0626\u0645",
    "recruits": "\u0627\u0644\u0627\u0646\u0636\u0645\u0627\u0645",
    "video": "\u0627\u0644\u0635\u0648\u0631\u0629",
    "system": "\u0627\u0644\u0644\u063a\u0629 \u0648\u0627\u0644\u0645\u0641\u0627\u062a\u064a\u062d",
    "aid": "\u0627\u0644\u0645\u0633\u0627\u0639\u062f\u0627\u062a",
    "defaults": "\u0645\u063a\u0627\u0645\u0631\u0627\u062a \u062c\u062f\u064a\u062f\u0629",
    "home": "\u0627\u0644\u0639\u0648\u062f\u0629 \u0625\u0644\u0649 \u0627\u0644\u0642\u0627\u0626\u0645\u0629",
    "resume": "\u0645\u062a\u0627\u0628\u0639\u0629",
    "save": "\u062d\u0641\u0638 \u0633\u0631\u064a\u0639",
    "load": "\u062a\u062d\u0645\u064a\u0644 \u0633\u0631\u064a\u0639",
    "title": "\u0627\u0644\u0642\u0627\u0626\u0645\u0629 \u0627\u0644\u0631\u0626\u064a\u0633\u064a\u0629",
    "quit": "\u0625\u0646\u0647\u0627\u0621 \u0627\u0644\u0644\u0639\u0628\u0629",
    "look": "\u0645\u0631\u0634\u062d \u0627\u0644\u0635\u0648\u0631\u0629",
    "crt": "CRT",
    "scale": "\u062f\u0642\u0629 \u0627\u0644\u0631\u0633\u0645",
    "sharp": "\u0627\u0644\u0646\u0635 \u0648\u0627\u0644\u0642\u0648\u0627\u0626\u0645",
    "crop": "\u0642\u0635 \u0627\u0644\u062d\u0648\u0627\u0641",
    "aspect": "\u0646\u0633\u0628\u0629 \u0627\u0644\u0639\u0631\u0636",
    "layout": "\u062a\u062e\u0637\u064a\u0637 \u0627\u0644\u0642\u0648\u0627\u0626\u0645",
    "full": "\u0645\u0644\u0621 \u0627\u0644\u0634\u0627\u0634\u0629",
    "lang": "\u0627\u0644\u0644\u063a\u0629",
    "keys": "\u0639\u0631\u0636 \u0627\u0644\u0645\u0641\u0627\u062a\u064a\u062d",
    "edit": "\u062a\u063a\u064a\u064a\u0631 \u0627\u0644\u0645\u0641\u0627\u062a\u064a\u062d",
    "exp": "\u0627\u0644\u062e\u0628\u0631\u0629",
    "gold": "\u0627\u0644\u0630\u0647\u0628",
    "speed": "\u0633\u0631\u0639\u0629 \u0627\u0644\u0644\u0639\u0628\u0629",
    "sound": "\u0627\u0644\u0635\u0648\u062a",
    "music": "\u0645\u0633\u062a\u0648\u0649 \u0627\u0644\u0645\u0648\u0633\u064a\u0642\u0649",
    "fx": "\u0645\u0633\u062a\u0648\u0649 \u0627\u0644\u0645\u0624\u062b\u0631\u0627\u062a",
    "text": "\u0633\u0631\u0639\u0629 \u0627\u0644\u0646\u0635",
    "on": "\u062a\u0634\u063a\u064a\u0644",
    "off": "\u0625\u064a\u0642\u0627\u0641",
    "wide": "\u0639\u0631\u064a\u0636",
    "compat": "\u062a\u0648\u0627\u0641\u0642",
    "native": "\u0623\u0635\u0644\u064a \u00d71",
    "custom": "\u0645\u062e\u0635\u0635",
    "missing": "\u063a\u064a\u0631 \u0645\u062a\u0627\u062d",
    "stereo": "\u0633\u062a\u064a\u0631\u064a\u0648",
    "mono": "\u0623\u062d\u0627\u062f\u064a",
    "soft": "\u0646\u0627\u0639\u0645",
    "clear": "\u062d\u0627\u062f",
    "max": "\u0623\u0643\u062b\u0631 \u062d\u062f\u0629",
    "crisp": "\u0648\u0627\u0636\u062d",
    "crispAA": "\u0648\u0627\u0636\u062d + \u062a\u0646\u0639\u064a\u0645",
    "softAA": "\u0646\u0627\u0639\u0645 + \u062a\u0646\u0639\u064a\u0645",
    "sharpAA": "\u062d\u0627\u062f + \u062a\u0646\u0639\u064a\u0645",
    "choose": "\u0623\u064a \u0625\u0639\u062f\u0627\u062f \u062a\u0631\u064a\u062f \u062a\u063a\u064a\u064a\u0631\u0647\u061f",
    "adjust": "\u064a\u0645\u064a\u0646\u0627 \u0623\u0648 \u064a\u0633\u0627\u0631\u0627 \u0644\u0644\u062a\u063a\u064a\u064a\u0631. \u0625\u0644\u063a\u0627\u0621 \u0644\u0644\u0631\u062c\u0648\u0639.",
    "newHint": "\u0644\u0644\u0645\u063a\u0627\u0645\u0631\u0627\u062a \u0627\u0644\u062c\u062f\u064a\u062f\u0629 \u0641\u0642\u0637. \u0633\u0631\u0639\u0629 \u0627\u0644\u0646\u0635 1 \u0647\u064a \u0627\u0644\u0623\u0633\u0631\u0639.",
    "boostHint": "\u062a\u0628\u0642\u0649 \u0627\u0644\u0645\u0633\u0627\u0639\u062f\u0627\u062a \u0646\u0634\u0637\u0629 \u062d\u062a\u0649 \u0625\u0646\u0647\u0627\u0621 \u0627\u0644\u0644\u0639\u0628\u0629.",
    "again": "\u0633\u062a\u0641\u0642\u062f \u0627\u0644\u062a\u0642\u062f\u0645 \u063a\u064a\u0631 \u0627\u0644\u0645\u062d\u0641\u0648\u0638. \u0647\u0644 \u0623\u0646\u062a \u0645\u062a\u0623\u0643\u062f\u061f",
    "restart": "\u064a\u0633\u0631\u064a \u0627\u0644\u062a\u063a\u064a\u064a\u0631 \u0639\u0646\u062f \u062a\u0634\u063a\u064a\u0644 \u0627\u0644\u0644\u0639\u0628\u0629 \u0645\u062c\u062f\u062f\u0627.",
    "locked": "\u064a\u062a\u062d\u0643\u0645 \u0627\u0644\u0645\u0634\u063a\u0644 \u0641\u064a \u0647\u0630\u0627 \u0627\u0644\u062e\u064a\u0627\u0631.",
    "languageHint": "\u0623\u0643\u062f \u0644\u0627\u062e\u062a\u064a\u0627\u0631 \u0644\u063a\u0629 \u0627\u0644\u062a\u0634\u063a\u064a\u0644 \u0627\u0644\u0645\u0642\u0628\u0644. \u0644\u0643\u0644 \u0644\u063a\u0629 \u0633\u062c\u0644\u0627\u062a \u0645\u0633\u062a\u0642\u0644\u0629.",
    "install": "\u0627\u0644\u0644\u063a\u0629 \u063a\u064a\u0631 \u0645\u062b\u0628\u062a\u0629. \u0623\u0636\u0641 \u0627\u0644\u0642\u0631\u0635 \u0641\u064a \u0627\u0644\u0645\u0634\u063a\u0644.",
    "importDisc": "\u0623\u0643\u062f \u0644\u0625\u0636\u0627\u0641\u0629 \u0627\u0644\u0642\u0631\u0635 \u0639\u0646\u062f \u0627\u0644\u062a\u0634\u063a\u064a\u0644 \u0627\u0644\u0645\u0642\u0628\u0644.",
    "importNext": "\u0633\u064a\u0636\u0627\u0641 \u0627\u0644\u0642\u0631\u0635 \u0639\u0646\u062f \u0627\u0644\u062a\u0634\u063a\u064a\u0644 \u0627\u0644\u0645\u0642\u0628\u0644.",
    "failed": "\u062a\u0639\u0630\u0631 \u062d\u0641\u0638 \u0647\u0630\u0627 \u0627\u0644\u0625\u0639\u062f\u0627\u062f.",
    "back": "\u0631\u062c\u0648\u0639",
    "restore": "\u0627\u0633\u062a\u0639\u0627\u062f\u0629 \u0627\u0644\u0625\u0639\u062f\u0627\u062f\u0627\u062a \u0627\u0644\u0623\u0635\u0644\u064a\u0629",
    "confirmReset": "\u0647\u0644 \u062a\u0631\u064a\u062f \u0627\u0633\u062a\u0639\u0627\u062f\u0629 \u0627\u0644\u0645\u0641\u0627\u062a\u064a\u062d \u0627\u0644\u0623\u0635\u0644\u064a\u0629\u061f \u0623\u0643\u062f \u0645\u062c\u062f\u062f\u0627.",
    "capture": "\u0627\u0636\u063a\u0637 \u0645\u0641\u062a\u0627\u062d\u0627 \u0623\u0648 \u0632\u0631 \u0627\u0644\u0641\u0623\u0631\u0629. \u0627\u0636\u063a\u0637 \u0632\u0631 \u0627\u0644\u0647\u0631\u0648\u0628 \u0644\u0644\u0625\u0644\u063a\u0627\u0621.",
    "bindings": "\u062a\u062d\u0631\u0643 \u0644\u0623\u0639\u0644\u0649 \u0623\u0648 \u0644\u0623\u0633\u0641\u0644. \u0625\u0644\u063a\u0627\u0621 \u0644\u0644\u0631\u062c\u0648\u0639.",
    "bind": "\u0627\u062e\u062a\u0631 \u0623\u0645\u0631\u0627 \u0644\u062a\u063a\u064a\u064a\u0631 \u0645\u0641\u062a\u0627\u062d\u0647.",
    "unbound": "\u063a\u064a\u0631 \u0645\u0639\u064a\u0646",
    "help": "\u062a\u0623\u0643\u064a\u062f \u0644\u0644\u0627\u062e\u062a\u064a\u0627\u0631. \u0625\u0644\u063a\u0627\u0621 \u0644\u0644\u0631\u062c\u0648\u0639.",
    "up": "\u0627\u062a\u062c\u0627\u0647 \u0644\u0623\u0639\u0644\u0649",
    "down": "\u0627\u062a\u062c\u0627\u0647 \u0644\u0623\u0633\u0641\u0644",
    "left": "\u0627\u062a\u062c\u0627\u0647 \u0644\u0644\u064a\u0633\u0627\u0631",
    "right": "\u0627\u062a\u062c\u0627\u0647 \u0644\u0644\u064a\u0645\u064a\u0646",
    "lu": "\u0627\u0644\u0639\u0635\u0627 \u0627\u0644\u064a\u0633\u0631\u0649 \u0644\u0623\u0639\u0644\u0649",
    "ld": "\u0627\u0644\u0639\u0635\u0627 \u0627\u0644\u064a\u0633\u0631\u0649 \u0644\u0623\u0633\u0641\u0644",
    "ll": "\u0627\u0644\u0639\u0635\u0627 \u0627\u0644\u064a\u0633\u0631\u0649 \u0644\u0644\u064a\u0633\u0627\u0631",
    "lr": "\u0627\u0644\u0639\u0635\u0627 \u0627\u0644\u064a\u0633\u0631\u0649 \u0644\u0644\u064a\u0645\u064a\u0646",
    "ru": "\u0627\u0644\u0639\u0635\u0627 \u0627\u0644\u064a\u0645\u0646\u0649 \u0644\u0623\u0639\u0644\u0649",
    "rd": "\u0627\u0644\u0639\u0635\u0627 \u0627\u0644\u064a\u0645\u0646\u0649 \u0644\u0623\u0633\u0641\u0644",
    "rl": "\u0627\u0644\u0639\u0635\u0627 \u0627\u0644\u064a\u0645\u0646\u0649 \u0644\u0644\u064a\u0633\u0627\u0631",
    "rr": "\u0627\u0644\u0639\u0635\u0627 \u0627\u0644\u064a\u0645\u0646\u0649 \u0644\u0644\u064a\u0645\u064a\u0646",
    "cross": "\u062a\u0642\u0627\u0637\u0639",
    "circle": "\u062f\u0627\u0626\u0631\u0629",
    "square": "\u0645\u0631\u0628\u0639",
    "triangle": "\u0645\u062b\u0644\u062b",
    "roll": "\u062a\u062f\u0648\u064a\u0631",
    "rage": "L3 + R3",
    "cn": "\u0627\u0644\u0635\u064a\u0646\u064a\u0629",
    "en": "\u0627\u0644\u0625\u0646\u062c\u0644\u064a\u0632\u064a\u0629",
    "jp": "\u0627\u0644\u064a\u0627\u0628\u0627\u0646\u064a\u0629",
    "ar": "\u0627\u0644\u0639\u0631\u0628\u064a\u0629"
}


def require_shaping():
    if not features.check("raqm"):
        raise RuntimeError("Install Pillow with libraqm support (the official Linux wheel includes it).")


def command_masks(rows):
    # Shape whole lines once. Tile the final visual run, never reverse digits
    # or shape the pieces independently. Key bindings remain indexable ASCII.
    font = ImageFont.truetype("NotoSansArabic-Medium.ttf", 280)
    for row, label in enumerate(rows):
        if label.isascii():
            continue
        width = int(font.getlength(label, direction="rtl")) + 80
        surface = Image.new("L", (width, 430))
        ImageDraw.Draw(surface).text((36, 300), label, font=font, anchor="ls", direction="rtl", fill=255)
        left, top, right, bottom = surface.getbbox()
        if not top or bottom == surface.height or left == 0 or right == width:
            raise ValueError(f"Arabic label {row} clips")
        height = max(340, 2 * max(206 - top, bottom - 206) + 8)
        run = surface.crop((left, 206 - height // 2, right, 206 + height // 2))
        length = max(16, round(128 * run.width / height))
        run = run.resize((length, 128), Image.Resampling.LANCZOS)
        for i in range(0, length, 128):
            tile = run.crop((i, 0, i + 128, 128))
            yield (7 << 16) + 128 * row + i // 128, tile, max(2, min(16, (length-i)/8))


# Joined clusters are code-point mappings, in logical order. U+200D
# preserves the open edge of a cluster that joins the adjacent cell.
CLUSTERS = {
    0xE4C2: (
        "\u0627\u0644\u200d"
    ),
    0xE4CA: (
        "\u0627"
    ),
    0xE4CE: (
        "\u0643\u0627 \u064a\u200d \u0646\u0643\u0627 _ \u0627\u0621 \u0631\u0627 "
        "\u200d\u0631\u0627 \u0648\u0627 \u0628\u0627 \u062a\u0627 \u062c\u0627 \u200d\u062c\u0627 "
        "\u0639\u0628\u200d \u0627\u0629 \u062f\u0629 \u200d\u0630\u0629 \u200d\u0631\u0629 \u200d\u064a\u0629 "
        "\u0642\u0629 \u200d\u0642\u0629 \u200d\u0644\u0629 \u200d\u0645\u0629 \u0627\u062a \u0646\u062c\u200d "
        "\u0627\u062d \u0627\u0631 \u0645\u0631 \u0647\u0631 \u064a\u0631 \u062a\u0632 "
        "\u062a\u063a \u200d\u064a\u0642 \u0627\u0644 \u0642\u0644 \u0627\u0645 \u200d\u0627\u0645 "
        "\u200d\u064a\u0646 \u0631\u0648 \u200d\u064a\u0648 \u200d\u0631\u064a \u200d\u0644\u064a \u200d\u0642\u064a "
        "\u0623\u0635\u200d"
    ),
    0xE540: (
        "\u0628 _ \u062a _ \u062b _ "
        "\u0633 _ \u200d\u0633 _ \u0634 _ "
        "\u200d\u0634 _ \u0635 _ \u200d\u0635 _ "
        "\u0636 _ \u200d\u0636"
    ),
    0xE560: (
        "\u0647\u0648 \u200d\u064a\u0647\u200d \u0645\u0627 \u0646\u0627 \u200d\u0646\u0627 \u0632\u0648 "
        "\u200d\u0632\u0648 \u063a\u0648 \u200d\u063a\u0648 \u062a\u0634\u200d \u200d\u062a\u0634\u200d \u0643\u0648 "
        "\u200d\u0643\u0648 \u0643\u064a\u200d \u200d\u0643\u064a\u200d \u063a\u064a\u200d \u0631\u064a \u0645\u064a\u200d "
        "\u200d\u0631\u064a \u200d\u063a\u064a\u200d \u200d\u064a\u0645 \u0643\u0627 \u0648\u0646 \u062a\u0627 "
        "\u0646\u064a\u200d \u200d\u064a\u0631 \u200d\u064a\u0646 \u200d\u064a\u0648 \u0623\u0630"
    ),
    0xE840: (
        "\u0645\u064a\u200d \u0633\u062a\u200d \u064a\u0631 \u0647\u0627 \u0646\u064a\u200d \u0643\u0648 "
        "\u0631\u0627 \u0631\u064a\u200d \u062f\u0648 \u0628\u0627 \u0643\u064a\u200d \u0631\u0648 "
        "\u0633\u0627 \u062a\u063a\u200d \u0631\u0648 \u064a\u0648 \u062f\u0631 \u0623\u0630 "
        "\u0648\u0644 \u064a\u0631 \u062a\u0634\u200d \u0644\u064a\u200d \u0631\u064a \u063a\u064a\u200d "
        "\u0631\u064a\u200d \u063a\u064a\u200d \u0645\u0648 \u0633\u0648 \u062a\u064a\u200d \u0628\u064a\u200d "
        "\u064a\u200d \u0643\u0648"
    ),
    0xE874: (
        "\u0627\u0621 \u0627\u062c\u200d "
        "\u0627\u0644\u0623 \u0639\u062f \u200d\u064a\u0647\u200d \u200d\u0639\u0629"
    ),
}


def forms():
    # The two banks index positional forms in Unicode Presentation Forms B
    # order, with the trail byte 0x7f reserved by the underlying encoding.
    for lead in (0xe400, 0xe700):
        for n in range(0x7d):
            yield lead + 0x40 + n + (n >= 63), chr(0xfe80 + n)
        for i, char in enumerate("\u061f\u060c:."):
            yield lead + 0xbe + i, char

    # These alternate codes repeat positional forms, including the final
    # and medial forms of HAH. They must not change the underlying letter.
    for i, low in enumerate((0x6a, 0x6c, 0x6e, 0x70, 0xaf, 0x60, 0x5e, 0x64, 0x62, 0x68,
                             0x66, 0x42, 0x58, 0x5c, 0x7a, 0x7e, 0x8b, 0x8f, 0x95, 0x99)):
        yield 0xe860 + i, chr(0xfe80 + low - 0x40 - (low > 0x7f))

    for start, values in CLUSTERS.items():
        for i, value in enumerate(values.split()):
            if value != "_":
                yield start + i, value
                if start + i in (0xe4c2, 0xe4ca):
                    yield start + i + 0x300, value


def game_masks():
    # Use one baseline and em for every positional form. Keep the font's
    # side bearings and the connecting stroke past the right pen boundary.
    font = ImageFont.truetype("NotoSansArabic-Medium.ttf", 280)
    for code, form in forms():
        advance = round(font.getlength(form))
        canvas = Image.new("L", (advance + 160, 420))
        ImageDraw.Draw(canvas).text((80, 290), form, font=font, anchor="ls", fill=255)
        left, top, right, bottom = canvas.getbbox()
        if top == 0 or bottom == canvas.height or left == 0 or right == canvas.width:
            raise ValueError(f"Clipped Arabic glyph {code:x}")
        # A joining stroke reaches the right pen boundary at the baseline.
        # Extend just that stroke to cover rounding in the disc's grid.
        edge = 80 + advance
        join = canvas.crop((edge - 1, 257, edge + 1, 292)).getbbox()
        start = min(80, left)
        stop = edge if join else max(edge, right)
        span = stop - start
        ink = canvas.crop((start, 0, stop + round(span * .26), canvas.height))
        if join:
            stroke = canvas.crop((edge - 1, 257, edge, 292))
            ink.paste(stroke.resize((ink.width - span, 35)), (span, 257))
        # Record the pen boundary in a 16-unit cell, excluding the overhang.
        mask = ink.resize((128, 128), Image.Resampling.LANCZOS)
        yield (11 << 16) + code, mask, 16 * span / ink.width


def numeric_masks():
    # The Arabic patch replaces only some of the small digits. Use one em
    # and baseline for all ten, including the narrower '1'. The width in
    # GS units includes the bearings. Compensate for the 512:444 pixel aspect.
    font = ImageFont.truetype("NotoSans-Medium.ttf", 280)
    cap = -font.getbbox("H", anchor="ls")[1]
    height = round(cap * 20 / 11.5)
    labels = [(0x824F + n, str(n), 8.25) for n in range(10)]
    labels.extend([(0x8267, "H", 11.5), (0x826C, "M", 11.5), (0x1004, "Lv", 15.5)])
    for code, label, width in labels:
        w = round(height * width / 20 * (4 * 444 / (3 * 512)) / 0.92)
        ink = Image.new("L", (w, height))
        ImageDraw.Draw(ink).text((w // 2, (height + cap) // 2), label,
                                 font=font, anchor="ms", fill=255)
        left, top, right, bottom = ink.getbbox()
        if min(left, top, w - right, height - bottom) <= 0:
            raise ValueError(f"Numeric cell {label} clips")
        yield (9 << 16) | code, ink.resize((128, 128), Image.Resampling.LANCZOS), width
