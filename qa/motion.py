"""Regression check for the Tactics foliage replay, with lossless GPU readback.

Use 'python qa/motion.py instrument path/to/runtime/src/gs/gpu/gpu.cpp'
to write a temporary translation unit beside gpu.cpp. Compile it in place of
gpu.cpp for this diagnostic build only. Set DQ5_SAMPLE_LOG=1 and enable PS2_BLIT_CHECK with blit.wgsl,
PS2_GPU_PROFILE=39260,40550,profile and a 1280x720 fullscreen surface.
Run each FPS/scale pair from a separate after-{fps}-{scale} directory with
stderr in log. Replay the English frame 39060 save with wide DS translation,
pressing up/right/circle/up/up/up/down/up for six ticks each at 39090, 39115,
39150, 39200, 39225, 39250, 39305, 39348. Stop after >=600 profiled presents.
Run 'python qa/motion.py check DIRECTORY' to compare against the 30 FPS runs.
Never use the synchronous readback build to measure frame timing.
"""

import argparse
import json
import re
from pathlib import Path

RATES = ("30", "60", "90", "120", "144", "165", "240", "unlimited")
SIZE = 86 * 38 * 4


def instrument(source):
    code = source.read_text()
    anchor = "std::uint64_t differ = 0, hash = 1469598103934665603ull;"
    if code.count(anchor) != 1:
        raise ValueError("Cannot identify the blit_check readback")
    capture = """
        if (w == 1280 && h == 720) {
            static auto file = std::fopen("roi", "wb");
            if (!file) std::abort();
            for (int y = 164; y < 202; ++y)
                if (std::fwrite(b + row * y + 265 * 4, 4, 86, file) != 86) std::abort();
        }"""
    output = source.with_name("gpu_motion_qa.cpp")
    with output.open("x") as f:
        f.write(code.replace(anchor, anchor + capture))
    print(output)


def check(root):
    results = []
    for scale in (1, 2):
        reference = None
        for fps in RATES:
            path = root / f"after-{fps}-{scale}"
            log = (path / "log").read_text()
            pixels = (path / "roi").read_bytes()
            hashes = re.findall(r"\[blit-check\] frame \d+: 0 of 921600 .*?picture hash (\w+)", log)
            if len(hashes) < 600 or len(pixels) != SIZE * len(hashes):
                raise ValueError(f"{path}: incomplete or invalid readback")
            if (f"[preferences] fps {fps} " not in log.lower()
                    or f"[preferences] scale {scale} " not in log
                    or "[state] loaded frame 39060" not in log
                    or "frame limit reached" not in log):
                raise ValueError(f"{path}: unexpected configuration or early exit")
            if fps != "30" and " sample 1 " not in log:
                raise ValueError(f"{path}: no intermediate poses in DQ5_SAMPLE_LOG=1")
            if reference is None:
                reference = pixels[:SIZE]
            bad = [i for i in range(len(hashes)) if pixels[i * SIZE:(i + 1) * SIZE] != reference]
            results.append(dict(scale=scale, fps=fps, presents=len(hashes),
                                distinct=len(set(hashes)), anomalies=len(bad), first=bad[:5]))
    print(json.dumps(results, indent=2))
    return any(row["anomalies"] for row in results)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["instrument", "check"])
    parser.add_argument("path", type=Path)
    args = parser.parse_args()
    if args.mode == "instrument":
        instrument(args.path)
    else:
        raise SystemExit(int(check(args.path)))
