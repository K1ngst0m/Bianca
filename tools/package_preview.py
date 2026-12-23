"""Produce a deterministic, local source kit. Never walk work or game directories."""
import gzip
import hashlib
import io
import posixpath
from pathlib import Path
import re
import tarfile

ROOT = Path(__file__).resolve().parents[1]
NAME = "Bianca-v0.1.3-preview-source"
FILES = """
.gitignore CMakeLists.txt README.md BUILD.md PLAY.md dq5
src/disc.cpp src/disc.hpp src/main.cpp
tools/build.py tools/dq5.py.in tools/mods.py tools/projection.py tools/rewards.hpp
tools/runtime.LICENSE tools/runtime.patch tools/sources.py tools/check_display.py
pc/rates.hpp pc/prompts.hpp pc/confirm.hpp pc/field.hpp pc/field_link.hpp pc/field_words.hpp
pc/menu.hpp pc/title.hpp pc/books.hpp pc/settings.hpp pc/words.hpp pc/music.hpp pc/motion.hpp
pc/preferences.hpp pc/journal.hpp pc/journal_game.hpp pc/journal_ui.hpp
models/pack.hpp models/pose.hpp models/adult.hpp models/field.hpp
tools/model_pack.py tools/test_model_pack.py tools/test_model_loader.cpp tools/test_quickmenu.cpp tools/test_journal.cpp tools/test_rates.cpp tools/test_prompts.cpp tools/test_motion.cpp tools/test_figures.cpp docs/model-mods.md
config/keys.ini shaders/display.wgsl shaders/chain.hpp tools/crt.py
shaders/skin.hpp tools/hd_ui.py tools/han_codec.py tools/arabic.py tools/test_arabic.py tools/ui-fonts.sh tools/ui-fonts.txt docs/hd-ui.md
shaders/upstream/CC0-1.0.txt shaders/upstream/CRT-Beans-LICENSE.txt
shaders/upstream/GPL-2.0.txt shaders/upstream/README.md
shaders/upstream/fetch.py shaders/upstream/sources.lock.json
""".split()

# Only these exact window captures can exceed the source file size limit.
SHOWCASE = {
    "docs/showcase/slimes-en.png": (3015718, "13a7e9a17eaac88f8122242ab9be5a4660b6f8b92e102c45f2921076f876a64e"),
    "docs/showcase/sabrecub-zh.png": (2892127, "31f1aae28e6b12ce4f0e174f5d9cabb2ca75e1e8006562cf85e130a5b4d98903"),
    "docs/showcase/B038.png": (2571618, "39362e3f3f9fa9c4ebd4cb414814913893cebf4eba171c19d1f09493767d43bd"),
    "docs/showcase/shop-zh.png": (2662280, "88019df989f0a17528f15cab155d86c718f7455581c8899a1480e6048333beca"),
    "docs/showcase/B072.png": (2193502, "99f81ed3811cb3a5d011d8d661d2c652efa743fc8c0095dbcc4844012aa8b667"),
    "docs/showcase/town-en.png": (3136010, "954a9def63fd4d60e8f04a1b52f78ab3bdaf3a039d075f563ad87df30099d198"),
    "docs/showcase/B008.png": (3084451, "6012f1af8be7630e3cb6f201b9534f54161af0415c69e5d054595dd41b39c555"),
    "docs/showcase/lancers-en.png": (1983369, "ceffbca2a4c7dbe32a72e19c85f7a459a4f98e3bcad05f6d190180cca90f0067"),
    "docs/showcase/overworld-zh.png": (3093500, "a0c85be7418268e333e55cde37c59423a60aa0d0ab4823cb48792def535f858b"),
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
