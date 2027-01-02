"""Install the exact same runtime modules for source and offline builds."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
MODULES = {
    "pc": """story_labels story_text story_english almanac almanac_game almanac_ui cartridge replies companion_text companion_game bride family_text companion_ui rates prompts confirm field field_link field_words menu title books settings words
             music movie_audio motion preferences typography font_catalog text_layout window_profile speaker journal journal_game journal_ui device language confirm_input
             field_settings journal_input window_input zoom_bindings input_map control_menu control_input setting_values layout boosts desk menu_commands menu_view pace presentation handoff ds_overlay texture_pack""",
    "engine": "containers session memory native projection tasks dispatch victory outcome geometry adapter port battle story travel travel_reader wild wild_reader scenarios program screen signals camera services appearance branches conditions reactions topics frames landmarks landmark_reader cue_reader scripts script_reader rules field_math growth growth_reader companion_growth companion_gear item_table guest_actor guest_events scene_bank family_events household bride_adapter events routines exhibition supplies treasure supplies_reader stage stage_reader field field_reader line line_reader translation voices resistance damage effects encounter bestiary encounter_reader runtime checkpoint snapshot_reader timeline scratch extensions logs commit headless sound sound_capture sound_mix",
    "models": "pack pose adult library guest field",
    "shaders": "chain skin ds_overlay native_text game_font fill scale textures",
}
DEST = {"shaders": "gs/gpu", "models": "gs/models"}
HEADERS = {f"{folder}/{name}.hpp": f"{DEST.get(folder, folder)}/{name}.hpp"
           for folder, names in MODULES.items() for name in names.split()}


HEADERS.update({f"engine/{name}.cpp": f"engine/{name}.cpp" for name in ("runtime", "geometry", "session", "timeline")})
HEADERS["tools/scene_data.hpp"] = "tools/scene_data.hpp"
HEADERS["tools/editions.inc"] = "tools/editions.inc"
HEADERS["pc/reply_ranges.inc"] = "pc/reply_ranges.inc"
HEADERS["pc/story_continuations.inc"] = "pc/story_continuations.inc"
HEADERS["pc/story_english.inc"] = "pc/story_english.inc"
HEADERS["pc/story_ranges.inc"] = "pc/story_ranges.inc"
HEADERS["pc/story_arguments.inc"] = "pc/story_arguments.inc"
HEADERS["engine/english_labels.inc"] = "engine/english_labels.inc"
HEADERS["engine/english_battle.inc"] = "engine/english_battle.inc"
HEADERS["engine/milestones.inc"] = "engine/milestones.inc"


FRAGMENTS = ("glyph", "material", "window", "fill", "artwork", "texture")
for fragment in FRAGMENTS:
    HEADERS[f"shaders/{fragment}.wgsl"] = f"gs/gpu/{fragment}.wgsl"


def assemble(source):
    for name in FRAGMENTS:
        marker = f"// bianca:{name}\n"
        if source.count(marker) != 1:
            raise ValueError(f"Expected one shader binding for {name}")
        source = source.replace(marker, (ROOT / f"shaders/{name}.wgsl").read_text())
    if "// bianca:" in source:
        raise ValueError("Unresolved shader binding")
    params = (ROOT / "pc/window_profile.hpp").read_text()
    for name, value in re.findall(r"inline constexpr float (\w+) = ([0-9.]+)f;", params):
        source = source.replace("RIM_" + name.upper() + "_VALUE", value)
    if re.search(r"\bRIM_\w+_VALUE\b", source):
        raise ValueError("Unresolved window profile constant")
    return source


def stage(native):
    for path, target in HEADERS.items():
        content = (ROOT / path).read_bytes()
        destination = native / "runtime/src" / target
        if not destination.exists() or destination.read_bytes() != content:
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(content)
    gpu = native / "runtime/src/gs/gpu"
    shader = assemble((gpu / "gs.wgsl").read_text()).encode()
    target = gpu / "player.wgsl"
    if not target.is_file() or target.read_bytes() != shader:
        target.write_bytes(shader)


if __name__ == "__main__":
    stage(Path(sys.argv[1]))
