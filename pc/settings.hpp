#pragma once
// Included by the window host after the bitmap fallback and notice painter.
#include "title.hpp"
#include "journal.hpp"

namespace quickmenu {
namespace {
namespace L = books::labels;
using C = Command;
struct Option {
    L::Id label;
    C command;
};
constexpr Option picture[] = {{L::look, C::look},        {L::crt, C::crt},         {L::scale, C::scale},
                              {L::textures, C::textures},
                              {L::sharp, C::sharp_2d},   {L::crop, C::overscan},   {L::aspect, C::widescreen},
                              {L::layout, C::ui_layout}, {L::full, C::fullscreen}, {L::screenMode, C::screen_mode},
                              {L::frameRate, C::fps}, {L::chatPortraits, C::portraits}, {L::fontStyle, C::font_style},
                              {L::fontSize, C::font_size}, {L::speakerBox, C::speaker_box},
                              {L::itemIcons, C::item_icons}, {L::battlePortraits, C::battle_portraits},
                              {L::portraitFrame, C::portrait_frame}};
constexpr Option controls[] = {
    {L::lang, C::language}, {L::keys, C::keys}, {L::edit, C::change_keys}, {L::confirmButton, C::confirm_button},
    {L::translation, C::translation}, {L::invertX, C::invert_x}, {L::quickAction, C::quick_action}};
constexpr Option boosts[] = {
    {L::exp, C::exp},     {L::gold, C::gold},         {L::speed, C::speed},       {L::encounters, C::encounters},
    {L::drops, C::drops}, {L::recruits, C::recruits}, {L::dialogRate, C::reveal}, {L::autoSave, C::auto_save}};
constexpr Option audio[] = {{L::sound, C::sound}, {L::music, C::music}, {L::fx, C::effects}, {L::text, C::text_speed}};
struct Group {
    L::Id label;
    C command;
    const Option *items = nullptr;
    int size = 0;
};
constexpr Group groups[] = {{L::resume, C::resume},
                            {L::save, C::save},
                            {L::load, C::load},
                            {L::video, C::none, picture, std::size(picture)},
                            {L::system, C::none, controls, std::size(controls)},
                            {L::aid, C::none, boosts, std::size(boosts)},
                            {L::defaults, C::none, audio, std::size(audio)},
                            {L::home, C::resume},
                            {L::title, C::title},
                            {L::quit, C::quit}};
constexpr int titleRows[] = {3, 4, 5, 6, 7}, pauseRows[] = {0, 1, 2, 3, 4, 5, 8, 9};
constexpr int visibleKeys = 8;
const Group &group(bool title, int i) {
    return groups[title ? titleRows[i] : pauseRows[i]];
}

struct Label {
    L::Id id;
    std::string ascii;
    Label(L::Id i) : id(i) {}
    Label(std::string s) : id(L::ascii), ascii(std::move(s)) {}
};
Label value(C cmd, const Values &v) {
    auto n = [](int x) { return std::to_string(x); };
    switch (cmd) {
    case C::screen_mode:
        if (journey::custom)
            return L::custom;
        return std::string(journey::mode == 2 ? "240i" : journey::mode == 1 ? "240p" : "HD");
    case C::font_style:
        return std::string(typography::labels[typography::style]);
    case C::font_size:
        return n(typography::FontSize::percent[typography::FontSize::index]) + "%";
    case C::translation:
        return ::controls::english ? L::dsEnglish : L::discText;
    case C::invert_x:
        return ::controls::invertX ? L::on : L::off;
    case C::quick_action:
        return ::controls::quickAction ? L::on : L::off;
    case C::speaker_box:
        return journey::speakerBox ? L::on : L::off;
    case C::portraits:
        return journey::portraits ? L::on : L::off;
    case C::textures:
        return !journey::texturePack ? L::missing : journey::textures ? L::on : L::off;
    case C::fps:
        return journey::rateName(journey::motion);
    case C::item_icons:
        return journey::itemIcons ? L::on : L::off;
    case C::battle_portraits:
        return journey::battlePortraits ? L::on : L::off;
    case C::portrait_frame:
        return journey::portraitFrame ? L::on : L::off;
    case C::auto_save:
        return journey::automatic ? L::on : L::off;
    case C::reveal:
        if (journey::rate == 8)
            return L::instantText;
        return n(journey::rate) + "x";
    case C::look:
        if (v.look == "Crisp")
            return L::crisp;
        if (v.look == "Crisp + smooth edges")
            return L::crispAA;
        if (v.look == "Sharp")
            return L::clear;
        if (v.look == "Sharp + smooth edges")
            return L::sharpAA;
        if (v.look == "Soft")
            return L::soft;
        return L::softAA;
    case C::crt:
        if (v.crt.empty())
            return L::missing;
        if (v.crt == "Off")
            return L::off;
        if (v.crt == "Custom")
            return L::custom;
        return v.crt;
    case C::scale:
        if (v.scale_now == 1)
            return L::native;
        return n(v.scale_now) + "x";
    case C::sharp_2d: {
        int i = v.sharp_locked ? v.sharp_now : v.sharp_next;
        return !i ? L::soft : i == 1 ? L::clear : L::max;
    }
    case C::overscan: {
        constexpr int pct[] = {0, 3, 5, 7, 10};
        if (v.overscan <= 0 || v.overscan > 4)
            return L::off;
        return n(pct[v.overscan]) + "%";
    }
    case C::widescreen:
        return std::string(v.widescreen ? "16:9" : "4:3");
    case C::ui_layout:
        return v.wide_ui ? L::wide : L::compat;
    case C::fullscreen:
        return v.fullscreen ? L::on : L::off;
    case C::confirm_button:
        if (!confirm::connected)
            return L::missing;
        return static_cast<L::Id>(books::commands.button(confirm::selected()));
    case C::language:
        if (v.language.empty())
            return L::missing;
        if (v.language == "Japanese")
            return L::jp;
        if (v.language == "English")
            return L::en;
        if (v.language == "Chinese")
            return L::cn;
        if (v.language == "Spanish")
            return L::es;
        if (v.language == "Arabic")
            return L::ar;
        if (v.language == "Korean")
            return L::ko;
        return v.language;
    case C::encounters:
    case C::drops:
    case C::recruits:
        return rates::display(v.boosts[int(cmd) - int(C::exp)]);
    case C::exp:
    case C::gold:
    case C::speed:
        return n(v.boosts[int(cmd) - int(C::exp)]) + "x";
    case C::sound:
        return v.audio[0] ? L::mono : L::stereo;
    case C::music:
    case C::effects:
    case C::text_speed:
        return n(1 + v.audio[int(cmd) - int(C::sound)]) + (cmd == C::text_speed ? " / 8" : " / 5");
    default:
        return L::none;
    }
}
L::Id hint(C cmd, const Values &v) {
    if (cmd == C::translation) {
        using Text = ::controls::Text;
        switch (::controls::text) {
        case Text::external: return L::locked;
        case Text::needDisc: return L::dsDisc;
        case Text::needImport: return L::dsImport;
        case Text::available: return L::restart;
        }
    }
    if (cmd == C::quick_action)
        return L::actionHint;
    if (cmd == C::auto_save)
        return L::autoHint;
    if (cmd == C::reveal)
        return L::textHint;
    if (cmd == C::language) {
        using S = Values::LanguageState;
        switch (v.language_state) {
        case S::external:
        case S::locked:
            return L::locked;
        case S::missing:
            return L::install;
        case S::importable:
            return L::importDisc;
        case S::saved:
            return L::restart;
        case S::importing:
            return L::importNext;
        case S::failed:
            return L::failed;
        default:
            return L::languageHint;
        }
    }
    if (cmd == C::textures && !journey::texturePack)
        return L::texturesHint;
    if (cmd == C::sharp_2d && v.sharp_locked)
        return L::locked;
    if (cmd == C::sharp_2d && v.sharp_next != v.sharp_now)
        return L::restart;
    if (cmd == C::widescreen && v.widescreen_built)
        return L::locked;
    if (cmd >= C::exp && cmd <= C::recruits)
        return L::boostHint;
    if (cmd >= C::sound && cmd <= C::text_speed)
        return L::newHint;
    if (cmd == C::confirm_button || cmd == C::change_keys || cmd == C::keys)
        return L::help;
    return L::adjust;
}
} // namespace

void Menu::open(bool title) {
    settings_ = title;
    open_ = true;
    quit_armed_ = capturing_ = defaults_armed_ = false;
    page_ = Page::main;
    selected_ = group_ = top_ = 0;
    targets.clear();
}
int Menu::count() const {
    if (page_ == Page::keys)
        return key_rows_ + (read_only_ ? 1 : 2);
    if (page_ == Page::options)
        return group(settings_, group_).size;
    return settings_ ? std::size(titleRows) : std::size(pauseRows);
}
void Menu::fit() {
    if (selected_ < key_rows_)
        top_ = std::clamp(top_, selected_ - visibleKeys + 1, selected_);
    top_ = std::clamp(top_, 0, std::max(0, key_rows_ - visibleKeys));
}
void Menu::move(int delta) {
    quit_armed_ = defaults_armed_ = false;
    int n = count();
    selected_ = (selected_ + delta % n + n) % n;
    if (page_ == Page::keys)
        fit();
    if (page_ == Page::main)
        group_ = selected_;
}
bool Menu::back() {
    if (page_ == Page::main)
        return false;
    if (page_ == Page::keys) {
        page_ = Page::options;
        selected_ = origin_;
    } else {
        page_ = Page::main;
        selected_ = group_;
    }
    quit_armed_ = capturing_ = defaults_armed_ = false;
    return true;
}
Command Menu::choose() {
    if (page_ == Page::keys) {
        if (selected_ == count() - 1) {
            back();
            return C::none;
        }
        if (read_only_)
            return C::none;
        if (selected_ == key_rows_) {
            defaults_armed_ = !defaults_armed_;
            return defaults_armed_ ? C::none : C::key_defaults;
        }
        capturing_ = true;
        return C::key_edit;
    }
    auto &g = group(settings_, group_);
    if (page_ == Page::main) {
        if (g.size) {
            page_ = Page::options;
            selected_ = 0;
            return C::none;
        }
        if ((g.command == C::title || g.command == C::quit) && !quit_armed_) {
            quit_armed_ = true;
            return C::none;
        }
        return g.command;
    }
    C c = g.items[selected_].command;
    if (c == C::language)
        return C::set_language;
    if (c == C::keys || c == C::change_keys) {
        read_only_ = c == C::keys;
        origin_ = selected_;
        page_ = Page::keys;
        top_ = selected_ = 0;
        return C::change_keys;
    }
    return c;
}
Command Menu::side() const {
    if (page_ != Page::options)
        return C::none;
    C c = group(settings_, group_).items[selected_].command;
    return c == C::confirm_button || c == C::keys || c == C::change_keys ? C::none : c;
}
bool Menu::select_at(int x, int y) {
    if (capturing_)
        return false;
    for (auto &t : targets) {
        if (x < t.x || y < t.y || x >= t.x + t.width || y >= t.y + t.height)
            continue;
        if (t.page != page_ || t.index != selected_)
            quit_armed_ = defaults_armed_ = false;
        page_ = t.page;
        selected_ = t.index;
        if (page_ == Page::main)
            group_ = selected_;
        return true;
    }
    return false;
}

void Menu::draw(int w, int h, const Values &v, Picture &out) {
    auto &font = books::commands;
    if (!font.loaded)
        font.read();
    const books::Grid g(w, h, v.widescreen && v.wide_ui, v.retro);
    const auto scale = g.scale;
    auto px = [&](int n) { return g.px(n); };
    const int left = g.left, right = g.x(books::Layout::split);
    const int end = g.x(books::Layout::end), top = g.top;
    const int hintY = g.y(355);
    int step = g.step;
    out.x = std::max(0, left - px(19));
    out.y = std::max(0, top - g.cap);
    out.width = std::max(1, std::min(w, end) - out.x);
    out.height = std::max(1, std::min(h, hintY + px(84)) - out.y);
    out.rgba.assign(size_t(out.width) * out.height, 0);
    auto ink = font.window(out, !v.at_title);
    auto &sword = font.sword;
    sword.height = sword.pitch = 0;
    targets.clear();
    int commandSize = font.commandFont(g);
    auto label = [&](const Label &s, int x, int cy, int width, int tone = 255, int align = 0, int size = 34) {
        if (s.id == L::none)
            return;
        bool ascii = s.id == L::ascii;
        auto &alphabet = font.line[L::ascii];
        bool fallback = alphabet.size() != 95 || font.line[s.id].empty();
        auto text = ascii ? s.ascii : std::string(L::english(s.id));
        if (fallback) {
            int unit = std::max(1, std::min(px(size) / 10, width / std::max(1, int(text.size()) * 6)));
            int start = x + align * (width - int(text.size()) * 6 * unit) / 2;
            Canvas{out}.text(start - out.x, cy - 4 * unit - out.y, unit, text, rgba(tone, tone, tone, 255));
            return;
        }
        const float length = font.measure(s.id, text);
        int unit = typography::WindowLayout::fit(length, width, std::min({commandSize, typography::FontSize::pixels(px(size), step), step}));
        if (font.rtl && !ascii && !align)
            align = 2;
        font.text(ink, s.id, x + align * (width - int(length * unit)) / 2, cy, unit, tone, text);
    };
    auto frame = [&](int x, int y, int width, int rows, bool dim = false) {
        ink.frame(x, y - g.cap, width, rows * step + 2 * g.cap, scale, dim);
    };
    auto item = [&](Page page, int i, int x, int cy, int width, bool lit, bool active) {
        targets.push_back({x, cy - step / 2, width, step, i, page});
        if (lit) {
            int panel = 2 + int(page) * 2 + int(x == right);
            if (active && v.at_title) {
                sword.panel = panel;
                sword.tip = x + g.pad - px(6);
                sword.target = cy;
                sword.pitch = step;
                sword.scale = scale;
                sword.renderScale = v.scale_now;
                return;
            }
            float position = active ? font.cursor.move(panel, cy, step, v.ticks) : float(cy);
            ink.pointer(x + g.pad - px(6), position, scale, active, v.ticks);
        }
    };
    auto row = [&](int i) { return top + i * step + step / 2; };
    const int leftText = left + g.pad, rightText = right + g.pad;
    const int available = g.width - g.pad - px(12);
    const int valueLeft = right + px(353), valueRight = end - px(18);
    Label message = quit_armed_ ? L::again : settings_ ? L::choose : L::help;
    if (page_ == Page::keys) {
        key_rows_ = int(v.key_rows.size());
        selected_ = std::min(selected_, count() - 1);
        fit();
        const int shown = std::min(visibleKeys, key_rows_ - top_);
        frame(left, top, g.width, 1, true);
        label(read_only_ ? L::keys : L::edit, leftText, row(0), available, 209);
        frame(left, top + step + g.gap, g.width, count() - key_rows_);
        for (int i = key_rows_; i < count(); ++i) {
            int y = row(1 + i - key_rows_) + g.gap;
            label(i == count() - 1 ? L::back : L::restore, leftText, y, available);
            item(Page::keys, i, left, y, g.width, i == selected_, true);
        }
        frame(right, top, end - right, shown + 1);
        for (int j = 0; j < shown; ++j) {
            int i = top_ + j, y = row(j);
            const auto &key = v.key_rows[i];
            Label name = key.label;
            if (i < 16)
                name = L::Id(L::up + i);
            if (i == 24)
                name = L::roll;
            if (i == 25)
                name = L::rage;
            label(name, rightText, y, valueLeft - rightText - px(12));
            if (key.keys.empty() || key.keys == "(none)")
                label(L::unbound, valueLeft, y, valueRight - valueLeft, 185, 2);
            else
                label(key.keys, valueLeft, y, valueRight - valueLeft, 235, 2);
            item(Page::keys, i, right, y, end - right, i == selected_, true);
        }
        label(std::to_string(top_ + 1) + " - " + std::to_string(top_ + shown) + " / " + std::to_string(key_rows_),
              rightText, row(shown), valueRight - rightText, 210, 2, 29);
        message = defaults_armed_ ? L::confirmReset : capturing_ ? L::capture : read_only_ ? L::bindings : L::bind;
        if (!read_only_ && !v.key_note.empty() && !defaults_armed_)
            label(v.key_note, left, hintY - step, end - left, 245, 1, 30);
    } else {
        const bool root = page_ == Page::main;
        const int n = settings_ ? std::size(titleRows) : std::size(pauseRows);
        const int split = settings_ ? 4 : 6;
        frame(left, top, g.width, split, !root);
        frame(left, top + split * step + g.gap, g.width, n - split, !root);
        for (int i = 0; i < n; ++i) {
            int y = row(i) + (i >= split ? g.gap : 0);
            item(Page::main, i, left, y, g.width, i == group_, root);
            label(group(settings_, i).label, leftText, y, available, root ? 255 : i == group_ ? 209 : 149);
        }
        auto &section = group(settings_, group_);
        if (section.size) {
            // Keep the left column aligned with the title. Only compress long option lists.
            step = std::min(g.step, (hintY - top - g.cap - px(6)) / int(section.size));
            frame(right, top, end - right, section.size);
            for (int i = 0; i < section.size; ++i) {
                int y = row(i);
                auto opt = section.items[i];
                auto current = value(opt.command, v);
                bool lit = !root && i == selected_;
                item(Page::options, i, right, y, end - right, lit, true);
                label(opt.label, rightText, y, valueLeft - rightText - px(12));
                if (current.id != L::none) {
                    label(current, valueLeft + px(30), y, valueRight - valueLeft - px(60), 255, 1);
                    if (lit && opt.command != C::confirm_button) {
                        label(std::string("<"), valueLeft, y, px(30), 244, 1);
                        label(std::string(">"), valueRight - px(30), y, px(30), 244, 1);
                    }
                }
                if (lit)
                    message = hint(opt.command, v);
            }
        }
    }
    ink.frame(g.messageLeft, hintY, g.messageWidth, px(84), scale);
    // The hint doubles as a live preview, outside the fixed option rows.
    if (page_ == Page::options && group(settings_, group_).items[selected_].command == C::font_size) {
        step = px(60);
        commandSize = step;
    }
    label(message, g.messageLeft + px(24), hintY + px(42), g.messageWidth - px(48), 255, 1, 33);
    if (sword.pitch)
        sword.paint(ink, font.cursor, v.ticks);
}
} // namespace quickmenu
