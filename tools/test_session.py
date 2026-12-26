"""Original test data for scripted choices outside the command stack."""
import copy
import io
import struct
import unittest

from check_session import compare
from session_trace import buttons


def sample():
    panel = dict(window=2, rows=["Check", "Leave"], cursor=0, dim=False)
    prompt = dict(window=3, rows=["Yes", "No"], cursor=1, dim=False)
    return [
        dict(frame=10, pad=0, stack=[], panels=[panel], focus=[2]),
        dict(frame=11, pad=1, stack=[], panels=[dict(panel, dim=True), prompt], focus=[3]),
        dict(frame=12, pad=0, stack=[], panels=[dict(panel, dim=True)], focus=[]),
    ]


class ServiceTest(unittest.TestCase):
    def test_buttons(self):
        output = io.BytesIO()
        buttons(sample(), output)
        self.assertEqual(list(struct.iter_unpack("<QHH", output.getvalue())),
                         [(10, 0, 1), (11, 1, 0), (12, 0, 0)])
        for bad in ([], sample()[::2], sample()[::-1]):
            with self.assertRaises(ValueError):
                buttons(bad, io.BytesIO())

    def test_prompt(self):
        compare(sample(), sample(), 10, 12)
        for change in ("drop", "default", "parent", "focus", "latch"):
            with self.subTest(change=change):
                rows = copy.deepcopy(sample())
                row = rows[1]
                if change == "drop":
                    row["panels"].pop()
                elif change == "default":
                    row["panels"][1]["cursor"] = 0
                elif change == "parent":
                    row["panels"][0]["dim"] = False
                elif change == "focus":
                    row["focus"] = [2]
                else:
                    row["pad"] = 0
                with self.assertRaisesRegex(ValueError, "frame 11"):
                    compare(sample(), rows, 10, 12)

    def test_boundaries(self):
        for rows in (sample()[:-1], sample()[1:], sample() + sample(), []):
            with self.assertRaises(ValueError):
                compare(sample(), rows, 10, 12)


if __name__ == "__main__":
    unittest.main()
