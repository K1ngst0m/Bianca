"""Synthetic measurement tests. Never require a game, GPU or a display."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from frame_cost import summary, compare
from presentation_cost import presents, gpu_passes, work_budget


class CostTest(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "trace"

    def test_latch_and_pairs(self):
        rows = ["tick,wall_ns,thread_ns,new_calls"]
        rows += [f"{i},10000000,4500000,2" for i in range(30, 136)]
        self.path.write_text("\n".join(rows))
        a = summary(self.path, 5, 134)
        b = summary(self.path, 6)
        self.assertEqual((a["count"], a["calls"], a["hz"], a["misses"]), (100, 200, 100, 0))
        self.assertEqual(compare([a], [a])["tail_increase"], 0)
        self.assertIsNone(compare([a], [a])["within_overhead_budget"])
        self.assertTrue(compare([a]*5, [dict(a, hz=95)]*5)["within_overhead_budget"])
        for slower in (dict(a, hz=94), dict(a, wall_ms={"p99": 10.6})):
            self.assertFalse(compare([a]*5, [slower]*5)["within_overhead_budget"])
        with self.assertRaises(ValueError):
            compare([a], [b])
        del rows[14]
        self.path.write_text("\n".join(rows))
        with self.assertRaises(ValueError):
            summary(self.path, 0)

    def test_work_budget(self):
        latch = dict(hz=100, wall_ms={"p99": 15}, thread_ms={"p99": 9})
        gpu = dict(summed_ms={"p99": 12})
        self.assertIsNone(work_budget(latch, None))
        self.assertTrue(work_budget(latch, gpu))
        self.assertFalse(work_budget(dict(latch, hz=59), gpu))
        self.assertFalse(work_budget(dict(latch, wall_ms={"p99": 17}), gpu))
        self.assertFalse(work_budget(latch, dict(summed_ms={"p99": 17})))

    def test_handoff(self):
        rows = ["begin_ns,end_ns,status"]
        for i in range(101):
            end = (i + 2 + (i > 35)) * 16683333
            rows.append(f"{end - 50000},{end},1")
        self.path.write_text("\n".join(rows))
        a = presents(self.path, 0)
        self.assertEqual((a["count"], a["over"], a["missed"]), (101, 1, 1))
        self.assertEqual(a["api_ms"]["p99"], 0.05)
        for bad in [rows[-1], "9999999999,9999999999,0", "2,1,1"]:
            self.path.write_text("\n".join(rows + [bad]))
            with self.assertRaises(ValueError):
                presents(self.path, 0)

    def test_queue(self):
        # Multiple dispatches in one submission. Frame numbers may repeat.
        end = "1 2 present 30000 1280 720\n"
        raster = "1 2 raster 10000 8 8\n"
        trace = end + (2*raster + end)*100 + raster
        self.path.write_text(trace)
        a = gpu_passes(self.path, 10)
        self.assertEqual(a["summed_ms"]["p99"], 0.5)
        self.assertAlmostEqual(a["mean_pass_ms"]["raster"], 0.2)
        with self.assertRaises(ValueError):
            gpu_passes(self.path, 0)
        self.path.write_text(trace + end.replace("720", "1080"))
        with self.assertRaises(ValueError):
            gpu_passes(self.path, 10)


if __name__ == "__main__":
    unittest.main()
