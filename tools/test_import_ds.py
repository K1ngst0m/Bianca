"""Synthetic fixtures for the optional cartridge import."""
import unittest

from import_ds import anchors, sentence


def topic(room, number):
    return (room,) + (0,) * 10 + (number,)


class ContextTests(unittest.TestCase):
    def test_chapter_order(self):
        line = "\u30a2\u30a4\u30a6\u30a8\u30aa\u30ab"
        match = anchors({50: line, 51: line, 52: line},
                        [topic(b"hall", 52), topic(b"hall", 50), topic(b"shop", 51)])
        self.assertEqual(list(match(b"hall", [(22, line), (20, line)])),
                         [(b"hall", 20, 50), (b"hall", 22, 52)])
        self.assertEqual(list(match(b"shop", [(90, line)])), [(b"shop", 90, 51)])
        self.assertEqual(list(match(b"hall", [(20, line)])), [])
        self.assertEqual(list(match(b"field", [(20, line)])), [])

    def test_content_and_speaker(self):
        line = "\u30b5\u30b7\u30b9\u30bb\u30bd\u30bf\u30c1"
        marked = "\u30ca\u300c@x@" + line[:2] + "%a000001" + line[2:]
        self.assertEqual(sentence(marked), line)
        match = anchors({140: line, 500001: line}, [])
        self.assertEqual(list(match(b"hall", [(901230, marked)])),
                         [(b"hall", 901230, 140)])


if __name__ == "__main__":
    unittest.main()
