"""Produce a deterministic, local source kit. Never walk work or game directories."""
import gzip
import hashlib
import io
import posixpath
from pathlib import Path
import re
import tarfile

ROOT = Path(__file__).resolve().parents[1]
NAME = "Bianca-v0.1.0-preview-source"
FILES = """
.gitignore CMakeLists.txt README.md BUILD.md PLAY.md dq5
src/disc.cpp src/disc.hpp src/main.cpp
tools/build.py tools/dq5.py.in tools/mods.py tools/projection.py tools/rewards.hpp
tools/runtime.LICENSE tools/runtime.patch tools/sources.py tools/check_display.py
models/pack.hpp models/pose.hpp models/adult.hpp models/field.hpp
tools/model_pack.py tools/test_model_pack.py tools/test_model_loader.cpp tools/test_quickmenu.cpp docs/model-mods.md
config/keys.ini shaders/display.wgsl shaders/chain.hpp tools/crt.py
shaders/upstream/CC0-1.0.txt shaders/upstream/CRT-Beans-LICENSE.txt
shaders/upstream/GPL-2.0.txt shaders/upstream/README.md
shaders/upstream/fetch.py shaders/upstream/sources.lock.json
""".split()

# Only these exact window captures can exceed the source file size limit.
SHOWCASE = {
    "docs/showcase/B010.png": (3052936, "4777604d2d2f630d83cdd13ae5a54c041a6daac7e01ead0d264d28d28de67ff9"),
    "docs/showcase/B016.png": (2975850, "96c823a2fc508c14374373db66122eae0a1cd9c52fe41e0a1101362cf2ae5a42"),
    "docs/showcase/B038.png": (2659270, "832b80cf91223cb4a40f89aa3b55ca0c8855e5b315fd3bfaad7fa9e8336e63a6"),
    "docs/showcase/B064.png": (3370858, "ca92f91d7c5ff08456a808eae9c43331b881dc802aafba3dbdc23765bb4889e9"),
    "docs/showcase/B070.png": (2041061, "2473443aedc40af728fe97d5dc4b325faa870ad284410913cbc7beb734ecef0f"),
    "docs/showcase/B072.png": (2268985, "e77ba889fadfd8c3fdbd90386292b1803dcddf05e1b66550068de2b213e313e8"),
    "docs/showcase/B008.png": (3150551, "bc2220e2cd68663acf288043e02651026149be34e939067c01a6d428e6933d45"),
    "docs/showcase/B078.png": (2913466, "4c466e9c482f1c05cdb0ca949779dc627b052b76c212ae1daeaef50d4e9fa948"),
    "docs/showcase/B080.png": (2583844, "d927fa6c32c9630f9522a318ebf7a5855f490b2c6ef20d03dcfb38e061501626"),
}


def pack():
    manifest = {}
    result = io.BytesIO()
    with gzip.GzipFile(fileobj=result, mode="wb", mtime=0) as stream, \
            tarfile.open(fileobj=stream, mode="w", format=tarfile.USTAR_FORMAT) as archive:
        for name in sorted([*FILES, *SHOWCASE]):
            source = ROOT / name
            limit = SHOWCASE[name][0] if name in SHOWCASE else 512 * 1024
            if source.resolve() != source or not source.is_file() or source.stat().st_size > limit:
                raise ValueError(f"unexpected source file {name}")
            data = source.read_bytes()
            if name in SHOWCASE:
                if (len(data), hashlib.sha256(data).hexdigest()) != SHOWCASE[name]:
                    raise ValueError(f"showcase capture changed: {name}")
            elif name.endswith(".md"):
                for link in re.findall(r"\]\(([^)]+)\)", data.decode("utf-8")):
                    if link.startswith("https://"):
                        continue
                    target = posixpath.normpath(posixpath.join(posixpath.dirname(name), link))
                    if target not in FILES:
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
