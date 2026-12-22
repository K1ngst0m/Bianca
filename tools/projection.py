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


def bind_prompts(gen: Path):
    unit = gen / "unit_006C.cpp"
    text = unit.read_text()
    label = "L_00630080:"
    if "dq5_prompt(" in text:
        return
    if text.count(label) != 1:
        raise ValueError("Text layout binding mismatch")
    hook = """L_00630080:
    if (c.r[19].w[0] == 0x81a2 || c.r[19].w[0] == 0x817e || c.r[19].w[0] == 0x81a0 ||
        c.r[19].w[0] == 0x819b || c.r[19].w[0] == 0x826b || c.r[19].w[0] == 0x8271 ||
        c.r[19].w[0] == 'L' || c.r[19].w[0] == 'R' || c.r[19].w[0] == 'o' || c.r[19].w[0] == 0x828f)
        dq5_prompt(c.r[19].w[0], c.r[21].w[0]);"""
    unit.write_text('extern "C" void dq5_prompt(unsigned,unsigned);\n' + text.replace(label, hook))


def bind_rates(gen: Path):
    # Adjust only the existing random decisions after eligibility checks.
    path = gen / "unit_0022.cpp"
    text = path.read_text()
    if "dq5_encounter" not in text:
        branch = "if (t) { goto L_0050A310;"
        if text.count(branch) != 1:
            raise ValueError("Random encounter binding mismatch")
        test = "dq5_encounter(t, c.f[1], c.f[0], c.lo.w[0])"
        path.write_text('extern "C" bool dq5_encounter(bool,unsigned,unsigned,unsigned);\n'
                        + text.replace(branch, branch.replace("(t)", f"({test})")))

    path = gen / "unit_0024.cpp"
    text = path.read_text()
    if "dq5_reward_roll" not in text:
        for pc, reg, divisor in (("5119B8", 2, 17), ("511AB8", 2, 17), ("511CCC", 3, 18)):
            label = f"L_00{pc}:\n"
            if text.count(label) != 1:
                raise ValueError("Random reward binding mismatch")
            call = (f"    c.r[{reg}].d[0] = dq5_reward_roll({reg-1}, c.r[{reg}].w[0], "
                    f"c.lo.w[0], c.r[{divisor}].w[0]);\n")
            text = text.replace(label, label + call)
        path.write_text('extern "C" unsigned dq5_reward_roll(unsigned,unsigned,unsigned,unsigned);\n' + text)


def bind_books(gen: Path):
    for unit, hooks in (
        ("0017", (("4DD4EC", "c.r[2].d[0] = 1;"), ("4DD638", "c.r[2].d[0] = 1;"))),
        ("0018", (("4E10D4", "{ c.r[17].d[0] = 6; c.r[2].d[0] = 1; }"), ("4E11B0", ""))),
        ("0019", (("4E69C8", "goto L_004E6C48;"), ("4E6A04", "goto L_004E6C48;"))),
    ):
        path = gen / f"unit_{unit}.cpp"
        text = path.read_text()
        if 'extern "C" bool dq5_tactics' in text:
            continue
        for pc, action in hooks:
            mark = f"L_00{pc}:\n"
            if text.count(mark) != 1:
                raise ValueError(f"Missing field command hook {pc}")
            call = f"dq5_tactics(0x{pc})"
            text = text.replace(mark, mark + "    " + (f"if ({call}) {action}" if action else call + ";") + "\n")
        path.write_text('extern "C" bool dq5_tactics(unsigned);\n' + text)

    # Use the original task instances, including the church and ending.
    for unit, hooks in (
        ("0071", ((0x644010, 4), (0x644470, 16), (0x644DB0, 16))),
        ("0072", ((0x648220, 4), (0x6482B8, 16))),
    ):
        path = gen / f"unit_{unit}.cpp"
        text = path.read_text()
        if 'extern "C" void dq5_books' in text:
            continue
        for pc, reg in hooks:
            label = f"L_{pc:08X}:\n"
            if text.count(label) != 1:
                raise ValueError(f"Missing adventure log hook {pc:X}")
            condition = "if (c.r[17].w[0] == 41) " if pc in (0x644470, 0x644DB0) else ""
            call = f"    {condition}dq5_books(0x{pc:X}, c.r[{reg}].w[0]);\n"
            text = text.replace(label, label + call)
        path.write_text('extern "C" void dq5_books(unsigned,unsigned);\n' + text)


def bind(elf: Path, gen: Path):
    bind_books(gen)
    bind_rewards(gen)
    bind_rates(gen)
    bind_prompts(gen)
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
