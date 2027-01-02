"""Produce a deterministic, local source kit. Never walk work or game directories."""
import gzip
import hashlib
import io
import posixpath
from pathlib import Path
import re
import tarfile

if __package__:
    from .stage_runtime import HEADERS
else:
    from stage_runtime import HEADERS

ROOT = Path(__file__).resolve().parents[1]
NAME = "Bianca-v0.5.0-source"
FILES = """
.gitignore CMakeLists.txt README.md BUILD.md PLAY.md dq5 linux/version linux/snapshots.hpp recomplauncher.json
tools/test_launch.py tools/test_deck_launch.py linux/deck-launch.sh
src/disc.cpp src/disc.hpp src/main.cpp
extras/archive.hpp extras/container.hpp extras/dialogue.hpp extras/korean.hpp extras/library.hpp extras/rig.hpp extras/fetch.hpp extras/dialogs.hpp extras/install.hpp
extras/codec.sh extras/deps.sh extras/decoders.c extras/import.cpp extras/import.sh
docs/companion-text.md tools/companion_fonts.py tools/companion_text.py tools/test_companion_text.py
tools/import_ds.py tools/build.py tools/dq5.py.in tools/mods.py tools/bindings.hpp tools/card_health.hpp tools/native_bind.cpp tools/options.inc tools/options.hpp tools/rewards.hpp
tools/runtime.LICENSE tools/runtime.patch tools/sources.py tools/check_display.py tools/vector_programs.hpp
tools/stage_runtime.py tools/scene_query.cpp
tools/model_pack.py tools/field_rig.py tools/test_model_pack.py tools/test_model_loader.cpp tools/test_companions.cpp tools/test_korean_cartridge.cpp tools/test_import_ds.py tools/test_textures.cpp tools/test_quickmenu.cpp tools/test_journal.cpp tools/test_snapshots.cpp tools/test_rates.cpp tools/test_prompts.cpp tools/test_motion.cpp tools/test_scale.cpp tools/test_movie_audio.cpp tools/test_audio_clock.cpp tools/test_figures.cpp tools/test_text_layout.cpp docs/model-mods.md
config/keys.ini shaders/display.wgsl tools/crt.py
qa/translation_coverage.cpp qa/ship-english.json qa/typography.py qa/typography_report.py qa/typography_sample.py tools/test_typography_sample.py qa/typography_metrics.py qa/silent.sh qa/null-alsa.conf qa/typography-screen.sh qa/typography-hold.patch
tools/hd_ui.py tools/font_sources.py tools/ui-fonts.lock tools/bitmap_bank.py tools/ds_font.py tools/test_ds_font.py tools/han_codec.py tools/arabic.py tools/test_arabic.py tools/hangul_codec.py tools/korean.py tools/test_korean.py tools/ui-fonts.sh tools/ui-fonts.txt docs/hd-ui.md
shaders/upstream/CC0-1.0.txt shaders/upstream/CRT-Beans-LICENSE.txt
shaders/upstream/GPL-2.0.txt shaders/upstream/README.md
shaders/upstream/fetch.py shaders/upstream/sources.lock.json
""".split() + list(HEADERS)

# Only these exact window captures can exceed the source file size limit.
SHOWCASE = {
    "docs/showcase/ds-dance.gif": (5076621, "cf0afe76aab621ace0e710c3d5ee96e1aaec37a493bbc40dbb6f07c9dd5fa437"),
    "docs/showcase/ds-voyage.png": (3114060, "050b6346d729897a8cfc25a4b771bd62118a5f1a040df9cc9f82a3c10d39289c"),
    "docs/showcase/ds-brides.png": (3202913, "96e0e9d6a9b51763ba2eab9458d6e674423671d749d9fdd145f8e628ea570f13"),
    "docs/showcase/ds-party-chat.png": (2747755, "9fbe5679551415db292fcf02d434cc2d8e703f413132cfdaafc6ed67046e1eb4"),
    "docs/showcase/deck.png": (3214414, "34294aeab171f341296e3baef96c7e4f28bb305c07f73a2bf580e29129a1feee"),
    "docs/showcase/sabrecub-en.png": (2893228, "001de65ce11d4e1753bcf5a6f99da09bdad1eeeeac200be58017450ceda59351"),
    "docs/showcase/slimes-crt.png": (3071171, "a48b6ff4de38bd2518fa6606b0ff560070a2a8d50ea8d8c856f150b858e79fc1"),
    "docs/showcase/weapon-shop-zh.png": (2662280, "88019df989f0a17528f15cab155d86c718f7455581c8899a1480e6048333beca"),
    "docs/showcase/ice-palace.png": (3286864, "efe598f737fb19b5552c9fe090822413683a80c4f7794be1458bbf3120282909"),
    "docs/showcase/wagon.png": (2303952, "9f0193e82eee9ac2ee3fdf686d3172d6c1b89095352bd3fd057f24711f45fad1"),
    "docs/showcase/lighthouse.png": (2874785, "6143b1e30aab8e601c884e7a830754feb24ccb7f1ceff170cc728e34bbc91c22"),
    "docs/showcase/volcano.png": (3082267, "760963c2a191f7f7d719416cc230f66f4d318a1501443e01124e352793ec2c5f"),
    "docs/showcase/mountain-pass.png": (2677984, "9a814d1147a3f6282e184242cca872c6b489f096c1ca942f0ed6db1b68e18771"),
    "docs/showcase/dialogue-log-ar.png": (2557078, "d233f8a289694c53bb4c8049e04bc4abca513f04ffa8aa915b92d772cd29442e"),
    "docs/showcase/boosts-en.png": (3020887, "7d9333d5f279cc88b96041a64230ad89f9cf9a718b40e8be2eb706940472d64c"),
    "docs/showcase/quick-load-ja.png": (2801553, "cc3e50c73d02c4d48f15fe59a7bb9548cb4782b07ac6238a65e5887952c00571"),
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
                    target = posixpath.normpath(posixpath.join(posixpath.dirname(name), link.partition("#")[0]))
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
            entry.mode = 0o755 if name in ("dq5", "linux/deck-launch.sh") else 0o644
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
