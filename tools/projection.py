"""Bind the shared DQ5 camera routine after verifying its bytes and translation."""
from hashlib import sha256
from pathlib import Path
import re
import struct

ROUTINE = "3f9fc011c536ccdc894ffeb29acbcf7250ae645c919ab8f1acb7bf02338208de"


def bind(elf: Path, gen: Path):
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
