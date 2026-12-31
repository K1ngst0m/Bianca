"""Disc-free coverage and evidence checks for the visual sample."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "qa"))
from typography_sample import FACES, GROUPS, LANGUAGES, case_id, coverage, digest, plan, report


def config(n):
    pools = {group: [f"{group}-{i}" for i in range(n)] for group in GROUPS}
    return dict({lang: {"groups": dict(pools)} for lang in LANGUAGES}, pinned=[["en", "extra", "ds", 100, True]])


class Sampling(unittest.TestCase):
    def test_rotation(self):
        for n in (1, 3, 8, 11):
            cfg = config(n)
            seen = set()
            for i in range(16 * n):
                pinned, *items = plan(cfg, i)
                self.assertEqual(list(plan(cfg, i, focus=True)), [pinned])
                for language in LANGUAGES:
                    subset = [row for row in items if row[1] == language]
                    self.assertCountEqual([row[0] for row in subset], GROUPS)
                    self.assertCountEqual([row[3:5] for row in subset], FACES)
                seen.update(items)
                if i == 7:
                    self.assertEqual(len({(g, l, f, s) for g, l, _, f, s, _ in seen}), 320)
                if i == 15:
                    self.assertEqual(len({(g, l, f, s, b) for g, l, _, f, s, b in seen}), 640)
            self.assertEqual(len(seen), 640 * n)

    def test_missing_group(self):
        cfg = config(2)
        cfg["ja"]["groups"]["items"] = []
        with self.assertRaisesRegex(ValueError, "ja/items"):
            list(plan(cfg, 0))

    def test_duplicate_pending_and_tampered(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            image = out / "sample.png"
            image.write_bytes(b"sample")
            image.with_suffix(".json").write_text(json.dumps(dict(player="player", bank="bank", dimensions=[1, 1])))
            items = list(plan(config(1), 0))
            (out / "plan.json").write_text(json.dumps(items))
            rows = [dict(id=case_id(item), frame=42, bounds=None, baseline=image.name, candidate=image.name,
                         before=digest(image), after=digest(image)) for item in items]
            report(out, rows)
            result = coverage([out])
            self.assertEqual((result["captured"], result["reviewed_pass"]), (1, 0))
            self.assertEqual(len(result["duplicates"]), 39)
            self.assertEqual(len(result["pending"]), 41)
            script = Path(__file__).resolve().parents[1] / "qa/typography_sample.py"
            check = subprocess.run([sys.executable, "-B", script, "--coverage", out], capture_output=True)
            self.assertEqual(check.returncode, 1)
            self.assertEqual(json.loads(check.stdout), json.loads(json.dumps(result)))
            review = out / "review.tsv"
            review.write_text(review.read_text().replace("pending", "wrong-scene"))
            self.assertEqual(coverage([out])["captured"], 0)
            image.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "Changed capture"):
                coverage([out])


if __name__ == "__main__":
    unittest.main()
