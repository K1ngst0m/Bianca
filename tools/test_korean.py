"""Korean UI regression tests. No game files or installed fonts needed."""

from pathlib import Path
import re
import unittest

import hd_ui
import korean
from hangul_codec import HANGUL

ROOT = Path(__file__).resolve().parents[1]


def literal(source):
    text = re.sub(r"\\x([0-9a-f]{2})", lambda m: chr(int(m[1], 16)), source)
    return re.sub(r"\\([0-7]{3})", lambda m: chr(int(m[1], 8)), text).encode("latin-1")


class KoreanUI(unittest.TestCase):
    def test_codes(self):
        self.assertEqual(len(HANGUL), 1245)
        self.assertEqual(len(set(HANGUL.values())), len(HANGUL))
        for code, char in HANGUL.items():
            lead, trail = divmod(code, 256)
            self.assertTrue(0x81 <= lead <= 0x9f and 0x40 <= trail <= 0xfc and trail != 0x7f)
            self.assertTrue("\uac00" <= char <= "\ud7a3")
        # The word space and the marks used by dialogue rows keep their meaning.
        for code in (0x8140, 0x8141, 0x8142, 0x8144, 0x8146, 0x8148, 0x8149, 0x8163,
                     0x8175, 0x8176, 0x8196, 0x837E):
            self.assertNotIn(code, HANGUL)

    def test_field_words(self):
        # The window has 63 bytes per row. Compare each literal with its label.
        rows = {}
        for line in (ROOT / "pc/field_words.hpp").read_text(encoding="ascii").splitlines():
            if line.startswith("FIELD_WORD("):
                name, values = line[11:-1].split(",", 1)
                values = re.findall(r'"((?:[^"\\]|\\.)*)"', values)
                self.assertEqual(len(values), 6, name)
                rows[name] = literal(values[5])
        self.assertEqual(rows.keys(), korean.FIELD.keys())
        for name, value in rows.items():
            self.assertEqual(value, korean.encode(korean.FIELD[name]), name)
            self.assertLessEqual(len(value), 16, name)

    def test_labels(self):
        rows = list(hd_ui.menu_labels())
        self.assertTrue(all(len(row) == 6 for row in rows))
        self.assertEqual(tuple(row[5] for row in rows[:len(korean.COMMANDS)]), korean.COMMANDS)
        for row in rows:
            self.assertTrue(0 < len(row[5]) < 128)
        words = re.findall(r"BIANCA_LABEL\((\w+),", (ROOT / "pc/words.hpp").read_text(encoding="ascii"))
        self.assertEqual(set(words), korean.SETTINGS.keys())

    def test_cells(self):
        try:
            samples = {(g, c): korean.syllable(c, g) for g in korean.CELLS for c in "\uac00\uc774\ubdc1\ub97c"}
        except OSError as exc:
            self.skipTest(f"Install Noto Sans CJK Regular for the cell test ({exc})")
        for (group, char), ink in samples.items():
            left, top, right, bottom = ink.getbbox()
            self.assertTrue(0 <= left and 0 < top and right < 128 and bottom < 128, (group, char))
        # Dialogue cells leave room for the corner that follows a speaker name.
        self.assertTrue(all(ink.getbbox()[2] <= 108 for (group, _), ink in samples.items() if group == 17))
        # A word space stays blank and fitted symbols never hide a syllable.
        self.assertFalse(korean.FITTED.keys() & HANGUL.keys())


if __name__ == "__main__":
    unittest.main()
