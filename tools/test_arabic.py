"""Arabic UI regression tests. No game files or installed fonts needed."""

import ast
from pathlib import Path
import unicodedata
import unittest

import arabic
import hd_ui


class ArabicUI(unittest.TestCase):
    def test_positional_forms(self):
        pairs = list(arabic.forms())
        forms = dict(pairs)
        self.assertEqual(len(forms), len(pairs))
        for bank in (0xE400, 0xE700):
            self.assertNotIn(bank + 0x7F, forms)
            sequence = "".join(forms[bank + n] for n in range(0x40, 0xBE) if n != 0x7F)
            self.assertEqual(sequence, "".join(map(chr, range(0xFE80, 0xFEFD))))
            self.assertEqual(forms[bank + 0xBE], "\u061f")
        self.assertTrue(any("\u200d" in text for text in forms.values()))

    def test_name_entry(self):
        forms = dict(arabic.forms())

        def read(*codes):
            return unicodedata.normalize("NFKC", "".join(forms[c] for c in codes))

        self.assertEqual(read(0xE7A4, 0xE868), "\u0645\u062d")
        self.assertEqual(read(0xE7A4, 0xE867, 0xE7A5, 0xE860), "\u0645\u062d\u0645\u062f")
        for offset, letter in enumerate("\u062c\u062c\u062d\u062d\u062e\u062e"):
            self.assertEqual(read(0xE865 + offset), letter)

    def test_compact_inventory_and_roster(self):
        forms = dict(arabic.forms())

        def logical(*cells):
            # The compact cells are stored in visual order.
            value = "".join(forms[c] for c in reversed(cells))
            return unicodedata.normalize("NFKC", value).replace("\u200d", "")

        self.assertEqual(logical(0xE4DF, 0xE4F7, 0xE464, 0xE4C2),
                         logical(0xE454, 0xE452, 0xE4B5, 0xE499, 0xE464, 0xE4C2))
        self.assertEqual(logical(0xE568, 0xE4A8, 0xE4F3, 0xE4F4),
                         "\u0628\u0648\u0631\u0648\u0646\u063a\u0648")
        # The status panel stores the female label in three visual cells.
        self.assertEqual(logical(0xE4B1, 0xE45C, 0xE57C), "\u0623\u0646\u062b\u0649")
        self.assertTrue(forms[0xE57C].endswith("\u200d"))
        self.assertEqual(forms[0xE4CF], forms[0xE85E])
        self.assertEqual(forms[0xE4CF], "\u0628\u064a\u200d")
        self.assertEqual(forms[0xE4F4], forms[0xE84F])
        self.assertEqual(forms[0xE4EC] + "\u200d", forms[0xE84D])
        self.assertTrue(forms[0xE4F7].endswith("\u200d"))

    def test_connected_masks(self):
        try:
            cells = {key: ink for key, ink, _ in arabic.game_masks()}
        except OSError as exc:
            self.skipTest(f"Install Noto Sans Arabic Medium for the joining test ({exc})")
        # Read from right to left. Each connected pair must have at least
        # one common scanline of ink where the two letters meet.
        codes = (0xE7A4, 0xE867, 0xE7A5, 0xE860)
        letters = [cells[(11 << 16) | code] for code in codes]
        for right, left in zip(letters, letters[1:]):
            self.assertTrue(any(right.getpixel((0, y)) >= 128 and left.getpixel((127, y)) >= 128
                                for y in range(right.height)))
        for alias, canonical in ((0xE867, 0xE464), (0xE868, 0xE462)):
            self.assertEqual(cells[(11 << 16) | alias], cells[(11 << 16) | canonical])

    def test_numeric_baseline(self):
        try:
            cells = list(arabic.numeric_masks())
        except OSError as exc:
            self.skipTest(f"Install Noto Sans Medium for the digit test ({exc})")
        self.assertEqual(len(cells), 13)
        bounds = []
        for i, (key, ink, advance) in enumerate(cells):
            if i < 10:
                self.assertEqual(key, (9 << 16) | (0x824F + i))
                self.assertEqual(advance, cells[0][2])
            left, top, right, bottom = ink.point(lambda a: 255 if a >= 128 else 0).getbbox()
            self.assertTrue(0 < left < right < ink.width)
            bounds.append((top, bottom))
        for edge in zip(*bounds):
            self.assertLessEqual(max(edge) - min(edge), 2)

    def test_menu_rows(self):
        rows = list(hd_ui.menu_labels())
        self.assertEqual(len(rows), len(hd_ui.COMMANDS) + 1 + len(arabic.SETTINGS))
        self.assertEqual(rows[20][3], "0123456789")
        self.assertEqual(rows[23][3], "".join(map(chr, range(32, 127))))
        for en, _, _, ar, _ in rows:
            self.assertTrue(ar.strip())
            if ar.isascii():
                self.assertEqual(en, ar)
            else:
                self.assertTrue(any("\u0600" <= c <= "\u06ff" for c in ar))
                # This face has digits but no Latin alphabet. Inline initials
                # in a shaped Arabic row would be rendered as missing glyphs.
                self.assertNotRegex(ar, r"[A-Za-z]")

    def test_field_commands_have_hd_forms(self):
        forms = dict(arabic.forms())
        path = Path(__file__).resolve().parents[1] / "pc/field_words.hpp"
        commands = [s for s in path.read_text("ascii").splitlines() if s.startswith("FIELD_WORD(")]
        self.assertTrue(commands)
        for line in commands:
            with self.subTest(command=line.split(",", 1)[0]):
                text = ast.literal_eval("b" + line.rsplit(", ", 1)[1][:-1])
                self.assertTrue(text)
                i = 0
                while i < len(text):
                    if text[i] < 128:
                        i += 1
                    else:
                        self.assertIn(int.from_bytes(text[i:i+2], "big"), forms)
                        i += 2


if __name__ == "__main__":
    unittest.main()
