"""Check a trusted local release pair in a private scratch directory. No disc required."""
import argparse
import hashlib
import json
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile
import tarfile


def verify_standalone(tree, base):
    # No host libraries, desktop session, personal library or launcher settings.
    env = dict(PATH="/usr/bin:/bin", HOME=str(base / "empty home"), SDL_AUDIODRIVER="dummy")
    Path(env["HOME"]).mkdir()
    headless = subprocess.run([tree/"AppRun"], env=env, capture_output=True, text=True, timeout=10)
    if headless.returncode != 3 or "--prepare --game=DISC" not in headless.stderr:
        raise ValueError("Missing setup instructions without a desktop")
    # The packaged SDL driver can exercise the picker without a display server.
    # SDL turns SIGTERM into a normal window close. Cancellation returns no path.
    env["SDL_VIDEODRIVER"] = "dummy"
    with subprocess.Popen([tree/"libexec/picker", "disc", "Select a disc"], env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE) as child:
        try:
            child.wait(timeout=1)
        except subprocess.TimeoutExpired:
            child.terminate()
        try:
            out, err = child.communicate(timeout=5)
        except subprocess.TimeoutExpired:
            child.kill()
            raise ValueError("Setup browser ignored window close")
        if child.returncode != 1 or out:
            raise ValueError(f"Setup browser failed offline startup or cancellation: {err!r}")


def verify_portable(tree, image, base):
    env = dict(PATH="/usr/bin:/bin", HOME=str(base), XDG_DATA_HOME=str(base/"xdg"))
    default = base/"xdg/dq5-pc"
    portable = tree/"recompdata"
    cli, launcher = base/"data override", base/"launcher"

    def check(expected, *args, program=None, **extra):
        subprocess.run([program or tree/"dq5", *args, "--list-languages"], cwd=base,
                       env={**env, **extra}, check=True, stdout=subprocess.DEVNULL, timeout=30)
        lock = expected/"session.lock"
        if not lock.is_file():
            raise ValueError(f"Player did not use {expected}")
        lock.unlink()

    (base/"portable.txt").touch()  # The working directory must not select portable mode.
    check(default)
    marker = tree/"portable.txt"
    marker.touch()
    check(launcher, "--data="+str(cli), RECOMPLAUNCHER_DATA=str(launcher))
    check(cli, "--data="+str(cli))
    if portable.exists():
        raise ValueError("Explicit data location also created portable data")
    check(portable)
    marker.unlink()
    check(default)
    if not (portable/"saves").is_dir():
        raise ValueError("Switching modes removed portable saves")

    folder = base/"portable image"
    folder.mkdir()
    (folder/"portable.txt").touch()
    program = folder/image.name
    shutil.copy2(image, program)
    check(folder/"recompdata", "--appimage-extract-and-run", program=program)
    print("Portable mode, AppImage location and data overrides verified")


def verify_compiler(tree, base):
    # Use only headers and tools from the archive. Exercise paths with spaces
    # and a real compile, link and execution without importing a disc.
    tool = tree / "libexec"
    output = base / "offline check"
    source = b"""#include <ps2/cpu.hpp>
#include <filesystem>
#include <vector>
int main() {
    std::vector<ps2::Reg128> v(1);
    return sizeof(v.front()) == 16 && std::filesystem::exists(".") ? 0 : 1;
}
"""
    subprocess.run([tool/"cxx", "-std=c++20", "-I", tool/"include", "-x", "c++",
                    "-", "-o", output], input=source, check=True, cwd=base,
                   env={"PATH": "/nonexistent", "HOME": str(base), "TMPDIR": str(base)})
    subprocess.run([output], cwd=base, check=True)


