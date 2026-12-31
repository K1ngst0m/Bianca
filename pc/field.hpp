#pragma once
#include "field_link.hpp"
#include "journal.hpp"
#include <algorithm>

namespace field {
using namespace ps2;
using std::string;

struct Word {
    const char *en, *zh, *ja, *es, *ar, *ko;
    const char *text() const {
        static const auto lang = os::env("BIANCA_TRANSLATION") == "ds-en" ? "en" : os::env("DQ5_LANGUAGE");
        return lang == "ko" ? ko : lang == "es" ? es : lang == "ar" ? ar : (lang == "en" || lang == "it") ? en : lang == "zh" ? zh : ja;
    }
};
namespace label {
#define FIELD_WORD(id, e, z, j, s, a, k) constexpr Word id{e, z, j, s, a, k};
#include "field_words.hpp"
#undef FIELD_WORD
} // namespace label

// A field window has fixed-size, zero-terminated row buffers. Keep dynamic
// key names printable and short. Never feed control codes from keys.ini.
static string keyName(const string &s, unsigned limit) {
    string out;
    for (unsigned char c : s) {
        if (c == ',')
            break; // Primary binding only.
        if (out.size() == limit)
            break;
        out += (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ? char(c) : ' ';
    }
    return out;
}
enum class Page { root, picture, artwork, boost, keys, confirm, records };
struct Session {
    Page page = Page::root, parent = Page::root;
    int origin = 0, offset = 0;
    C confirm = C::none;
    bianca::native::Window window{};
    std::uint64_t touched = 0, until = 0;
    bool direct = false, cue = false;
    void select(int index) { window.select(index); }
    void send(C choice, int step = 1) {
        if (command == C::none) {
            argument = step;
            command = choice;
        }
    }
    void ask(C action, int row) {
        parent = page;
        origin = row;
        confirm = action;
        page = Page::confirm;
        select(1);
    }
    void previous() {
        if (page == Page::confirm) {
            page = parent;
            select(origin);
        } else if (page == Page::artwork) {
            page = Page::picture;
            select(14);
        } else {
            select(page == Page::picture ? 3 : page == Page::boost ? 4 : page == Page::records ? 8 : 6);
            page = Page::root;
        }
    }
    bool update(bianca::native::Window w, bool init) {
        std::lock_guard guard(lock);
        if (init || w != window || !active) {
            *this = {};
            window = w;
            active = true;
            select(0);
            std::fprintf(stderr, "[field] Tactics / Settings at %llu\n", (unsigned long long)frame_count());
        }
        touched = frame_count();
        until = 0;
        const auto &v = values;
        const int row = w.row();
        const unsigned edge = init ? 0 : w.edge();
        const unsigned repeat = init ? 0 : w.repeat();
        const bool ok = edge & 0x3402;
        const int step = repeat & 0x80080 ? -1 : (repeat & 0x20020 || ok) ? 1 : 0;
        constexpr int batch = 8;
        const int count = std::min(batch, std::max(0, int(v.bindings.size()) - offset));
        // Leave the game's own sliders, live mixer, confirm and rollback intact.
        bool handled = true;
        if (v.capture) {
            select(origin);
        } else if (direct || (edge & 0xc100)) {
            if (direct)
                w.press(0x4000);
            if (direct || page == Page::root)
                handled = false;
            else
                previous();
            direct = false;
        } else if (page == Page::root) {
            if (row < 3)
                handled = false;
            else if (row >= 12 && row < 15 && step) {
                constexpr C extra[]{C::translation, C::invert_x, C::quick_action};
                send(extra[row - 12], step);
            } else if (row == 5 && step)
                send(ok ? C::set_language : C::language, step);
            else if (ok) {
                switch (row) {
                case 3:
                    page = Page::picture;
                    select(0);
                    break;
                case 4:
                    page = Page::boost;
                    select(0);
                    break;
                case 6:
                    page = Page::keys;
                    offset = 0;
                    select(0);
                    break;
                case 7:
                    send(C::confirm_button);
                    break;
                case 8:
                    page = Page::records;
                    select(0);
                    break;
                case 9:
                    send(C::history);
                    break;
                case 10:
                    ask(C::title, row);
                    break;
                case 11:
                    ask(C::quit, row);
                    break;
                }
            }
        } else if (page == Page::records) {
            if (row == 2 && step)
                send(C::auto_save, step);
            else if (ok && row == 3)
                send(C::travel_log);
            else if (ok && row < 2)
                send(row ? C::browse_load : C::browse_save);
            else if (ok)
                previous();
        } else if (page == Page::confirm && ok) {
            if (!row)
                send(confirm);
            previous();
        } else if (page == Page::keys && ok) {
            if (row < count) {
                origin = row;
                send(C::key_edit, offset + row);
            } else if (row == count) {
                offset = offset + batch < int(v.bindings.size()) ? offset + batch : 0;
                select(0);
            } else if (row == count + 1)
                ask(C::key_defaults, row);
            else
                previous();
        } else if (step && page == Page::artwork) {
            constexpr C options[]{C::speaker_box, C::item_icons, C::battle_portraits, C::portrait_frame};
            if (row < int(std::size(options))) send(options[row], step);
            else if (ok) previous();
        } else if (step && (page == Page::picture || page == Page::boost)) {
            constexpr C picture[]{C::look,       C::crt,       C::scale,      C::textures,    C::sharp_2d,    C::overscan,
                                  C::widescreen, C::ui_layout, C::fullscreen, C::screen_mode, C::fps, C::portraits,
                                  C::font_style, C::font_size};
            static_assert(std::size(picture) == 14);
            constexpr C boost[]{C::exp,   C::gold,     C::speed,  C::encounters,
                                C::drops, C::recruits, C::reveal, C::auto_save};
            if (page == Page::picture && row < int(std::size(picture)))
                send(picture[row], step);
            else if (page == Page::picture && row == int(std::size(picture)) && ok) {
                page = Page::artwork;
                select(0);
            } else if (page == Page::boost && row < int(std::size(boost)))
                send(boost[row], step);
            else if (ok)
                previous();
        }
        draw();
        // Let the disc play its confirmation cue, then return before the
        // audio handler pops both windows. Do not close on a PC command.
        cue = handled && ok && !init && !v.capture;
        return handled && !cue;
    }
    void draw() {
        using namespace label;
        const auto &v = values;
        int rows = 0;
        const Word *heading = &settings;
        static const bool english = os::env("BIANCA_TRANSLATION") == "ds-en" || os::env("DQ5_LANGUAGE") == "en" || os::env("DQ5_LANGUAGE") == "es" || os::env("DQ5_LANGUAGE") == "it";
        static const bool arabic = os::env("DQ5_LANGUAGE") == "ar";
        auto line = [&](string name, string value = {}) {
            string text = english || arabic ? "  " : "\x81\x40";
            if (arabic && !value.empty())
                std::swap(name, value);
            text += name;
            if (!value.empty()) {
                const int cells = typography::TextDecoder::cells(name);
                text.append(std::max(1, (english ? 13 : arabic ? 10 : 7) - cells), ' ');
                text += value;
            }
            window.line(rows++, text);
        };
        auto yesno = [](bool x) { return (x ? on : off).text(); };
        auto times = [](int n) { return std::to_string(n) + "x"; };
        // The field font has no printable ASCII percent sign.
        auto rate = [](unsigned index) { return index == rates::maximum ? "MAX" : rates::display(index); };
        switch (page) {
        case Page::root: {
            rows = 3; // The first three strings have just been drawn by the disc.
            line(picture.text());
            line(boosts.text());
            string name = v.language == 5 ? "Italiano" : (v.language == 6 ? ko : v.language == 4 ? es : v.language == 3 ? ar : v.language == 2 ? en : v.language == 1 ? cn : jp).text();
            if (v.status == Values::unavailable || v.status == Values::failed)
                name = missing.text();
            if (v.status == Values::fixed)
                name = locked.text();
            if (v.status == Values::missing)
                name += string(" ") + add.text();
            if (v.status == Values::importing || v.status == Values::saved)
                name = string(start.text()) + " " + name;
            if (v.status == Values::next)
                name += string(" ") + apply.text();
            line(language.text(), name);
            line(keys.text());
            line(confirmButton.text(), v.confirm_button);
            line(slots.text());
            line(diary.text());
            line(home.text());
            line(quit.text());
            using Text = controls::Text;
            line(storyText.text(), v.text == Text::external ? locked.text() :
                 v.text == Text::needDisc ? needDisc.text() : v.text == Text::needImport ? needUS.text() :
                 v.english ? dsEnglish.text() : discText.text());
            line(invertX.text(), yesno(controls::invertX));
            line(quickAction.text(), yesno(controls::quickAction));
            break;
        }
        case Page::records:
            heading = &slots;
            line(save.text());
            line(load.text());
            line(autoSave.text(), yesno(journey::automatic));
            line(logbook.text());
            line(back.text());
            break;
        case Page::picture: {
            heading = &picture;
            const Word filters[]{normal, normal, soft, soft, clear, clear};
            const Word sharpness[]{soft, clear, strong};
            const char *crts[]{off.text(), "Hyllian", "zfast", "Beans F", "Beans", "Guest", "Custom"};
            const char *crops[]{off.text(), "3%", "5%", "7%", "10%"};
            line(filter.text(), string(filters[std::clamp(v.look, 0, 5)].text()) + (v.look % 2 ? " AA" : ""));
            line("CRT", v.crt < 0 ? missing.text() : crts[std::min(v.crt, 6)]);
            line(scale.text(), times(v.scale));
            line(label::textures.text(), !journey::texturePack ? missing.text() : yesno(journey::textures));
            line(sharp.text(), v.locked ? locked.text() : sharpness[std::clamp(v.sharp, 0, 2)].text());
            line(crop.text(), crops[std::clamp(v.crop, 0, 4)]);
            line(aspect.text(), v.wide ? "16:9" : "4:3");
            line(layout.text(), v.layout ? wide.text() : "4:3");
            line(full.text(), yesno(v.full));
            line(screenMode.text(), journey::custom      ? locked.text()
                                    : journey::mode == 2 ? "240i"
                                    : journey::mode == 1 ? "240p"
                                                         : "HD");
            line(frameRate.text(), journey::rateName(journey::motion));
            line(chatPortraits.text(), yesno(journey::portraits));
            line(fontStyle.text(), typography::labels[typography::style]);
            line(fontSize.text(), typography::FontSize::multipliers[typography::FontSize::index]);
            line(next.text());
            line(back.text());
            break;
        }
        case Page::artwork: {
            heading = &picture;
            line(speakerBox.text(), yesno(journey::speakerBox));
            line(itemIcons.text(), yesno(journey::itemIcons));
            line(battlePortraits.text(), yesno(journey::battlePortraits));
            line(portraitFrame.text(), yesno(journey::portraitFrame));
            line(back.text());
            break;
        }
        case Page::boost:
            heading = &boosts;
            line(label::exp.text(), times(v.boosts[0]));
            line(gold.text(), times(v.boosts[1]));
            line(speed.text(), times(v.boosts[2]));
            line(encounters.text(), rate(v.boosts[3]));
            line(drops.text(), rate(v.boosts[4]));
            line(recruits.text(), rate(v.boosts[5]));
            line(dialogRate.text(), journey::rate == 8 ? instant.text() : times(journey::rate));
            line(autoSave.text(), yesno(journey::automatic));
            line(back.text());
            break;
        case Page::keys:
            heading = &keys;
            for (int i = offset; i < std::min(int(v.bindings.size()), offset + 8); ++i) {
                const auto &b = v.bindings[i];
                constexpr Word buttons[]{pad0, pad1, pad2,  pad3,  pad4,  pad5,  pad6,  pad7,
                                         pad8, pad9, pad10, pad11, pad12, pad13, pad14, pad15};
                string action = i < 16 ? buttons[i].text() : i == 25 ? "L3 R3" : keyName(b.button, 6);
                line(action, v.capture && i - offset == origin ? press.text() : keyName(b.keys, english ? 12 : 7));
            }
            line(next.text(), std::to_string(offset + 8 < int(v.bindings.size()) ? offset / 8 + 2 : 1));
            line(label::reset.text());
            line(back.text());
            break;
        case Page::confirm:
            heading = &label::confirm;
            line((confirm == C::quit    ? quit
                  : confirm == C::title ? home
                  : confirm == C::load  ? load
                                        : label::reset)
                     .text());
            line(back.text());
            break;
        }
        window.title(heading->text());
        // Match the disc's 22-pixel line height and title/border insets.
        // Keep the bottom edge clear of the party panel.
        // English on the Japanese disc still uses full-width command cells.
        // Keep the right edge fixed and allow the value column to fit.
        static const bool translated = os::env("BIANCA_TRANSLATION") == "ds-en" && os::env("DQ5_LANGUAGE") == "ja";
        const int width = translated ? 448 : 288;
        window.layout(494 - width, std::max(14, 92 - 22 * std::max(0, rows - 12)), width, 38 + 22 * rows, rows);
        if (window.row() >= unsigned(rows))
            select(0);
    }
};
static Session session;
static void reset() {
    shortcut = active = false;
    session = {};
}
static void tick() {
    auto f = frame_count();
    if (active && (f < session.touched || f > session.touched + 4))
        reset();
    if (shortcut.exchange(false)) {
        if (active)
            session.direct = true;
        else if (books::view().page == books::game)
            session.until = f + 24;
    }
}
} // namespace field
