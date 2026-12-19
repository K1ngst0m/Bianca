"""Produce a deterministic, local source kit. Never walk work or game directories."""
import gzip
import hashlib
import io
import posixpath
from pathlib import Path
import re
import tarfile

ROOT = Path(__file__).resolve().parents[1]
NAME = "Bianca-v0.1.2-preview-source"
FILES = """
.gitignore CMakeLists.txt README.md BUILD.md PLAY.md dq5
src/disc.cpp src/disc.hpp src/main.cpp
tools/build.py tools/dq5.py.in tools/mods.py tools/projection.py tools/rewards.hpp
tools/runtime.LICENSE tools/runtime.patch tools/sources.py tools/check_display.py
pc/field.hpp pc/field_link.hpp pc/field_words.hpp
pc/menu.hpp pc/title.hpp pc/books.hpp pc/settings.hpp pc/words.hpp pc/music.hpp pc/motion.hpp
models/pack.hpp models/pose.hpp models/adult.hpp models/field.hpp
tools/model_pack.py tools/test_model_pack.py tools/test_model_loader.cpp tools/test_quickmenu.cpp tools/test_motion.cpp docs/model-mods.md
config/keys.ini shaders/display.wgsl shaders/chain.hpp tools/crt.py
shaders/skin.hpp tools/hd_ui.py tools/han_codec.py tools/ui-fonts.sh tools/ui-fonts.txt docs/hd-ui.md
shaders/upstream/CC0-1.0.txt shaders/upstream/CRT-Beans-LICENSE.txt
shaders/upstream/GPL-2.0.txt shaders/upstream/README.md
shaders/upstream/fetch.py shaders/upstream/sources.lock.json
""".split()

# Only these exact window captures can exceed the source file size limit.
SHOWCASE = {
    "docs/showcase/B010.png": (3008660, "52b117ee2ffb39872f66e92b9bb442ea21910c3ff60e73add9a1ff5fdb2acedc"),
    "docs/showcase/B016.png": (2906941, "815f8c641b904afc749594ca365d7c27f28812b96a3823c8ee4c127b0e3295f8"),
    "docs/showcase/B038.png": (2571618, "39362e3f3f9fa9c4ebd4cb414814913893cebf4eba171c19d1f09493767d43bd"),
    "docs/showcase/B064.png": (3318407, "4d8d39e7ccdd4b7c055ed0d1ba62e685972396154ca466357500bfecbc312a1c"),
    "docs/showcase/B070.png": (2022987, "5057cf83bbcdb74a95038f6585d91e25d77e3b4f27b257b4ee30d9aad2508503"),
    "docs/showcase/B072.png": (2193502, "99f81ed3811cb3a5d011d8d661d2c652efa743fc8c0095dbcc4844012aa8b667"),
    "docs/showcase/B008.png": (3084451, "6012f1af8be7630e3cb6f201b9534f54161af0415c69e5d054595dd41b39c555"),
    "docs/showcase/B078.png": (2899076, "908c73b2c672733cb726ca4155f0ca9a80374d8d84e6500745d9b9765cd6fbdb"),
    "docs/showcase/B080.png": (2521732, "6ea10301b00bbde19b7859957479e4e6aeba5162f0d7e657f12d33bbcca90425"),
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