def verify_upgrade(previous, base, tree, stamp):
    """Work exclusively on copies of a real prepared installation."""
    data = base / "Upgrade copy"
    for name in ("game", "saves"):
        source = previous / name
        if source.is_symlink() or any(f.is_symlink() for f in source.rglob("*")):
            raise ValueError("Do not supply a linked profile")
        shutil.copytree(source, data/name)
    env = dict(os.environ, RECOMPLAUNCHER_DATA=str(data), APPDIR=str(tree), RECOMPLAUNCHER="1")
    env.pop("APPIMAGE", None)
    game = data / "game"
    ready = game / stamp
    library = game / stamp.replace("ready-", "library-")

    def digest(path):
        with path.open("rb") as stream:
            return hashlib.file_digest(stream, "sha256").hexdigest()

    def saves():
        return {p: digest(p) for p in (data/"saves").rglob("*") if p.is_file()}

    def prepare(*args, status=0):
        result = subprocess.run([tree/"AppRun", "--prepare", *args], cwd=tree,
                                env=env, stdout=subprocess.PIPE, text=True)
        if result.returncode != status or (ready.exists() and library.exists()) != (status == 0):
            raise ValueError(f"setup status or readiness mismatch: {result.stdout}")
        return result.stdout

    before = saves()
    retained = digest(game/"disc.iso")
    old = not ready.exists()
    prepare("--game="+str(tree/"version"), status=2)
    first = prepare()
    if old and "Linking native game" not in first:
        raise ValueError("incompatible build did not recompile")
    player = game / "play"
    marker = [stamp.removeprefix("ready-"), retained, digest(player)]
    if ready.read_text().splitlines() != marker or not os.access(player, os.X_OK):
        raise ValueError("completion marker does not match retained and generated files")
    if any(p != ready and p.name[6:].isdigit() for p in game.glob("ready-*")):
        raise ValueError("previous build still advertises readiness")
    primary = (game/"primary").read_text().strip()
    if primary not in ("ja", "zh", "en", "ar", "es", "it", "ko") or library.read_text().strip() != primary:
        raise ValueError("inconsistent language library")
    listing = subprocess.check_output([tree/"AppRun", "--list-languages"], env=env, text=True)
    slots = {primary: game}
    for code in ("ja", "zh", "en", "ar", "es", "it", "ko"):
        if code != primary and (game/code/"disc.iso").is_file():
            slots[code] = game / code
        row, = [line for line in listing.splitlines() if line.startswith(code + " ")]
        if ("not installed" in row) != (code not in slots):
            raise ValueError("incorrect language inventory")
        if code not in slots:
            bad = subprocess.run([tree/"AppRun", "--language", code, "--list-backups"],
                                 env=env, capture_output=True)
            if bad.returncode != 5:
                raise ValueError("missing language should not select another card")

    def installed():
        return {code: ((slot/"play").stat().st_mtime_ns, (slot/stamp).read_bytes())
                for code, slot in slots.items()}

    modified = installed()
    if "Already built" not in prepare() or installed() != modified:
        raise ValueError("repeated preparation rebuilt the player")
    if saves() != before or digest(game/"disc.iso") != retained:
        raise ValueError("upgrade modified disc, cards or settings")
    print(f"Upgrade from {'older' if old else 'compatible'} build verified, "
          f"{len(before)} save files unchanged, retained game reused, no duplicate build")


def verify_launcher(manifest):
    """Check the portable player features shared by the Linux and Windows builds."""
    if manifest.get("repo") != "K1ngst0m/Bianca":
        raise ValueError("Missing or incorrect RecompLauncher project")
    game, extra = manifest["inputs"]
    if (extra["id"] != "dlc1" or extra.get("role") != "dlc" or extra.get("optional") is not True
            or extra["formats"] != [{"type": "file", "extensions": ["nds", "7z"]}]):
        raise ValueError("The optional DS picker must accept NDS and 7z")
    if (game["id"] != "game" or game.get("role") != "game" or game.get("optional")
            or ".chd" not in game["label"].lower()
            or not any({"iso", "chd"} <= set(f.get("extensions", [])) for f in game["formats"])):
        raise ValueError("The required game picker must accept ISO and CHD")
    fingerprints = {(d["size"], d["crc32"]) for d in game["dumps"]}
    if len(fingerprints) != 8 or (2550650880, "76e495be") not in fingerprints:
        raise ValueError("Expected seven ISO fingerprints including Italian v1.3 and the verified CHD")
    prepare = manifest["prepare"]
    if (not prepare["keeps_copy"] or prepare["args"] != ["--prepare", "--game={input:game}", "--ds={input:dlc1}", "--data={data}"]
            or manifest["start"]["args"] != ["--data={data}"]):
        raise ValueError("Setup and Play must share one portable profile")
    # RecompLauncher skips child directories named 'mods' during backup.
    # Keep the existing first slot and name each mod-card root separately.
    roots = ["{data}/saves"] + ["{data}/saves/" + lang + "/mods" for lang in ("ja", "zh", "en", "ar", "es", "it", "ko")]
    if manifest["saves"] != roots:
        raise ValueError("Backup must cover regular and mod cards in stable order")
    for folder in ("saves", "mods"):
        if (manifest["folders"][folder] != [{"path": "{data}/" + folder}]
                or not any(a.get("open") == folder for a in manifest["actions"])):
            raise ValueError("Missing launcher folder action for " + folder)
    settings = {s["id"]: s for s in manifest["settings"] if s["in"] == "args"}
    required = {"mode", "aspect", "screen", "speed", "crt", "exp", "gold", "game_speed", "mods", "language", "kana", "models"}
    if not required <= settings.keys():
        raise ValueError("Missing launcher settings")
    if [c["args"] for c in settings.get("font_style", {}).get("choices", [])] != [
            [], ["--font-style", "hd"], ["--font-style", "ds"]]:
        raise ValueError("Expected Last used, HD and DS Font choices")
    if [c["args"] for c in settings.get("font_size", {}).get("choices", [])] != [
            [], *(["--font-size", n] for n in ("85", "100", "110", "120"))]:
        raise ValueError("Unexpected font size choices")
    rates = ("60", "30", "90", "120", "144", "165", "240", "unlimited")
    if [c["args"] for c in settings.get("fps", {}).get("choices", [])] != [["--fps", rate] for rate in rates]:
        raise ValueError("Unexpected frame rate choices or default")
    for key in ("encounter_rate", "drop_rate", "recruit_rate"):
        flag = "--" + key.replace("_", "-")
        args = [[], *([flag, v] for v in ("0", "0.25", "0.5", "2", "4", "8", "16", "max"))]
        if [item["args"] for item in settings.get(key, {}).get("choices", [])] != args:
            raise ValueError("Unexpected rate setting: " + key)
    if [c["args"] for c in settings.get("translation", {}).get("choices", [])] != [[], ["--translation", "ds-en"]]:
        raise ValueError("Unexpected translation options")
    languages = [[], ["--language", "ja"], ["--language", "zh"], ["--language", "en"], ["--language", "ar"], ["--language", "es"], ["--language", "it"], ["--language", "ko"]]
    if ([c["args"] for c in settings["language"]["choices"]] != languages or
            [c["args"] for c in settings["kana"]["choices"]] != [[], ["--kana"]]):
        raise ValueError("Unexpected language settings")
    if [c["args"] for c in settings["mods"]["choices"]] != [[], ["--mods"]]:
        raise ValueError("Local replacements must be opt-in")
    if [c["args"] for c in settings["models"]["choices"]] != [[], ["--models"]]:
        raise ValueError("Character models must be opt-in")


