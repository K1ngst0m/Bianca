"""Tests use invented page IDs and labels. No games or fonts are required."""
from collections import Counter
from pathlib import Path
import struct
import tempfile
import unittest

from companion_text import compile_rows, read_catalog


class TextPackTest(unittest.TestCase):
    catalog = {71: (Counter({2: 1}), Counter({1: 1})), 32: (Counter(), Counter())}

    def pack(self, *lines, source="en"):
        return compile_rows(source, "zh", self.catalog, lines)

    def test_source_and_order(self):
        a = "71\t{2}\tHi {1}|Bye"
        b = "32\t\tTest"
        data = self.pack(a, b)
        self.assertEqual(data, self.pack("# comment", "", b, a))
        self.assertEqual(struct.unpack_from("<8sIIIHH4I", data),
                         (b"B5TEXT01", 1, 2, 32, 0, 4, *map(ord, "Test")))
        self.assertEqual(struct.unpack_from("<IHH9I", data, 40),
                         (71, 1, 8, 2, 72, 105, 32, 1, 10, 66, 121, 101))
        self.assertEqual(struct.unpack_from("<I", self.pack(b, source="ja"), 8)[0], 257)

    def test_one_missing_token_rejects_all_rows(self):
        for wrong in ["71\t{1}\t{2}", "71\t\t{1}", "71\t{2}\t{1}{1}", "71\t{2}\t{}",
                      "71\t{2}\t{8}", "71\t{2}\t{1}\u0001", "71\t{2}\t\ue001"]:
            with self.subTest(row=wrong), self.assertRaisesRegex(ValueError, "Row 2"):
                self.pack("32\t\tTest", wrong)

    def test_invalid_rows(self):
        for line in ["32\t\t", "34\t\tExtra", "32\tName|More\tHello", "32\t\t|Start",
                     "32\t\tEnd|", "32\t\tEmpty||Row", "32\t\t" + "A" * 2049,
                     "32\t" + "A" * 17 + "\tX", "32\t\tX\tY"]:
            with self.subTest(row=line[:18]), self.assertRaises(ValueError):
                self.pack(line)
        with self.assertRaises(ValueError):
            self.pack("32\t\tA", "32\t\tB")
        with self.assertRaises(ValueError):
            self.pack("# nothing")

    def test_catalog_contains_only_tokens(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "synthetic"
            with path.open("wb") as out:
                out.write(struct.pack("<8s6I", b"B5TALK02", 1, 14444, 1, 0, 0, 48))
                out.seek(96 * 48 * 48 * 4 + 88 + 3600 + 14444 * 56, 1)
                out.write(struct.pack("<I6H", 71, 1, 2, 3, 998, 1, 88))
            self.assertEqual(read_catalog(path), ("ja", {71: list(self.catalog[71])}))
            path.write_bytes(b"invalid")
            with self.assertRaises((struct.error, ValueError)):
                read_catalog(path)


if __name__ == "__main__":
    unittest.main()
