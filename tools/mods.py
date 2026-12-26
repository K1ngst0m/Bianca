"""Build private, content-addressed DVD variants from exact-size EB2 members."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from sources import fingerprint, save


def prepare(probe, source, source_hash, folder, cache):
    listing = subprocess.check_output([probe.with_name("native-bind"), "resources", folder])
    base = folder.resolve(strict=True)
    # Keep the established per-component sort order for existing profile hashes.
    files = sorted(base / os.fsdecode(path) for path in listing.split(b"\0") if path)
    paths = [p.relative_to(base).as_posix() for p in files]
    listing = subprocess.check_output([probe, "--disc", source, "--locate", *paths], text=True)
    entries = []
    for path, row in zip(files, listing.splitlines(), strict=True):
        start, size = map(int, row.split())
        if path.stat().st_size != size:
            raise ValueError(f"{path} must be exactly {size} bytes")
        with path.open("rb") as f:
            checksum = hashlib.file_digest(f, "sha256").hexdigest()
        entries.append((start, size, checksum))
    manifest = json.dumps([source_hash, paths, entries], separators=(",", ":")).encode()
    key = hashlib.sha256(manifest).hexdigest()
    cache.mkdir(parents=True, exist_ok=True)
    target = cache / (key + ".iso")
    checksum_file = target.with_suffix(".sha256")
    if target.is_symlink() or checksum_file.is_symlink():
        raise ValueError("linked mod cache entry")
    if (not target.is_file() or not checksum_file.is_file()
            or fingerprint(target, cache) != checksum_file.read_text().strip()):
        with tempfile.TemporaryDirectory(dir=cache) as temp:
            image = Path(temp) / "disc.iso"
            subprocess.run(["cp", "--reflink=auto", "--", source, image], check=True)
            image.chmod(0o600)
            with image.open("r+b") as iso:
                for path, (start, size, checksum) in zip(files, entries):
                    iso.seek(start)
                    with path.open("rb") as f:
                        shutil.copyfileobj(f, iso)
                    if iso.tell() != start + size:
                        raise ValueError("mod size changed during staging")
                    iso.seek(start)
                    if hashlib.sha256(iso.read(size)).hexdigest() != checksum:
                        raise ValueError("staged mod did not match its source")
                iso.flush()
                os.fsync(iso.fileno())
            image.chmod(0o400)
            if fingerprint(source, cache) != source_hash:
                raise ValueError("source changed during mod installation")
            image.replace(target)
            save(checksum_file, fingerprint(target, cache))
    return target, key, len(files)
