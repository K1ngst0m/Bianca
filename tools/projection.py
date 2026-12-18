"""Bind the shared DQ5 camera routine after verifying its bytes and translation."""
from hashlib import sha256
from pathlib import Path
import re
import struct

ROUTINE = "3f9fc011c536ccdc894ffeb29acbcf7250ae645c919ab8f1acb7bf02338208de"


def bind_rewards(gen: Path):
    unit = gen / "unit_0027.cpp"
    text = unit.read_text()
    label = "L_0051F7D8:\n"
    include = '#include "units.hpp"\n'
    if not text.startswith(include) or text.count(label) != 1:
        raise ValueError("victory reward binding mismatch")
    if "dq5_victory_rewards" not in text:
        text = text.replace(include, include + '#include "rewards.hpp"\n', 1)
        unit.write_text(text.replace(label, label + '    dq5_victory_rewards(c.r[18].w[0]);\n'))
    (gen / "rewards.hpp").write_bytes(Path(__file__).with_name("rewards.hpp").read_bytes())


def bind(elf: Path, gen: Path):
    bind_rewards(gen)
    image = elf.read_bytes()
    ph = struct.unpack_from("<I", image, 28)[0]
    offset, base = struct.unpack_from("<II", image, ph + 4)
    at = offset + 0x694380 - base
    if sha256(image[at:at+96]).hexdigest() != ROUTINE:
        raise ValueError("unknown camera routine")
    unit = gen / "unit_0085.cpp"
    text = unit.read_text()
    if "dq5_projection" in text:
        return
    match = re.search(r"^L_00694398:\n +c\.f\[0\] = ld32\(\(c\.r\[16\]\.w\[0\] \+ 352u\)\);$", text, re.M)
    if not match:
        raise ValueError("projection load not found in generated unit")
    pos = match.end()
    hook = "\n    c.f[0] = dq5_projection(c.r[16].w[0], c.f[0]);"
    unit.write_text('extern "C" unsigned dq5_projection(unsigned, unsigned);\n'
                    + text[:pos] + hook + text[pos:])
