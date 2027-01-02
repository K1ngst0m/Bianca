#pragma once
namespace options {
using quickmenu::Command;
using quickmenu::Values;
namespace L = books::labels;
using C = Command;
struct Option {
    L::Id label;
    C command;
};
constexpr Option picture[] = {{L::look, C::look},
                              {L::crt, C::crt},
                              {L::scale, C::scale},
                              {L::textures, C::textures},
                              {L::sharp, C::sharp_2d},
                              {L::crop, C::overscan},
                              {L::cameraZoom, C::camera_zoom},
                              {L::aspect, C::widescreen},
                              {L::layout, C::ui_layout},
                              {L::full, C::fullscreen},
                              {L::screenMode, C::screen_mode},
                              {L::frameRate, C::fps},
                              {L::chatPortraits, C::portraits},
                              {L::fontStyle, C::font_style},
                              {L::fontSize, C::font_size},
                              {L::speakerBox, C::speaker_box},
                              {L::itemIcons, C::item_icons},
                              {L::battlePortraits, C::battle_portraits},
                              {L::portraitFrame, C::portrait_frame}};
constexpr Option controls[] = {{L::lang, C::language},
                               {L::keys, C::keys},
                               {L::edit, C::change_keys},
                               {L::confirmButton, C::confirm_button},
                               {L::translation, C::translation},
                               {L::invertX, C::invert_x},
                               {L::quickAction, C::quick_action},
                               {L::zoomControls, C::zoom_controls}};
constexpr Option boosts[] = {
    {L::exp, C::exp},     {L::gold, C::gold},         {L::speed, C::speed},       {L::encounters, C::encounters},
    {L::drops, C::drops}, {L::recruits, C::recruits}, {L::dialogRate, C::reveal}, {L::autoSave, C::auto_save}};
constexpr Option audio[] = {{L::sound, C::sound}, {L::music, C::music}, {L::fx, C::effects}, {L::text, C::text_speed}};
struct Label {
    L::Id id;
    std::string ascii;
    Label(L::Id i) : id(i) {}
    Label(std::string s) : id(L::ascii), ascii(std::move(s)) {}
};
inline Label value(C cmd, const Values &v) {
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
    case C::camera_zoom:
        if (int percent = journey::cameraZoom)
            return (percent > 0 ? "+" : "") + n(percent) + "%";
        return L::off;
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
inline L::Id hint(C cmd, const Values &v) {
    if (cmd == C::translation) {
        using Text = ::controls::Text;
        switch (::controls::text) {
        case Text::external:
            return L::locked;
        case Text::needDisc:
            return L::dsDisc;
        case Text::needImport:
            return L::dsImport;
        case Text::available:
            return L::restart;
        }
    }
    if (cmd == C::zoom_controls)
        return L::bind;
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
} // namespace options
