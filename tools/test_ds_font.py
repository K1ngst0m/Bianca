"""Check bitmap geometry independently of game and font files."""

import string
import unittest

import ds_font
import bitmap_bank
import stage_runtime


class BitmapLetters(unittest.TestCase):
    def test_sizes_and_spacing(self):
        for small in (False, True):
            cap = 7 if small else 9
            for c in string.ascii_letters + string.digits + "àèìòùÀÈÌÒÙê¡¿ÁÉÍÓÚÑÜáéíóúñü" + "".join(ds_font.SIGNS):
                with self.subTest(char=c, small=small):
                    width, dots = ds_font.points(c, small)
                    self.assertTrue(dots)
                    self.assertTrue(all(0 <= x < width and -3 <= y < cap + 2 for x, y in dots))
                    self.assertEqual(width + 1, ds_font.advance(c, small))
                    self.assertEqual(
                        {0, 255}, set(bitmap_bank.bitmap(c, "command" if small else "dialogue")[0].tobytes())
                    )
            self.assertLess(ds_font.advance("i", small), ds_font.advance("W", small))
            self.assertEqual(3 if small else 4, ds_font.advance(" ", small))
            self.assertIsNone(ds_font.advance("物", small))

    def test_separate_sizes(self):
        for small, height in [(False, 9), (True, 7)]:
            _, dots = ds_font.points("H", small)
            self.assertEqual(set(range(height)), {y for x, y in dots})
            self.assertNotEqual(ds_font.points("0", small), ds_font.points("O", small))

    def test_window_profile(self):
        markers = "".join("// bianca:" + name + "\n" for name in stage_runtime.FRAGMENTS)
        shader = stage_runtime.assemble("const PRIM_WORDS: u32 = 28u;\n" + markers)
        self.assertIn("fn windowRim", shader)
        self.assertNotIn("RIM_SILVER_VALUE", shader)
        with self.assertRaises(ValueError):
            stage_runtime.assemble(markers + "RIM_MISSING_VALUE")

    def test_native_grids_and_rtl(self):
        try:
            bitmap_bank.face(False)
            bitmap_bank.face(True)
        except OSError as exc:
            self.skipTest(f"Unifont build inputs unavailable: {exc}")
        self.assertNotEqual(bitmap_bank.cell("骨").tobytes(), bitmap_bank.cell("骨", True).tobytes())
        logical = "الحفظ 123"
        visual = bitmap_bank.visual(logical)
        self.assertIn("123", visual)
        self.assertTrue(any(0xFE80 <= ord(c) <= 0xFEFC for c in visual))
        joined = bitmap_bank.joined(logical)
        self.assertEqual(joined.tobytes(), bitmap_bank.joined(visual, True).tobytes())
        self.assertEqual({0, 255}, set(joined.tobytes()))
        self.assertEqual(16, joined.height)
        self.assertGreater(bitmap_bank.joined("ب").width, 1)
