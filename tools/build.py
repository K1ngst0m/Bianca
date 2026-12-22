"""Build a local DQ5 executable for one disc. No game data is written to the source tree."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import shutil
import subprocess
import sys
import tempfile
from sources import register
from projection import bind

REV = "041bc897304148e6a39578b00655781008d6cdef"
ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".local/run"
SRC = WORK / "native"
TOOLS = WORK / "tools"


def run(*args):
    subprocess.run(args, check=True)


def digest(path):
    with path.open("rb") as fp:
        return hashlib.file_digest(fp, "sha256").hexdigest()


def seeds(elf):
    # Decode the LUI/ADDIU pairs in the startup routine, then follow the
    # half-open array traversed by its JALR loop. Reject a different layout.
    data = elf.read_bytes()
    ph = struct.unpack_from("<I", data, 28)[0]
    kind, start, va, _, length = struct.unpack_from("<5I", data, ph)
    entry = struct.unpack_from("<I", data, 24)[0]
    if kind != 1 or entry != va + 8 or start + length > len(data):
        raise ValueError("unsupported program segment")
    words = struct.unpack_from("<9I", data, start + 0x270)
    if [w >> 16 for w in (*words[:2], *words[4:6])] != [0x3c04, 0x3c05, 0x2484, 0x24a5]:
        raise ValueError("unknown constructor table setup")
    begin, end = [((words[i] & 65535) << 16) +
                  struct.unpack_from("<h", data, start + 0x280 + i * 4)[0] for i in range(2)]
    if not va <= begin < end <= va + length or end - begin > 4096:
        raise ValueError("invalid constructor table")
    targets = [x for (x,) in struct.iter_unpack("<I", data[start+begin-va:start+end-va])]
    if any(x % 4 or not va <= x < va + length for x in targets):
        raise ValueError("invalid constructor address")
    return targets


def runtime_patch():
    """Upgrade only an exact, previously managed runtime diff."""
    patch = ROOT / "tools/runtime.patch"
    stamp = WORK / "runtime-patch.sha256"
    git = ["git", "-C", SRC, "-c", "core.abbrev=7"]
    old = subprocess.check_output([*git, "diff", "-U3", "--no-ext-diff", "--no-color"])
    old_hash = hashlib.sha256(re.sub(rb"^ $", b"", old, flags=re.M)).hexdigest()
    wanted = digest(patch)
    if old_hash != wanted:
        # The first locally distributed patch predates the stamp.
        previous = (stamp.read_text().strip() if stamp.is_file() else
                    "fbaf76749ad639f9934495caa4801cb671ff7b9cc09b38ac970221150a76f550")
        if old and old_hash != previous:
            raise ValueError("local runtime edits detected, leaving them in place")
        run(*git, "diff", "--cached", "--quiet")
        run(*git, "apply", "--cached", "--check", patch)
        if old:
            subprocess.run([*git, "apply", "--reverse", "-"], input=old, check=True)
        try:
            run(*git, "apply", patch)
        except subprocess.CalledProcessError:
            if old:
                subprocess.run([*git, "apply", "-"], input=old, check=True)
            raise
    stamp.write_text(wanted + "\n")


def build(args):
    disc = args.disc.resolve(strict=True)
    meta = json.loads(subprocess.check_output([args.probe, "--disc", disc, "--probe"]))
    work = WORK / "ports" / meta["elf_sha256"]
    work.mkdir(parents=True, exist_ok=True)
    if not SRC.exists():
        with tempfile.TemporaryDirectory(dir=WORK) as temp:
            clone = Path(temp) / "native"
            run("git", "init", clone)
            run("git", "-C", clone, "fetch", "--depth=1",
                "https://github.com/exoteric33/ps2-native-recomp.git", REV)
            run("git", "-C", clone, "checkout", "--detach", REV)
            clone.rename(SRC)
    if subprocess.check_output(["git", "-C", SRC, "rev-parse", "HEAD"], text=True).strip() != REV:
        raise ValueError("unexpected native runtime revision")
    runtime_patch()
    pc_dir = SRC / "runtime/src/pc"
    pc_dir.mkdir(exist_ok=True)
    for src in (ROOT / "pc").glob("*.hpp"):
        dest = pc_dir / src.name
        if not dest.exists() or digest(src) != digest(dest):
            shutil.copyfile(src, dest)
    shaders = ROOT / "shaders"
    for header in ("chain.hpp", "skin.hpp"):
        target = SRC / "runtime/src/gs/gpu" / header
        if not target.exists() or digest(target) != digest(shaders / header):
            shutil.copyfile(shaders / header, target)
    model_dir = SRC / "runtime/src/gs/models"
    model_dir.mkdir(exist_ok=True)
    for src in (ROOT / "models").glob("*.hpp"):
        dest = model_dir / src.name
        if not dest.exists() or digest(dest) != digest(src):
            shutil.copyfile(src, dest)
    run(sys.executable, "-B", shaders / "upstream/fetch.py", WORK / "slang")
    run(sys.executable, "-B", ROOT / "tools/crt.py", WORK / "slang", WORK / "crt")
    if not (SRC / "third_party/wgpu-native/lib/libwgpu_native.a").is_file():
        run("bash", SRC / "scripts/fetch_wgpu.sh")
    config = ["cmake", "-S", SRC, "-G", "Ninja", "-DCMAKE_CXX_COMPILER=clang++",
              "-DCMAKE_BUILD_TYPE=Release", "-DPS2_REQUIRE_SDL2=ON"]
    run(*config, "-B", TOOLS)
    run("cmake", "--build", TOOLS, "-j", args.jobs, "--target",
        "eerecomp", "vurecomp", "chdunpack", "ps2runtime")
    with disc.open("rb") as f:
        compressed = f.read(8) == b"MComprHD"
    iso = disc
    if compressed:
        iso = work / (digest(disc) + ".iso")
        if not iso.exists():
            partial = iso.with_suffix(".part")
            run(TOOLS / "chdunpack", disc, partial)
            partial.replace(iso)
    elf = work / "elf" / meta["boot"]
    run(sys.executable, "-I", SRC / "scripts/disc.py", "extract", iso, elf.parent, elf.name)
    if digest(elf) != meta["elf_sha256"]:
        raise ValueError("boot file differs from probe")
    entries = work / "entries.txt"
    entries.write_text("".join(f"{pc:x}\n" for pc in seeds(elf)))
    gen = work / "gen"
    gen.mkdir(exist_ok=True)
    # Compare only after applying the projection binding, so repeated
    # prepares leave all unchanged compilation units intact.
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        run(TOOLS / "eerecomp", elf, "--out", tmp, "--entries", entries)
        bind(elf, Path(tmp))
        for src in Path(tmp).iterdir():
            dest = gen / src.name
            if not dest.is_file() or digest(src) != digest(dest):
                src.replace(dest)
    for folder in ("vu1", "vu0"):
        (work / folder).mkdir(exist_ok=True)
    run(TOOLS / "vurecomp", work / "vu1", gen, "--vu0-dir", work / "vu0", "--elf", elf)
    run(*config, "-B", work / "build", f"-DPS2_GENERATED={gen}",
        f"-DPS2_RUNTIME_LIB={TOOLS / 'libps2runtime.a'}")
    run("cmake", "--build", work / "build", "-j", args.jobs, "--target", "ps2run")
    lang = register(iso, WORK)
    if lang == "ar":
        print("For HD Arabic and right-to-left menus, rebuild the font table once after upgrading.")
        print("  bash tools/ui-fonts.sh .local/run/hd-ui")
    print(f"Ready. Run ./dq5 --language {lang}" if lang else
          'Unregistered edition. Run ./dq5 --disc "path to your prepared disc"')


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--disc", required=True, type=Path)
    parser.add_argument("--probe", type=Path, default=WORK / "build/disc-probe")
    parser.add_argument("-j", dest="jobs", default="10")
    try:
        build(parser.parse_args())
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f"Preparation failed. Fix the error above and retry ./dq5 prepare. {exc}")