def verify_crt(tree, manifest):
    choices = next(x for x in manifest["settings"] if x["id"] == "crt")["choices"]
    notices = tree / "licenses/crt"
    lock = json.loads((notices / "sources.lock.json").read_text())
    presets = lock["presets"]
    expected = [[], ["--crt"]] + [["--crt-preset", name] for name in presets]
    if [c["args"] for c in choices] != expected:
        raise ValueError("CRT choices have changed order or no longer match the player")
    for name, spec in presets.items():
        base = tree / "crt" / name
        n, luts = map(int, (base / "chain.txt").read_text().splitlines()[0].split())
        if n != len(spec["passes"]) or luts != int(name == "crt-beans-rgb"):
            raise ValueError(f"incorrect pass or texture count for {name}")
        required = {f"{i}.{stage}" for stage in ("vert", "frag") for i in range(n)}
        for stage in required:
            if (base / stage).read_bytes()[:4] != bytes.fromhex("03022307"):
                raise ValueError(f"invalid SPIR-V in {name}/{stage}")
        required.add("chain.txt")
        if luts:
            required.add("lut0.rgba")
            if (base / "lut0.rgba").stat().st_size != 64 * 64 * 4:
                raise ValueError("incorrect blue noise texture size")
        if {p.name for p in base.iterdir()} != required:
            raise ValueError(f"unexpected preset inventory for {name}")
    for name in ("GPL-2.0.txt", "CRT-Beans-LICENSE.txt", "CC0-1.0.txt", "BUILD.txt"):
        if not (notices / name).stat().st_size:
            raise ValueError(f"missing CRT documentation {name}")
    hashes = {"slang/" + k: v for k, v in lock["sha256"].items() if "/advanced/lut/" not in k}
    for name in ("tools/crt.py", "shaders/chain.hpp"):
        hashes[name] = hashlib.sha256((Path(__file__).resolve().parents[1] / name).read_bytes()).hexdigest()
    with tarfile.open(notices / "source.tar.gz", "r:gz") as sources:
        for item in sources:
            if not item.isfile() or hashlib.sha256(sources.extractfile(item).read()).hexdigest() != hashes.pop(item.name, None):
                raise ValueError(f"unexpected CRT source {item.name}")
    if hashes:
        raise ValueError(f"missing CRT sources {sorted(hashes)}")
    print("CRT choices, SPIR-V stages, textures and corresponding sources verified")


