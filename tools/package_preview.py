"""Produce a deterministic, local source kit. Never walk work or game directories."""
import gzip
import hashlib
import io
from pathlib import Path
import re
import tarfile

ROOT = Path(__file__).resolve().parents[1]
NAME = "Bianca-v0.0.1-preview-source"
FILES = """
.gitignore CMakeLists.txt README.md BUILD.md PLAY.md dq5
src/disc.cpp src/disc.hpp src/main.cpp
tools/build.py tools/dq5.py.in tools/mods.py tools/projection.py
tools/runtime.LICENSE tools/runtime.patch tools/sources.py tools/check_display.py
config/keys.ini shaders/display.wgsl
""".split()

# The only binary assets in the source kit are the nine README originals.
SHOWCASE = {
    "docs/showcase/B010.png": "0518a499d39e9daf2d878cfbf23d54818bb3a880a3eae4d164afcacf170de333",
    "docs/showcase/B016.png": "5ba99b439a2c8c185ec5f68de8313bd59e396b72c9540b85725b79f32ed765cf",
    "docs/showcase/B038.png": "4e5832008a226fb567007d63526c7b84831533ddd91cb03898e4d03e70449093",
    "docs/showcase/B064.png": "1519356a636f8c200330a2096378d06ff9dbca008968bcc36a6546d1f1298250",
    "docs/showcase/B070.png": "9cca134553e21edab2b88eae0bbacb24291e90b5d1644df957b3c1e777f61cc9",
    "docs/showcase/B072.png": "e1b403be092362b847547cbdee6f5f76c39800477c4ddcef359728d2fa30af48",
    "docs/showcase/B077.png": "408ee503e1684076b49c5e6fc1b9bd77f5764dc62f3db1a0a2293d909f6d3f95",
    "docs/showcase/B078.png": "1dc1d024d0ceb81c8b2cbb5456a0741fd236ac69d54721c6cb992c64d60f6f70",
    "docs/showcase/B080.png": "719860419ef6af47838001e900c77cfe835f24f49c862b8993b1e42f7f82e903",
}


def pack():
    manifest = {}
    result = io.BytesIO()
    with gzip.GzipFile(fileobj=result, mode="wb", mtime=0) as stream, \
            tarfile.open(fileobj=stream, mode="w", format=tarfile.USTAR_FORMAT) as archive:
        for name in sorted([*FILES, *SHOWCASE]):
            source = ROOT / name
            if source.resolve() != source or not source.is_file() or source.stat().st_size > 512 * 1024:
                raise ValueError(f"unexpected source file {name}")
            data = source.read_bytes()
            if name in SHOWCASE:
                if hashlib.sha256(data).hexdigest() != SHOWCASE[name]:
                    raise ValueError(f"showcase original changed: {name}")
            elif name.endswith(".md"):
                for link in re.findall(r"\]\(([^)]+)\)", data.decode("utf-8")):
                    if not link.startswith("https://") and link not in FILES:
                        raise ValueError(f"{name} links outside the kit: {link}")
                if name == "README.md":
                    for attr in (b"src", b"href"):
                        images = re.findall(attr + rb'="([^"]+)"', data)
                        if images != [path.encode() for path in SHOWCASE]:
                            raise ValueError("unexpected showcase order or links")
            if name not in SHOWCASE and re.search(r"\x00|/(?:home|Users|mnt|media|tmp|run/user)/|[A-Za-z]:\\\\|\.local/(?:invest|test)/",
                         data.decode("utf-8")):
                raise ValueError(f"private path or binary content in {name}")
            entry = tarfile.TarInfo(f"{NAME}/{name}")
            entry.size = len(data)
            entry.mode = 0o755 if name == "dq5" else 0o644
            archive.addfile(entry, io.BytesIO(data))
            manifest[entry.name] = hashlib.sha256(data).hexdigest()
    result.seek(0)
    with tarfile.open(fileobj=result, mode="r:gz") as check:
        if check.getnames() != list(manifest):
            raise ValueError("archive inventory mismatch")
        for member in check:
            if not member.isfile() or hashlib.sha256(check.extractfile(member).read()).hexdigest() != manifest[member.name]:
                raise ValueError(f"failed archive audit for {member.name}")
    return result.getvalue()


if __name__ == "__main__":
    content = pack()
    digest = hashlib.sha256(content).hexdigest()
    folder = ROOT / ".local/run/rc" / digest
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / (NAME + ".tar.gz")
    path.write_bytes(content)
    path.with_suffix(".gz.sha256").write_text(f"{digest}  {path.name}\n")
    print(path)
