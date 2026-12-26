// Optional offscreen example. Never open a display or request a system input device.
#include "party_example.hpp"
#include <pango/pangocairo.h>
#include <cstdio>
#include <cstdlib>

using namespace bianca::party;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "failure at %d\n", __LINE__);                                               \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (false)

int main() {
    Party p;
    p.install(example::packs());
    CHECK(p.join("guild.scout"));
    const std::string_view flags[]{"route.open"};
    auto *surface = cairo_image_surface_create(CAIRO_FORMAT_A8, 640, 160);
    auto *cr = cairo_create(surface);
    auto *font = pango_font_description_from_string("Noto Sans 22");
    auto *layout = pango_cairo_create_layout(cr);
    auto *ctx = pango_layout_get_context(layout);
    pango_layout_set_font_description(layout, font);
    pango_layout_set_width(layout, 600 * PANGO_SCALE);
    pango_layout_set_auto_dir(layout, false);
    pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    for (auto l : {Language::en, Language::ja, Language::zh, Language::ar}) {
        CHECK(p.begin({"hill", flags}, l));
        auto &q = *p.reading();
        const char *locales[] = {"en", "ja", "zh-cn", "ar"};
        pango_context_set_language(ctx, pango_language_from_string(locales[unsigned(l)]));
        pango_context_set_base_dir(ctx, q.rtl() ? PANGO_DIRECTION_RTL : PANGO_DIRECTION_LTR);
        pango_layout_context_changed(layout);
        pango_layout_set_alignment(layout, q.rtl() ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT);
        pango_layout_set_text(layout, q.text.data(), q.text.size());
        if (pango_layout_get_unknown_glyphs_count(layout)) {
            std::fprintf(stderr, "Missing font coverage for %s\n", locales[unsigned(l)]);
            return 77;
        }
        PangoRectangle a, b, ink;
        auto pos = q.text.find("12");
        CHECK(pos != std::string::npos);
        pango_layout_index_to_pos(layout, pos, &a);
        pango_layout_index_to_pos(layout, pos + 1, &b);
        CHECK(a.x < b.x && a.y == b.y);
        pango_layout_get_pixel_extents(layout, &ink, nullptr);
        CHECK(ink.width > 80 && ink.x >= -2 && ink.x + ink.width <= 602 && ink.y >= 0 &&
              ink.y + ink.height < 140);
        CHECK(q.rtl() ? ink.x + ink.width > 595 : ink.x < 5);
        // Shape the complete line. Clip unrevealed clusters without reflowing the digits.
        while (!q.complete()) {
            p.reveal(1);
            auto *attr = pango_attr_list_new();
            auto *hidden = pango_attr_foreground_alpha_new(1);
            hidden->start_index = q.visibleBytes;
            pango_attr_list_insert(attr, hidden);
            pango_layout_set_attributes(layout, attr);
            pango_attr_list_unref(attr);
            PangoRectangle next;
            pango_layout_index_to_pos(layout, pos, &next);
            CHECK(a.x == next.x && a.y == next.y);
            cairo_move_to(cr, 20, 8);
            pango_cairo_show_layout(cr, layout);
        }
        CHECK(cairo_status(cr) == CAIRO_STATUS_SUCCESS);
        pango_layout_set_attributes(layout, nullptr);
        CHECK(p.finish());
    }
    g_object_unref(layout);
    pango_font_description_free(font);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
}
