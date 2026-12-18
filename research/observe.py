"""Read a local JP test segment, without loading it into the game or writing files."""
import argparse
import hashlib
import json
import math
import re
import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / ".local/test/pc/jp-d878416f"
DISC = "d878416ff6f135de5ea98ef08f2b28e94f5705c75b86d2e1f360a2c86d1864a1"
JP_MARKER = "e2d2eef388ff733e1e40330a142ac2c04335b3abd8dd04970ef0e421ccafb15c"
EE = 0x5C4  # PS2STATE v12 on the tested x86-64 build
VIEWS = {
    0x72B880: ("local", 0x81B480, 0x7100B0),
    0x72CF80: ("world", 0x81A770, 0x710960),
    0x747780: ("battle", 0x81A9A0, 0x712370),
}


def segment(name):
    if not re.fullmatch(r"[A-Za-z0-9_-]+", name) or (ROOT / name).is_symlink():
        raise ValueError("invalid segment name")
    return ROOT / name


def snapshot(name):
    path = segment(name)
    proof = json.loads((path / "proof.json").read_text())
    if proof["source"] != DISC or proof["id"] != name:
        raise ValueError("expected matching JP segment")
    raw = path / "end.state"
    if raw.exists():
        data = raw.read_bytes()
    else:
        patch, = path.glob("*.delta.zst")
        base = segment(patch.name.removesuffix(".delta.zst")) / "end.state"
        data = subprocess.check_output(["zstd", "-qd", "--patch-from=" + str(base), "-c", str(patch)])
    if hashlib.sha256(data).hexdigest() != proof["state"]:
        raise ValueError("snapshot SHA256 mismatch")
    ram = memoryview(data)[EE:EE + 0x2000000]
    if (data[:12] != b"PS2STATE\x0c\0\0\0" or len(ram) != 0x2000000
            or hashlib.sha256(ram[0x6DB880:0x6DB900]).hexdigest() != JP_MARKER):
        raise ValueError("unknown state layout or ELF")
    return proof, ram


def nearby(ram, origin, limit):
    """Cross-check the compact list against active scene objects. Slots are local."""
    count = struct.unpack_from("<I", ram, 0x8E476C)[0]
    total = struct.unpack_from("<I", ram, 0x7FB7B8)[0]
    if not 1 <= count <= total <= 256 or count > 128:
        return None
    # Village cutscenes can retain an older compact list.
    first = struct.unpack_from("<3f", ram, 0x8E4770)
    if not all(abs(a - b) < 0.001 for a, b in zip(first, origin)):
        return None
    result = []
    for i in range(1, count):
        obj = total - count + i
        pos = struct.unpack_from("<3f", ram, 0x8E4770 + 16 * i)
        other = struct.unpack_from("<3f", ram, 0x7B7B00 + 0x3E0 * obj)
        if not all(math.isfinite(v) and abs(v - copy) < 0.001 for v, copy in zip(pos, other)):
            continue
        delta = [v - o for v, o in zip(pos, origin)]
        result.append(dict(slot=i, delta_xyz=[round(v, 2) for v in delta],
                           distance=round(math.hypot(*delta), 2)))
    return sorted(result, key=lambda row: row["distance"])[:limit]


def map_key(ram, code):
    """Invert the JP scene lookup at 0x4c9a80, only for exact name matches."""
    name = code.encode()
    for group in range(8):
        start = 0x6AE770 + 0x150 * group
        if ram[start] == ord("0"):
            break
        if ram[start] != name[0]:
            continue
        for area in range(28):
            item = start + 12 * area
            if ram[item] == ord("0"):
                break
            prefix = bytes(ram[item + 4:item + 8]).partition(b"\0")[0]
            if not prefix or not name.startswith(prefix):
                continue
            base, = struct.unpack_from("<I", ram, item + 8)
            for room in range(256):
                address = base + room * 20
                if not 0x480000 <= address < 0x6AE770:
                    break
                candidate = bytes(ram[address:address + 20]).partition(b"\0")[0]
                if candidate in (b"", b"0"):
                    break
                if candidate == name:
                    return [code[0], area, room]
    return None


