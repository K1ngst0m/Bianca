"""Build a local DQ5 executable for one disc. No game data is written to the source tree."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from sources import build_version, fingerprint, save, verified_edition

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
        # The 0.3.2 patch had stale postimage IDs. Accept only its exact
        # recorded stamp and the canonical diff of the applied patch.
        if previous == "a5c881f1469c0c35696a82df540f531b353982eb825f20b2c786e830b69cf570":
            previous = "d1c524ae81a1d0d09f7a4ed0dba0d08ca7c8b895685eba81bdcbb8bba3533d4e"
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
    version = build_version(ROOT)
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
    run(sys.executable, "-B", ROOT / "tools/stage_runtime.py", SRC)
    shaders = ROOT / "shaders"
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
    disc_hash = fingerprint(iso, WORK)
    lang = verified_edition(disc_hash, meta["elf_sha256"])
    binder = args.probe.with_name("native-bind")
    elf = work / "elf" / meta["boot"]
    run(sys.executable, "-I", SRC / "scripts/disc.py", "extract", iso, elf.parent, elf.name)
    if digest(elf) != meta["elf_sha256"]:
        raise ValueError("boot file differs from probe")
    entries = work / "entries.txt"
    run(binder, "entries", elf, entries, lang)
    gen = work / "gen"
    gen.mkdir(exist_ok=True)
    # Compare only after applying the projection binding, so repeated
    # prepares leave all unchanged compilation units intact.
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        overlays = Path(tmp) / "overlays"
        run(binder, "overlays", lang, iso, overlays)
        run(TOOLS / "eerecomp", elf, "--out", tmp, "--entries", entries, "--overlays", overlays)
        run(binder, "bind", tmp, ROOT / "tools/rewards.hpp", disc_hash, meta["elf_sha256"])
        for src in Path(tmp).iterdir():
            if src == overlays:
                continue
            dest = gen / src.name
            if not dest.is_file() or digest(src) != digest(dest):
                src.replace(dest)
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        vectors = Path(tmp) / "vu1"
        run(binder, "vectors", elf, vectors)
        run(TOOLS / "vurecomp", vectors, gen, "--elf", elf)
        if not (gen / "vu1_table.cpp").is_file():
            raise ValueError("VU translation failed")
    run(*config, "-B", work / "build", f"-DPS2_GENERATED={gen}",
        f"-DPS2_RUNTIME_LIB={TOOLS / 'libps2runtime.a'}")
    run("cmake", "--build", work / "build", "-j", args.jobs, "--target", "ps2run")
    if verified_edition(fingerprint(iso, WORK), meta["elf_sha256"]) != lang:
        raise ValueError("source changed during preparation")
    receipt = subprocess.check_output([binder, "receipt", version, disc_hash,
                                       digest(work / "build/ps2run")], text=True)
    save(work / ("ready-" + version), receipt)
    save(WORK / f"{lang}.path", str(iso.resolve()))
    if lang == "ar":
        print("For HD Arabic and right-to-left menus, rebuild the font table once after upgrading.")
        print("  bash tools/ui-fonts.sh .local/run/hd-ui")
    print(f"Ready. Run ./dq5 --language {lang}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--disc", required=True, type=Path)
    parser.add_argument("--probe", type=Path, default=WORK / "build/disc-probe")
    parser.add_argument("-j", dest="jobs", default="10")
    try:
        build(parser.parse_args())
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f"Preparation failed. Fix the error above and retry ./dq5 prepare. {exc}")
