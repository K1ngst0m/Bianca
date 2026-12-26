"""Check the launcher vocabulary without starting a game or touching a profile."""
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
import unittest
from types import SimpleNamespace

from sources import EDITIONS, OPTIONS, build_version, verified_edition

ROOT = Path(__file__).resolve().parents[1]


class LaunchTests(unittest.TestCase):
    def test_pairs(self):
        for language, (_, disc, elf, sector, size) in EDITIONS.items():
            self.assertEqual(language, verified_edition(disc, elf))
            self.assertLess(sector * 2048, size)
            for candidate, (_, _, other, _, _) in EDITIONS.items():
                if candidate != language:
                    with self.assertRaises(ValueError):
                        verified_edition(disc, other)

    def test_manifest(self):
        manifest = json.loads((ROOT / "recomplauncher.json").read_text())
        settings = {row["id"]: [choice["args"] for choice in row["choices"]]
                    for row in manifest["settings"]}
        names = {"crt-preset": "crt", "ui-layout": "layout"}
        for name, (_, default, values) in OPTIONS.items():
            offered = settings[names.get(name, name.replace("-", "_"))]
            mapped = [default if not args else "hyllian" if args == ["--crt"] else args[-1]
                      for args in offered]
            self.assertEqual(set(values), set(mapped) - {None})
            self.assertEqual(default, mapped[0])
            self.assertTrue(all(not args or args[0] == "--" + name or
                                (name == "crt-preset" and args == ["--crt"]) for args in offered))
        self.assertEqual({c[-1] for c in settings["language"] if c}, set(EDITIONS))
        version = (ROOT / "linux/version").read_text().strip()
        self.assertEqual(set(manifest["prepare"]["done"]),
                         {"{data}/game/" + file for file in
                          ("ready-" + version, "library-" + version, "play", "disc.iso")})

    def test_native_contract(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "options"
            subprocess.run([shutil.which("c++"), "-std=c++20", "-I", ROOT, "-x", "c++", "-", "-o", path],
                           input=CPP, text=True, check=True)
            defaults = {k: v or "-" for k, v, _ in OPTIONS.values() if k}
            for name, (key, default, values) in OPTIONS.items():
                for index, value in enumerate(values):
                    out = subprocess.check_output([path, "--" + name, value], text=True).splitlines()
                    self.assertEqual(int(out[0]), index)
                    env = dict(line.split() for line in out[1:])
                    self.assertEqual(env, defaults | ({key: value} if key else {}))
                for invalid in ("", "1.5", "0 1", "unknown"):
                    self.assertNotEqual(subprocess.run([path, "--" + name, invalid]).returncode, 0)


class SessionPlanTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        work = tempfile.TemporaryDirectory()
        cls.addClassCleanup(work.cleanup)
        cls.binder = Path(work.name) / "native-bind"
        subprocess.run([shutil.which("c++"), "-std=c++20", ROOT / "tools/native_bind.cpp",
                        "-o", cls.binder], check=True)
        cls.shader = (ROOT / "shaders/display.wgsl").read_bytes()

    def plan(self, *args, mode="standard", valid=True, shader=None):
        result = subprocess.run([self.binder, "plan", mode, *args], capture_output=True,
                                input=self.shader if shader is None else shader)
        if not valid:
            self.assertNotEqual(result.returncode, 0, args)
            self.assertFalse(result.stdout)
            return
        self.assertEqual(result.returncode, 0, result.stderr)
        raw, on, off = result.stdout.split(b"\0")
        return dict(line.split("=", 1) for line in raw.decode("ascii").splitlines()), on, off

    def test_launch_policy(self):
        values, on, off = self.plan("--mode=240i", "--compat", "--crt-preset", "ZFAST-CRT",
                                    "--game-speed", "4", "--models", "--r3-speed")
        for key, value in {"DQ5_EXPERIMENTAL_WIDE": "1", "DQ5_COMPAT": "1", "DQ5_R3_SPEED": "1",
                           "DQ5_CRT_ON": "1", "DQ5_CRT_PRESET": "1", "DQ5_GAME_SPEED": "4",
                           "DQ5_FIELDS": "1", "DQ5_RETRO": "1", "PS2_SCALE": "1",
                           "PS2_PRESENT_SKIP": "0", "PS2_TEST_CARD_DIRTY": ""}.items():
            self.assertEqual(values[key], value)
        self.assertIn(b"const FIELDS = true", on)
        self.assertFalse(off)
        self.assertNotIn("PS2_EE_LIVE", values)
        values, on, off = self.plan("--mode", "hd", "--mask", "0", "--scan", "1", mode="custom")
        self.assertEqual(values["PS2_SCALE"], "2")
        self.assertTrue(on and off)
        self.assertEqual(on.replace(b"CRT = true", b"CRT = false"), off)
        self.assertNotIn(b"@SCAN@", on)
        values, on, off = self.plan(mode="headless", shader=b"")
        self.assertFalse(on or off or values["DQ5_EXPERIMENTAL_WIDE"])
        self.assertNotIn("DQ5_PC_MENU", values)
        self.assertEqual(self.plan("--wide", mode="headless")[0]["DQ5_EXPERIMENTAL_WIDE"], "1")
        for args in [("--fps", "30", "--fps", "60"), ("--model", "../path"),
                     ("--models", "--model", "other"), ("--scan", "NaN"),
                     ("--mask", "-1"), ("--mode",), ("--exp=9",), ("--model=",)]:
            self.plan(*args, valid=False)
        self.plan("--r3-speed", mode="headless", valid=False)
        self.plan("--crt-preset", "hyllian", mode="custom", valid=False)
        self.plan("--crt", mode="raw", valid=False)
        self.plan(mode="custom", shader=b"@CRT@", valid=False)

    def test_preparation_receipts(self):
        entry = runpy.run_path(str(ROOT / "tools/dq5.py.in"))
        prepared = entry["prepared"]
        build = build_version(ROOT)
        _, disc, elf, _, _ = EDITIONS["ja"]
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            prepared.__globals__.update(PROBE=self.binder.with_name("disc-probe"), WORK=work)
            port = work / "ports" / elf
            player = port / "build/ps2run"
            player.parent.mkdir(parents=True)
            player.write_bytes(b"test")
            player.chmod(0o700)
            binary = entry["sha"](player)
            marker = port / ("ready-" + build)
            receipt = subprocess.check_output([self.binder, "receipt", build, disc, binary])
            self.assertEqual(receipt, f"{build}\n{disc}\n{binary}\n".encode())
            self.assertFalse(prepared("ja"))
            for bad in (receipt[:-1], receipt + b"1", receipt + b" " * 300, receipt.replace(
                    binary.encode(), b"z" * 64), receipt.replace(disc.encode(), EDITIONS["en"][1].encode()),
                    b"1" + receipt):
                marker.write_bytes(bad)
                self.assertFalse(prepared("ja"))
            marker.write_bytes(receipt)
            self.assertEqual(prepared("ja"), binary)
            self.assertFalse(prepared("zh"))
            player.write_bytes(b"interrupted replacement")
            self.assertNotEqual(prepared("ja"), entry["sha"](player))
            marker.rename(port / "other")
            marker.symlink_to("other")
            self.assertFalse(prepared("ja"))
            for values in [("0", disc, binary), (build, disc, "x"), (build, "-", binary)]:
                bad = subprocess.run([self.binder, "receipt", *values], capture_output=True)
                self.assertNotEqual(bad.returncode, 0)
                self.assertEqual(bad.stdout, b"")

    def test_source_handoff(self):
        configure = runpy.run_path(str(ROOT / "tools/dq5.py.in"))["configure"]
        with tempfile.TemporaryDirectory() as tmp:
            profile = Path(tmp)
            configure.__globals__.update(PROBE=self.binder.with_name("disc-probe"), WORK=profile)
            (profile / "crt").mkdir()
            common = {flag.replace("-", "_"): default for flag, (_, default, _) in OPTIONS.items()}
            common.update(model=None, scan=None, mask=None, crt=False, fullscreen=False,
                          headless=False, shader=None, crt_template=None, compat=False,
                          experimental_wide=False, r3_speed=False)
            for flags, changes in [
                ([], {}),
                (["--mode=hd", "--crt", "--wide"], dict(mode="hd", crt=True, experimental_wide=True)),
                (["--mode=240i", "--scan=0.5", "--mask=0", "--r3-speed", "--compat",
                  "--crt-preset=crt-beans-rgb", "--game-speed=4", "--exp=8", "--gold=6"],
                 dict(mode="240i", scan=0.5, mask=0, r3_speed=True, compat=True,
                      crt_preset="crt-beans-rgb", game_speed="4", exp="8", gold="6")),
                (["--fps=30", "--ui-layout=compat"], dict(headless=True, fps="30", ui_layout="compat"))
            ]:
                args = SimpleNamespace(**(common | changes))
                values, on, off = self.plan(*flags, mode="headless" if args.headless else "standard")
                actual = dict.fromkeys(values, "stale")
                configure(args, profile, actual)
                if not args.headless:
                    self.assertEqual(Path(actual.pop("DQ5_CRT_SHADER")).read_bytes(), on)
                    self.assertNotIn("PS2_BLIT_SHADER", actual)
                    self.assertFalse(off)
                    self.assertEqual(actual.pop("DQ5_CRT_DIR"), str(profile / "crt"))
                self.assertEqual(actual, {key: val for key, val in values.items() if val})
            for bad in (dict(exp="9"), dict(scan=2), dict(mask=-1), dict(game_speed="2.5"),
                        dict(headless=True, mode="240i"), dict(model="../other")):
                with self.assertRaises(ValueError):
                    configure(SimpleNamespace(**(common | bad)), profile, {})

    def test_resource_scope(self):
        with tempfile.TemporaryDirectory() as tmp:
            data = Path(tmp) / "DATA"
            data.mkdir()
            args = [self.binder, "resources", tmp]
            self.assertNotEqual(subprocess.run(args, capture_output=True).returncode, 0)
            (data / "a").write_bytes(b"synthetic")
            self.assertEqual(subprocess.check_output(args), b"DATA/a\x00")
            (data / "b").symlink_to("a")
            self.assertNotEqual(subprocess.run(args, capture_output=True).returncode, 0)


CPP = r"""
#include "tools/options.hpp"
#include "pc/rates.hpp"
#include <iostream>
int main(int argc, char **argv) try {
    launch::Options options;
    auto *row = options.find(argv[1]);
    if (!row) return 2;
    row->set(argv[2]);
    for (auto flag : rates::flags)
        if (row->flag == std::string_view(flag) && rates::parse(row->value) != row->index()) return 3;
    std::cout << row->index() << '\n';
    options.apply([](auto key, auto value){ std::cout << key << ' ' << value << '\n'; },
                  [](auto key){ std::cout << key << " -\n"; });
} catch (std::invalid_argument &) {return 1;}
"""

if __name__ == "__main__":
    unittest.main()