def stream_status(ram):
    """EE side of MTXADPCM channel 0. A single sample cannot prove a stall."""
    def word(address):
        return struct.unpack_from("<i", ram, address)[0]

    info = dict(pending=word(0x70424C), track=word(0x818BD0),
                status=f"{word(0x818BF4) & 0xFFFFFFFF:04x}")
    if ram[0x843AAA] == 1:
        info["waiting_for"] = word(0x843AA0)
        if info["waiting_for"] == 33:
            info["awaiting_start"] = bool(ram[0x84CF27] & 0x20)
    return info


def bound_view(ram):
    """Check the scene attachment and its back-reference; camera slots persist."""
    def pointer(address):
        return struct.unpack_from("<I", ram, address)[0]

    owner = pointer(0x82D5F0)
    if owner in VIEWS:
        kind, camera, node = VIEWS[owner]
        if (pointer(owner + 0x320) == camera and pointer(owner + 0x520) == node
                and pointer(node) == owner):
            return kind
    return "unknown"


def time_of_day(ram):
    """JP clock intervals at 0x6b6e70. A tick is not a host frame."""
    def word(addr):
        return struct.unpack_from("<I", ram, addr)[0]

    tick = word(0x704A70)
    code = word(0x70552C)
    thresholds = [word(0x6B6E70 + 20 * i) for i in range(9)]
    if (thresholds != [0, 120, 180, 1140, 1200, 1320, 1380, 2100, 2160]
            or tick >= thresholds[-1] or code > 3):
        return None
    band = sum(tick >= t for t in thresholds[1:])
    phase = (2, 0, 0, 3, 3, 1, 1, 2)[band]
    info = dict(tick=tick, phase=("day", "night", "dawn", "dusk")[code],
                enabled=bool(word(0x7041C8)))
    if code == phase == word(0x705530):
        if info["enabled"]:
            info["ticks_to_day"] = 0 if code == 0 else (120 - tick) % 2160
    else:
        info["warning"] = "phase and clock disagree"
    return info


def party(ram):
    """Active party order, including reserves. Do not assume the front four."""
    result = []
    for p in struct.unpack_from("<8I", ram, 0x799DB0):
        if p == 0:
            break
        slot, offset = divmod(p - 0x788030, 0x15C)
        if offset or not 0 <= slot < 256 or any(row["slot"] == slot for row in result):
            return None
        level, max_hp, hp, max_mp, mp = struct.unpack_from("<5i", ram, p + 0x148)
        if not (1 <= level <= 99 and 0 <= hp <= max_hp <= 9999 and max_hp > 0
                and 0 <= mp <= max_mp <= 9999):
            return None
        result.append(dict(slot=slot, level=level, hp=hp, max_hp=max_hp, mp=mp, max_mp=max_mp))
    return result or None


def enemies(ram):
    """First eight enemy slots only. Zero may also mean a departed enemy."""
    slots = {}
    for i in range(8):
        address = 0x7464E4 + 0x12C * i
        group, = struct.unpack_from("<I", ram, address + 12)
        if not group:
            continue
        group_index, offset = divmod(group - 0x748580, 0x1E0)
        hp, = struct.unpack_from("<i", ram, address + 24)
        if offset or not 0 <= group_index < 8 or not 0 <= hp <= 99999:
            return None
        slots[i] = hp
    return slots or None


def world_position(ram):
    pos = struct.unpack_from("<4f", ram, 0x7B7B00)
    for addr in (0x7ABD40, 0x8E5750):
        if not math.dist(pos, struct.unpack_from("<4f", ram, addr)) < 0.001:
            return None
    x, y, z, w = pos
    radius = math.hypot(y, z)
    if w != 1 or not 900 < radius < 1200:
        return None
    result = dict(x=round(x, 2), angle_deg=round(math.degrees(math.atan2(y, -z)), 3),
                  radius=round(radius, 2))
    dx, _, dz, dw = struct.unpack_from("<4f", ram, 0x7B7B10)
    angle, = struct.unpack_from("<f", ram, 0x7B7888)
    if (dw == 1 and math.isfinite(angle) and
            math.hypot(math.sin(angle) - dx, math.cos(angle) - dz) < 0.01):
        result["facing_x_angle"] = [round(-dx, 3), round(-dz, 3)]
    return result