def verify(folder, previous=None):
    stem = "DQ5-v0.5.0-Linux-x64"
    image = folder / (stem + ".AppImage")
    tar = folder / (stem + ".tar.zst")
    expected = (folder / "SHA256SUMS").read_text().splitlines()
    for path in (image, tar):
        with path.open("rb") as fp:
            digest = hashlib.file_digest(fp, "sha256").hexdigest()
        if f"{digest}  {path.name}" not in expected:
            raise ValueError(f"checksum mismatch for {path.name}")
    with tempfile.TemporaryDirectory(dir=folder.parent) as private:
        base = Path(private)
        tree = base / "tar"
        tree.mkdir()
        subprocess.run(["tar", "-C", tree, "-xf", tar], check=True)
        subprocess.run([image, "--appimage-extract"], cwd=base, check=True, stdout=subprocess.DEVNULL)
        unpacked = base / "squashfs-root"
        subprocess.run(["diff", "-qr", tree, unpacked], check=True)
        prohibited = {".nds", ".7z", ".bchat", ".bwords", ".btext", ".glb", ".bhd", ".credits", ".msf", ".bmodel", ".ps2", ".chd", ".iso", ".elf", ".state", ".inputs", ".cpp", ".sh",
                      ".py", ".jpg", ".bmp", ".ppm", ".png", ".sav", ".log"}
        files = 0
        for f in tree.rglob("*"):
            if f.is_symlink() or f.name in ("recompdata", ".local", ".git", "gen"):
                raise ValueError(f"unexpected entry {f}")
            if not f.is_file():
                continue
            files += 1
            data = f.read_bytes()
            if b"\0" not in data[:8192] and re.search(
                r"[\u3400-\u9fff\uf900-\ufaff\U00020000-\U000323af]", data.decode("utf-8", "replace")
            ):
                raise ValueError(f"unexpected non-English text in {f}")
            if f.suffix.lower() in prohibited or f.name.startswith("unit_"):
                raise ValueError(f"unexpected payload {f}")
            if any(s in data for s in (os.fsencode(str(Path.home())+"/"), b"/mnt/ssd", b"/.local/run/")):
                raise ValueError(f"private path in {f}")
        verify_standalone(tree, base)
        verify_compiler(tree, base)
        if (tree/"AppRun").read_bytes() != (tree/"dq5").read_bytes():
            raise ValueError("AppRun and dq5 differ")
        for entry in ("companions.bft", "licenses/cartridge/sources.txt", "fonts.bft", "licenses/ui-fonts.txt", "NOTICE", "PLAY.txt", "licenses/ubuntu/packages.txt",
                      "licenses/ps2-native-recomp.txt", "licenses/SDL2.txt",
                      "licenses/fmt.txt", "licenses/runtime.txt", "licenses/wgpu-Cargo.lock"):
            if not (tree/entry).stat().st_size:
                raise ValueError(f"missing component documentation {entry}")
        for doc in ("NOTICE", "PLAY.txt"):
            if stem.removeprefix("DQ5-").removesuffix("-Linux-x64") not in (tree/doc).read_text().splitlines()[0]:
                raise ValueError(f"release version mismatch in {doc}")
        manifest = json.loads((tree/"recomplauncher.json").read_text())
        verify_crt(tree, manifest)
        verify_launcher(manifest)
        stamp = "ready-" + (tree/"version").read_text().strip()
        done = {"{data}/game/"+item for item in (stamp, stamp.replace("ready-", "library-"), "disc.iso", "play")}
        if done != set(manifest["prepare"]["done"]) or not manifest["prepare"]["keeps_copy"]:
            raise ValueError("completion marker does not match this build")
        for section in ("prepare", "start"):
            if manifest[section]["program"] != [image.name, "dq5", "dq5.exe"]:
                raise ValueError("program list mismatch")
        env = dict(os.environ, RECOMPLAUNCHER_DATA=str(base/"data"))
        env.pop("APPIMAGE", None)
        for program in (tree/"dq5", unpacked/"AppRun"):
            env["APPDIR"] = str(program.parent)
            subprocess.run([program, "--help"], env=env, check=True, stdout=subprocess.DEVNULL)
            bad = subprocess.run([program, "--prepare", "--game="+str(tree/"version")],
                                 env=env, capture_output=True, text=True, timeout=10)
            if bad.returncode != 2 or "wrong-input game " not in bad.stdout or (base/"data/game"/stamp).exists():
                raise ValueError("invalid input left a ready installation")
        print(f"{files} files, identical contents, offline C++ compiler, setup browser, native entries, notices "
              "and invalid-input handling verified")
        verify_portable(tree, image, base)
        if previous:
            verify_upgrade(previous, base, unpacked, stamp)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--previous", type=Path, help="copy game and saves from a trusted, closed profile")
    args = parser.parse_args()
    verify(args.folder.resolve(strict=True), args.previous)
