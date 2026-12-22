"""Arabic UI regression tests. No game files or installed fonts needed."""

import ast
from pathlib import Path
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
        for en, _, _, ar in rows:
            self.assertTrue(ar.strip())
            if ar.isascii():
                self.assertEqual(en, ar)
            else:
                self.assertTrue(any("\u0600" <= c <= "\u06ff" for c in ar))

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
