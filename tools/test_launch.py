"""Check the launcher vocabulary without starting a game or touching a profile."""
import json
from pathlib import Path
import runpy
import shutil
import struct
import subprocess
import sys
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
            prefs = Path(temp) / "preferences.ini"
            for setting, expected in [("", "0"), ("translation 0 1", "1"), ("translation 0 2", "0")]:
                prefs.write_text("scale 1 2\n" + setting + "\n")
                args = [path, "--test-story", prefs.with_name("keys.ini")]
                self.assertEqual(subprocess.check_output(args, text=True), expected)
                self.assertEqual(prefs.read_text(), "scale 1 2\n" + setting + "\n")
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

    def test_card_recovery(self):
        entry = runpy.run_path(str(ROOT / "tools/dq5.py.in"))
        manage = entry["cards"]
        manage.__globals__.update(PROBE=self.binder.with_name("disc-probe"), event=lambda *a, **k: None)
        with tempfile.TemporaryDirectory() as tmp:
            profile = Path(tmp)
            card = profile / "card.ps2"
            card.write_bytes(b"\xff" * 0x840000)
            digest = entry["sha"](card)
            manage(profile, False, None)
            original = profile / "backups" / (digest + ".ps2")
            self.assertTrue(original.exists())
            # Neither an interrupted write nor a zero-filled file can become
            # a new trusted backup merely by hashing it.
            for damaged in (b"partial", bytes(0x840000)):
                card.write_bytes(damaged)
                bad = entry["sha"](card)
                with self.assertRaises(ValueError):
                    manage(profile, False, None)
                manage(profile, True, None)
                self.assertFalse((original.parent / (bad + ".ps2")).exists())
                self.assertEqual(card.read_bytes(), damaged)
                manage(profile, False, digest)
                self.assertEqual(entry["sha"](card), digest)
                self.assertEqual((profile / "recovery" / (bad + ".damaged")).read_bytes(), damaged)
            (profile / "card.backups").mkdir()
            original.rename(profile / "card.backups" / "card_previous.ps2")
            card.unlink()
            manage(profile, False, digest)
            self.assertEqual(entry["sha"](card), digest)

    def test_overlay_transfers(self):
        # A single synthetic constructor is common to every edition.
        elf = bytearray(1024)
        def put(offset, value):
            struct.pack_into("<I", elf, offset, value)
        put(24, 0x480008)
        put(28, 52)
        for offset, value in [(0, 1), (4, 0), (8, 0x480000), (16, len(elf))]:
            put(52 + offset, value)
        for offset, reg, low in [(0x270, 4, 768), (0x274, 5, 772)]:
            put(offset, ((0x3c00 + reg) << 16) | 0x48)
            put(offset + 16, ((0x2400 + reg * 33) << 16) | low)
        put(768, 0x480100)
        with tempfile.TemporaryDirectory() as temp:
            source, target = Path(temp) / "boot", Path(temp) / "entries"
            source.write_bytes(elf)
            for lang in ("ar", "ja", "en", "zh", "es", "it", "ko"):
                subprocess.run([self.binder, "entries", source, target, lang], check=True)
                expected = ["480100"]
                if lang == "ar":
                    expected += ["b9e000_text:750", "bf9000_text:e1c", "bf9000_text:1830"]
                self.assertEqual(target.read_text().splitlines(), expected)

    def test_text_overlays(self):
        # The Arabic text renderer lives outside the boot program.
        # Keep other editions empty and reject partial or reused input.
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "data"
            def extract(lang, dest):
                return subprocess.run([self.binder, "overlays", lang, source, root / dest],
                                      capture_output=True)
            for lang in ("ja", "zh", "en"):
                extract(lang, lang).check_returncode()
                self.assertFalse(list((root / lang).iterdir()))
            source.write_bytes(b"short")
            self.assertNotEqual(extract("ar", "bad").returncode, 0)
            self.assertNotEqual(extract("ko", "short").returncode, 0)
            if sys.platform == "win32":
                return  # Avoid creating a large, non-sparse test file.
            with source.open("wb") as disc:
                disc.seek(0x4cffc000 + 0xbf8600 - 0xb30000)
                disc.write(bytes(range(256)) * 4)
            extract("it", "it").check_returncode()
            self.assertEqual((root / "it/bf8600_text.bin").read_bytes(), bytes(range(256)) * 4)
            windows = {0xb9e000: bytes(range(256)) * 32, 0xbf9000: b"x" * 0x7000}
            with source.open("wb") as disc:
                for address, data in windows.items():
                    disc.seek(0xd643a000 + address - 0xb30000)
                    disc.write(data)
            extract("ar", "ar").check_returncode()
            # Dynamic text buffers must not become executable entry points.
            # Both edits belong to the analysis copy, never to the disc.
            image = bytearray(windows[0xbf9000])
            with source.open("rb") as disc:
                disc.seek(0xd643a000 + 0xbf9000 - 0xb30000)
                self.assertEqual(disc.read(len(image)), image)
            for offset in (0x3300, 0x3800):
                struct.pack_into("<I", image, offset, 0x48000000)
            windows[0xbf9000] = bytes(image)
            self.assertEqual({int(p.name.split("_")[0], 16): p.read_bytes()
                              for p in (root / "ar").iterdir()}, windows)
            self.assertNotEqual(extract("ja", "ar").returncode, 0)
            # The Korean text resource carries one window of its own.
            image = bytes(range(251)) * 89
            with source.open("r+b") as disc:
                disc.seek(0x8b402000 + 0xb3a000 - 0xb20000)
                disc.write(image)
            extract("ko", "ko").check_returncode()
            self.assertEqual({p.name: p.read_bytes() for p in (root / "ko").iterdir()},
                             {"b3a000_text.bin": image[:0x5688]})

    def test_vector_setup(self):
        # A synthetic catalogue, with one split upload and six replaceable banks.
        data = bytearray(0x230000)
        base, table = 0x480000, 0x229350
        def words(pos, *values):
            struct.pack_into("<" + "I" * len(values), data, pos, *values)
        words(28, 52)
        words(52, 1, 0, base, 0, len(data))
        words(0x225400, 0x60000002, 0, 0x01000101, 0x6c0103f4)
        words(0x225420, 0x11000000, 0x4a010000, 7, 8)
        for i in range(23):
            slot = min(i, 16)
            start = 0x1000 + 0x1000 * i
            target = 16 if i == 0 else 300 + slot * 4
            words(table + 12 * i, base + start, (target << 16) | i, slot)
            words(start, 0x60000000 | (129 if not i else 1), 0, 0x11000000,
                  0x4a000000 | (0 if not i else 1 << 16) | target, i + 1, 0)
            if i == 0:
                words(start + 16 + 2048, 0, 0x4a010110, 91, 0)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            def extract(name):
                (root / "elf").write_bytes(data)
                return subprocess.run([self.binder, "vectors", root / "elf", root / name],
                                      capture_output=True)
            self.assertEqual(extract("valid").returncode, 0)
            images = [p.read_bytes() for p in sorted((root / "valid").glob("*.bin"))]
            self.assertEqual(len(images), 24)
            self.assertTrue(all(len(b) == 16384 and b[0] == 7 and b[272 * 8] == 91 for b in images))
            self.assertEqual([b[364 * 8] for b in images[-7:]], list(range(17, 24)))
            for i, (pos, value) in enumerate(((table, base - 1), (table + 8, 17),
                                               (0x1814, 0x4a010111), (0x1000, 0x60000001),
                                               (0x225424, 0x4a010800), (52 + 16, 100))):
                old = data[pos:pos + 4]
                words(pos, value)
                dest = "bad" + str(i)
                self.assertNotEqual(extract(dest).returncode, 0)
                self.assertFalse(list((root / dest).glob("*.bin")))
                data[pos:pos + 4] = old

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

    def test_font_style_is_independent(self):
        for mode in ("hd", "240p", "240i"):
            for layout in ("wide", "compat"):
                args = ("--mode", mode, "--ui-layout", layout, "--crt")
                defaults, on, off = self.plan(*args)
                self.assertEqual(defaults.pop("DQ5_FONT_STYLE"), "")
                for style in ("hd", "ds"):
                    values, enabled, disabled = self.plan(*args, "--font-style", style)
                    self.assertEqual(values.pop("DQ5_FONT_STYLE"), style)
                    self.assertEqual((values, enabled, disabled), (defaults, on, off))
        for args in [("--font-style",), ("--font-style=pixel",), ("--font-style=DS",)]:
            self.plan(*args, valid=False)

    def test_font_size(self):
        for style in ("ds", "hd"):
            for value in ("85", "100", "110", "120"):
                env, _, _ = self.plan("--font-size", value, "--font-style", style)
                self.assertEqual((env["DQ5_FONT_SIZE"], env["DQ5_FONT_STYLE"]), (value, style))
        for args in [("--font-size",), ("--font-size=0",), ("--font-size=120%",),
                     ("--font-size", "85", "--font-size=100")]:
            self.plan(*args, valid=False)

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
        for key in ("PS2_EE_LIVE", "PS2_VU_LIVE", "PS2_IOP_LIVE"):
            self.assertEqual(values[key], "0")
        values, on, off = self.plan("--mode", "hd", "--mask", "0", "--scan", "1", mode="custom")
        self.assertEqual(values["PS2_SCALE"], "2")
        self.assertTrue(on and off)
        self.assertEqual(on.replace(b"CRT = true", b"CRT = false"), off)
        self.assertNotIn(b"@SCAN@", on)
        values, on, off = self.plan(mode="headless", shader=b"")
        self.assertFalse(on or off or values["DQ5_EXPERIMENTAL_WIDE"])
        self.assertNotIn("DQ5_PC_MENU", values)
        self.assertEqual(self.plan("--wide", mode="headless")[0]["DQ5_EXPERIMENTAL_WIDE"], "1")
        for args in [("--font-style", "ds", "--font-style", "hd"), ("--fps", "30", "--fps", "60"), ("--model", "../path"),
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
                (["--font-style=ds", "--font-size=110"], dict(font_style="ds", font_size="110")),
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
    if (std::string_view(argv[1]) == "--test-story") {
        launch::Plan plan;
        std::cout << plan.dsEnglish(argv[2], false, true);
        if (plan.dsEnglish(argv[2], true, true)) return 4;   // RecompLauncher chose Disc text
        if (plan.dsEnglish(argv[2], false, false)) return 5; // US data unavailable
        plan.find("--translation")->set("original");
        if (plan.dsEnglish(argv[2], false, true)) return 6;
        launch::Plan english;
        english.find("--translation")->set("ds-en");
        if (!english.dsEnglish(argv[2], true, true) || !english.dsEnglish(argv[2], false, true)) return 7;
        return 0;
    }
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
