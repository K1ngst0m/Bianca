"""Materialize a pinned subset of libretro/slang-shaders for a local build."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import re
import sys
from tempfile import NamedTemporaryFile
from time import sleep
from urllib.request import urlopen


LOCK = Path(__file__).with_name("sources.lock.json")
RAW = "https://raw.githubusercontent.com/libretro/slang-shaders"
LIMIT = 1024 * 1024


def verified(payload, digest):
    return hashlib.sha256(payload).hexdigest() == digest


def download(url):
    for attempt in range(3):
        try:
            with urlopen(url, timeout=30) as response:
                return response.read(LIMIT)
        except OSError:
            if attempt == 2:
                raise
            sleep(1 << attempt)


def materialize(dest, name, digest, revision, source, check):
    # Never follow a link out of the output tree or replace a modified file.
    if not re.fullmatch(r"crt/[A-Za-z0-9_./-]+", name) or ".." in name.split("/"):
        raise ValueError(f"invalid lock path {name}")
    path = dest / name
    if path.is_symlink() or not path.resolve().is_relative_to(dest):
        raise ValueError(f"unsafe destination {path}")
    if path.exists() or check:
        if not verified(path.read_bytes(), digest):
            raise ValueError(f"SHA-256 mismatch in {path}. Use a fresh destination.")
        return
    if source is None:
        data = download(f"{RAW}/{revision}/{name}")
    else:
        data = (source / name).read_bytes()
    if not verified(data, digest):
        raise ValueError(f"SHA-256 mismatch for {name} at {revision}")
    path.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=path.parent, delete=False) as staging:
        staging.write(data)
    temp = Path(staging.name)
    try:
        temp.chmod(0o644)
        temp.replace(path)
    finally:
        temp.unlink(missing_ok=True)


def main():
    lock = json.loads(LOCK.read_text(encoding="utf-8"))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dest", type=Path, help="directory containing the crt/ subtree")
    inputs = parser.add_mutually_exclusive_group()
    inputs.add_argument("--source", type=Path, help="read a local checkout without network access")
    inputs.add_argument("--check", action="store_true", help="only verify existing destination files")
    parser.add_argument("--preset", choices=lock["presets"], action="append",
                        help="select a preset, repeat as needed. Default: all four")
    args = parser.parse_args()
    dest = args.dest.resolve()
    revision = lock["revision"]
    selected = args.preset or lock["presets"]
    files = sorted({name for key in selected for name in lock["presets"][key]["files"]})

    def fetch(name):
        materialize(dest, name, lock["sha256"][name], revision, args.source, args.check)

    try:
        with ThreadPoolExecutor(max_workers=5) as pool:
            list(pool.map(fetch, files))
    except (ValueError, OSError) as error:
        parser.exit(1, f"{error}\n")
    print(f"Verified {len(files)} files from libretro/slang-shaders {revision}", file=sys.stderr)
    for key in selected:
        print(dest / lock["presets"][key]["path"])


if __name__ == "__main__":
    main()
