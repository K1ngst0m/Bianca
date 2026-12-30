"""Check that features cannot bind new guest sites behind the adapter's back."""
from pathlib import Path
import re
import unittest

from stage_runtime import HEADERS, ROOT, FRAGMENTS, assemble


class Boundaries(unittest.TestCase):
    def test_features(self):
        access = re.compile(r"\b(?:ld|st)(?:8|16|32|64)\s*\(|\bg_ram\b|\bL_[0-9A-F]{8}\b|"
                            r"ps2/(?:memory|generated)\.hpp|\b(?:iop::mcfs|machine_state)\b|"
                            r"\bdetail::Memory\b|\bAdapter::observe\b|\bPS2STATE|"
                            r"\.(?:word|half|read<[^>]+>)\s*\(\s*0x[0-9a-fA-F]{6}")
        features = [name for name in HEADERS if name.startswith(("pc/", "models/", "shaders/"))]
        features.extend(["engine/party.hpp", "engine/party.cpp", "engine/sidecar.hpp", "engine/sidecar.cpp",
                         "engine/story.hpp", "engine/milestones.inc", "engine/travel.hpp", "engine/scenarios.hpp", "engine/field.hpp", "engine/line.hpp", "engine/voices.hpp",
                         "engine/branches.hpp", "engine/conditions.hpp", "engine/landmarks.hpp", "engine/exhibition.hpp", "engine/supplies.hpp", "engine/reactions.hpp", "engine/stage.hpp", "engine/rules.hpp", "engine/program.hpp", "engine/appearance.hpp", "engine/scripts.hpp",
                         "engine/bestiary.hpp", "engine/encounter.hpp", "engine/party_context.hpp", "tools/session_semantics.hpp",
                         "engine/extensions.hpp", "engine/port.hpp", "tools/rewards.hpp", "tools/party_example.hpp"])
        for name in features:
            with self.subTest(module=name):
                self.assertNotRegex((ROOT / name).read_text(), access)

    def test_shader_bindings(self):
        markers = [f"// bianca:{name}\n" for name in FRAGMENTS]
        src = "".join(markers)
        expected = "".join((ROOT / f"shaders/{k}.wgsl").read_text() for k in FRAGMENTS)
        profile = (ROOT / "pc/window_profile.hpp").read_text()
        def constant(match):
            name = match[1].lower()
            return re.search(rf"constexpr float {name} = ([0-9.]+)f;", profile)[1]
        self.assertEqual(assemble(src), re.sub(r"RIM_(\w+)_VALUE", constant, expected))
        for marker in markers:
            with self.assertRaises(ValueError):
                assemble(src + marker)
            with self.assertRaises(ValueError):
                assemble(src.replace(marker, ""))
        with self.assertRaises(ValueError):
            assemble(src + "// bianca:unbound\n")

    def test_inventory(self):
        for directory in ("pc", "models"):
            files = {p.relative_to(ROOT).as_posix() for p in (ROOT / directory).iterdir()
                     if p.suffix in (".hpp", ".inc")}
            self.assertEqual(files, {p for p in HEADERS if p.startswith(directory + "/")})
        for path in HEADERS:
            self.assertTrue((ROOT / path).is_file(), path)


if __name__ == "__main__":
    unittest.main()
