// Build with SDL2, keymap.cpp and quickmenu.cpp from the staged host.
#include <SDL.h>
#include <cassert>
#include <sstream>
#include "keymap.hpp"
#include "quickmenu.hpp"
#include "../pc/title.hpp"
#include "../pc/journal_ui.hpp"
static SDL_GameController *g_pads[4]{};
static keymap::Config g_keys = keymap::defaults();
static std::string g_keys_path;
static void prompt_keys() {}
#include "../pc/input_map.hpp"
#include "../pc/control_menu.hpp"
namespace mapping {
static float raw(int) {
    return 0;
}
static bool nativeMenu() {
    return false;
}
static bool suppressed(int) {
    return false;
}
} // namespace mapping
int main() {
    namespace m = mapping;
    auto defaults = m::factory(g_keys, false);
    auto changed = defaults;
    assert(defaults.keys[m::settings][0].key == SDL_SCANCODE_F1);
    assert(defaults.get(m::accept) == defaults.keys[keymap::Circle]);
    changed.keys[keymap::Circle] = {{SDL_SCANCODE_U}};
    assert(changed.get(m::accept) == changed.keys[keymap::Circle]);
    changed.edit(m::accept);
    changed.keys[keymap::Circle] = {{SDL_SCANCODE_P}};
    assert(changed.get(m::accept)[0].key == SDL_SCANCODE_U);
    assert(changed.conflict(m::zoomIn, {SDL_SCANCODE_W}) == keymap::LeftUp);
    assert(changed.conflict(m::accept, {SDL_SCANCODE_P}) == -1);
    assert(changed.conflict(m::party, {m::select, m::start}) == m::settings);
    assert(changed.conflict(m::reset, {m::ax(3, false), m::select}) == m::zoomIn);
    assert((m::Bind{SDL_SCANCODE_U, SDL_SCANCODE_LCTRL}.valid()));
    assert((!m::Bind{SDL_SCANCODE_U, m::select}.valid()));
    assert(!m::Bind{99999}.valid());
    m::Layout decoded;
    std::istringstream saved(changed.encode());
    assert(decoded.decode(saved) && decoded.encode() == changed.encode());
    std::istringstream broken(changed.encode().substr(0, 86));
    assert(!decoded.decode(broken) && decoded.encode() == changed.encode());
    // Plan and both shortcuts use the same root, even when the field
    // command stack prevents free movement. Battles have no live mixer.
    ps2::os::set_env("DQ5_PC_MENU", "1");
    controls::canMix = true;
    auto fieldRows = m::items(m::root, false);
    assert(fieldRows[0].id == m::picture && fieldRows[1].kind == m::setting &&
           fieldRows[1].id == int(m::C::sound) && fieldRows[2].id == m::controlsPage);
    controls::canMix = false;
    assert(m::items(m::root, false)[1].id == m::controlsPage);
    m::layout = defaults;
    for (bool wide : {false, true})
        for (bool title : {false, true})
            for (auto [w, h] : {std::pair{640, 480}, std::pair{1280, 800}}) {
                quickmenu::Values v;
                v.at_title = title;
                v.widescreen = wide;
                quickmenu::Picture out;
                for (int page = m::root; page <= m::rescue; page++) {
                    m::editor = {};
                    m::editor.selected = m::zoomIn;
                    m::editor.other = keymap::LeftUp;
                    m::editor.question = {books::labels::restore, m::resetAll};
                    if (page)
                        m::editor.push(m::Page(page));
                    m::draw(w, h, v, out);
                    assert(!m::editor.hits.empty() && out.x >= 0 && out.y >= 0 && out.x + out.width <= w &&
                           out.y + out.height <= h);
                    for (auto hit : m::editor.hits)
                        assert(hit.x >= 0 && hit.y >= 0 && hit.x + hit.w <= w && hit.y + hit.h <= h);
                }
            }
}