def text_status(ram, message):
    length, = struct.unpack_from("<h", ram, 0x745A74)
    cursor, = struct.unpack_from("<f", ram, 0x745A78)
    if not (0 < length <= 512 and 0 <= cursor <= length):
        return None
    if cursor < length:
        phase = "revealing"
    elif message == 1:
        phase = "finishing"
    elif message == 3:
        phase = "page state 3"
    else:
        phase = "page state 2"
    if stream_status(ram).get("awaiting_start"):
        phase = "audio pending"
    return dict(cursor=round(cursor, 2), limit=length, phase=phase)


def observe(name, near=0, audio=False, stats=False):
    proof, ram = snapshot(name)

    def tag(address):
        field = bytes(ram[address:address + 16]).partition(b"\0")[0]
        return field.decode() if re.fullmatch(rb"[A-Za-z0-9_]{1,15}", field) else None

    view = bound_view(ram)
    current, loading = (tag(0x7B7840), tag(0x8271CC)) if view == "local" else (None, None)
    out = dict(segment=name, frame=proof["end"], view=view, map=current, load_map=loading)
    out["clock"] = time_of_day(ram)
    if audio:
        out["stream"] = stream_status(ram)
    if view == "unknown":
        out["warning"] = "unverified scene binding"
        return out
    message = struct.unpack_from("<h", ram, 0x7454B2)[0]
    out["message"] = message
    if stats:
        out["party"] = party(ram)
        if view == "battle":
            out["enemy_hp"] = enemies(ram)
    if message in (1, 2, 3):
        out["text"] = text_status(ram, message)
        page, end, _ = bytes(ram[0x745A7C:0x745C7C]).partition(b"\0")
        if page and end:
            out["page_hash"] = hashlib.sha256(page).hexdigest()[:12]
    if view in ("world", "local"):
        actor, = struct.unpack_from("<I", ram, 0x7B50A0)
        if actor == 0x7B76D0:
            mask, = struct.unpack_from("<I", ram, 0x7B7804)
            out["field_mask"] = f"{mask:08x}"
            if mask == 0xFDFFFF and not message:
                out["hint"] = "encounter transition candidate"
    if view == "world":
        out["world"] = world_position(ram)
        if not message and out.get("field_mask") == "00ffffff" and out["world"]:
            out["hint"] = "movement candidate"
    if view != "local":
        return out
    x, y, z, w, dx, dy, dz, dw = struct.unpack_from("<8f", ram, 0x7B7B00)
    duplicate = struct.unpack_from("<4f", ram, 0x7B77D0)
    # Position mirrors may differ by a few float32 ULPs on a slope.
    if (current and w == 1 and all(math.isfinite(v) and math.isclose(v, copy, abs_tol=0.001)
                                 for v, copy in zip((x, y, z, w), duplicate))):
        out["xyz"] = [round(v, 2) for v in (x, y, z)]
        if dw == 1 and abs(math.hypot(dx, dz) - 1) < 0.01:
            out["facing_xz"] = [round(-dx, 3), round(-dz, 3)]
    if current:
        out["map_key"] = map_key(ram, current)
        # Resident DATA.DAT index, not a script or save-file map number.
        table = bytes(ram[0x8E5D80:0x8E5D80 + 3499 * 64])
        entry = table.find(f"DATA/MAP/{current}.chaindata.lz".encode() + b"\0")
        if entry >= 0 and entry % 64 == 0:
            out["data_index"] = entry // 64
        mask = out.get("field_mask")
        if current == loading:
            if message in (1, 2):
                out["hint"] = "message"
            elif mask == "00ffffff" and not message and "xyz" in out:
                out["hint"] = "movement candidate"
            elif mask == "00fffffd" and not message:
                out["hint"] = "script candidate"
    if not current or current != loading:
        out["warning"] = "unsettled map"
    elif near and "xyz" in out:
        out["near"] = nearby(ram, (x, y, z), near)
    return out


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("segments", nargs="+")
    parser.add_argument("--stats", action="store_true", help="show party and sampled enemy HP")
    parser.add_argument("--audio", action="store_true", help="show music stream and event wait")
    parser.add_argument("--near", type=int, choices=range(1, 9), default=0,
                        help="include up to N nearby scene objects, with relative XYZ")
    args = parser.parse_args()
    for item in args.segments:
        try:
            print(json.dumps(observe(item, args.near, args.audio, args.stats), allow_nan=False))
        except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
            parser.error(f"{item} {error}")
