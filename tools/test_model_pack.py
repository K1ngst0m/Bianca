"""Disc-free tests and a small, original two-material OBJ example."""

import copy
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

from PIL import Image

if __package__:
    from . import model_pack as pack
else:
    import model_pack as pack


def sample(folder):
    """A jointed diamond with eight flat faces and two color schemes."""
    folder.mkdir(parents=True)
    points = [(0, 1, 0), (0, 0, 0), (.25, .5, 0), (0, .5, .25),
              (-.25, .5, 0), (0, .5, -.25)]
    lines = [f"v {x} {y} {z}" for x, y, z in points]
    lines += ["vt 0.5 1", "vt 0 0", "vt 1 0"]
    for half, material in enumerate(("top", "base")):
        lines.append("usemtl " + material)
        for side, (x, z) in enumerate(((2, 2), (-2, 2), (-2, -2), (2, -2))):
            lines.append(f"vn {x / 3} {(1 - 2 * half) / 3} {z / 3}")
            a, b = 3 + side, 3 + (side + 1) % 4
            if not half:
                a, b = b, a
            normal = 1 + side + 4 * half
            lines.append(f"f {half + 1}/1/{normal} {a}/2/{normal} {b}/3/{normal}")
    (folder / "diamond.obj").write_text("\n".join(lines) + "\n", encoding="ascii")
    for name, color in [("red", (230, 45, 10)), ("blue", (15, 90, 220)), ("base", (45, 55, 70))]:
        image = Image.new("RGBA", (8, 8), (*color, 255))
        for x in range(8):
            image.putpixel((x, 0), (255, 245, 180, 255))
        image.putpixel((0, 7), (0, 0, 0, 0))
        image.save(folder / (name + ".png"))
    recipe = {
        "version": 1,
        "target": "bianca-adult-normal",
        "pivots": {name: [0, .5, 0] for name in pack.BONES},
        "obj": "diamond.obj",
        "weights": [{"head": 1}, {"hips": 1}] + [{"hips": .25, "chest": .75}] * 4,
        "variants": {name: {"top": name + ".png", "base": "base.png"}
                     for name in ("red", "blue")},
    }
    (folder / "model.json").write_text(json.dumps(recipe, indent=2) + "\n", encoding="ascii")
    return recipe


class ModelPackTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name).resolve() / "example"
        self.recipe = sample(self.base)
        self.source = self.base / "model.json"
        self.output = self.base / "out" / "active.bmodel"

    def test_wire_format_and_variants(self):
        red, blue = (pack.encode(self.recipe, self.base, v) for v in ("red", "blue"))
        self.assertEqual(struct.unpack_from("<8s5I", red), (b"BIAMOD01", 1, 2, 24, 8, 21))
        self.assertEqual(red[28:280], struct.pack("<3f", 0, .5, 0) * 21)
        first = struct.unpack_from("<16f", red, 280)
        self.assertEqual(first[:3], (0, 1, 0))
        self.assertEqual(first[6:], (.5, 0, 5, 0, 0, 0, 1, 0, 0, 0))
        self.assertEqual(struct.unpack_from("<8f", red, 280 + 64 + 32),
                         (1, 3, 0, 0, .25, .75, 0, 0))
        start = 280 + 24 * 64
        for i in range(8):
            self.assertEqual(struct.unpack_from("<4I", red, start + i * 16),
                             (3 * i, 3 * i + 1, 3 * i + 2, int(i < 4)))
        pixel = start + 8 * 16
        self.assertEqual(red[:pixel + 264], blue[:pixel + 264])
        self.assertNotEqual(red[pixel + 264:], blue[pixel + 264:])
        for offset, color in ((pixel, "base"), (pixel + 264, "red")):
            self.assertEqual(struct.unpack_from("<2I", red, offset), (8, 8))
            with Image.open(self.base / (color + ".png")) as image:
                self.assertEqual(red[offset + 8:offset + 264], image.tobytes())
        self.assertEqual(len(red), pixel + 528)

    def indexed(self):
        recipe = copy.deepcopy(self.recipe)
        recipe["vertices"], recipe["triangles"] = pack.read_obj(
            self.base / recipe.pop("obj"), recipe.pop("weights"))
        return recipe

    def test_indexed_source_matches_obj(self):
        self.assertEqual(pack.encode(self.indexed(), self.base, "red"),
                         pack.encode(self.recipe, self.base, "red"))

    def test_reject_invalid_data(self):
        for key, value in [
            ("version", 2), ("target", "other"), ("obj", "../other.obj"),
            ("weights", []), ("pivots", {}), ("variants", {"red": {}}),
        ]:
            with self.subTest(key=key), self.assertRaises((ValueError, OSError)):
                pack.encode({**self.recipe, key: value}, self.base, "red")
        for field, value in [(1, float("nan")), (0, 3), (4, float("inf")), (3, 0),
                             (7, -17), (8, {"bad": 1}), (8, {"root": True}),
                             (8, {"head": 1.1, "root": -.1}), (8, {"chest": .9}),
                             (8, {bone: .2 for bone in pack.BONES[:5]})]:
            recipe = self.indexed()
            recipe["vertices"][0][field] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                pack.encode(recipe, self.base, "red")
        for face in [[0, 1, 1, "top"], [0, 1, 24, "top"], [0, -1, 2, "top"], [0, 1, 2, "bad"]]:
            recipe = self.indexed()
            recipe["triangles"][0] = face
            with self.subTest(face=face), self.assertRaises(ValueError):
                pack.encode(recipe, self.base, "red")

    def test_invalid_obj_and_texture(self):
        path = self.base / "diamond.obj"
        original = path.read_text(encoding="ascii")
        for face in ["f 1//1 2//1 3//1", "f 0/1/1 2/2/1 3/3/1", "f 1/1/1 2/2/1 3/3/1 4/3/1"]:
            path.write_text(original + face, encoding="ascii")
            with self.assertRaises(ValueError):
                pack.encode(self.recipe, self.base, "red")
        path.write_text(original, encoding="ascii")
        with self.assertRaisesRegex(ValueError, "budget"):
            pack.texture(self.base / "red.png", 63)
        Image.new("RGB", (3, 2)).save(self.base / "red.png")
        with self.assertRaisesRegex(ValueError, "power of two"):
            pack.encode(self.recipe, self.base, "red")

    def test_staging_and_errors(self):
        pack.build(self.source, "red", self.output)
        previous = self.output.read_bytes()
        with self.assertRaisesRegex(ValueError, "overwrite"):
            pack.build(self.source, "blue", self.output)
        with self.assertRaisesRegex(ValueError, "unknown variant"):
            pack.build(self.source, "green", self.output, replace=True)
        self.assertEqual(self.output.read_bytes(), previous)
        pack.build(self.source, "blue", self.output, replace=True)
        self.assertNotEqual(self.output.read_bytes(), previous)
        with self.assertRaisesRegex(ValueError, "slug"):
            pack.build(self.source, "blue", self.base / "bad_name.bmodel")
        self.source.write_text('{"target":1,"target":2}', encoding="ascii")
        with self.assertRaisesRegex(ValueError, "duplicate"):
            pack.build(self.source, "red", self.output, replace=True)

    def test_file_boundaries(self):
        other = self.base.parent / "outside.png"
        Image.new("RGB", (2, 2)).save(other)
        for name in ("../outside.png", str(other)):
            self.recipe["variants"]["red"]["base"] = name
            with self.assertRaises(ValueError):
                pack.encode(self.recipe, self.base, "red")
        self.recipe["variants"]["red"]["base"] = "base.png"
        self.recipe["variants"]["blue"]["extra"] = "red.png"
        with self.assertRaisesRegex(ValueError, "materials"):
            pack.encode(self.recipe, self.base, "red")

    def test_limits(self):
        recipe = self.indexed()
        for key in ("vertices", "triangles"):
            data = {**recipe, key: [recipe[key][0]] * 65536}
            with self.assertRaisesRegex(ValueError, "65535"):
                pack.encode(data, self.base, "red")
        recipe["pivots"]["head"][0] = 2.01
        with self.assertRaisesRegex(ValueError, "head"):
            pack.encode(recipe, self.base, "red")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--sample":
        sample(Path(sys.argv[2]))
    else:
        unittest.main()
