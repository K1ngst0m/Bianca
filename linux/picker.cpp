// Offline fallback for standalone setup. Keep SDL out of the CLI and launcher.
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <clocale>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
using std::string;
using std::vector;

static bool accepts(const string &mode, const fs::path &p) {
    string ext = p.extension();
    for (auto &c : ext)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    if (mode == "disc")
        return ext == ".iso" || ext == ".chd";
    if (mode == "cartridge")
        return ext == ".nds" || ext == ".7z";
    return mode == "art" && ext == ".glb";
}

struct Browser {
    struct Row {
        fs::path path;
        bool folder;
    };
    string mode, message, error;
    fs::path home, dir, result;
    vector<Row> rows;
    int index = 0, top = 0, visible = 1;
    bool hidden = false, done = false, confirmed = false;
    bool selecting() const { return mode == "disc" || mode == "art" || mode == "cartridge"; }

    void visit(fs::path p) {
        std::error_code ec;
        vector<Row> next;

        fs::directory_iterator it(p, ec);
        if (ec) {
            error = "Cannot open folder: " + ec.message();
            return;
        }
        if (p.has_parent_path() && p != p.root_path())
            next.push_back({p.parent_path(), true});
        const auto start = next.size();
        for (; it != fs::directory_iterator(); it.increment(ec)) {
            const auto &path = it->path();
            if (!hidden && path.filename().native().starts_with('.'))
                continue;
            std::error_code why;
            if (it->is_directory(why))
                next.push_back({path, true});
            else if (accepts(mode, path) && it->is_regular_file(why))
                next.push_back({path, false});
        }
        if (ec) {
            error = "Cannot list folder: " + ec.message();
            return;
        }
        std::sort(next.begin() + start, next.end(), [](const Row &a, const Row &b) {
            if (a.folder != b.folder)
                return a.folder;
            return a.path < b.path;
        });
        int focus = next.size() > start ? int(start) : 0;
        if (p == dir.parent_path() || p == dir)
            for (size_t i = start; i < next.size(); ++i)
                if (next[i].path == dir)
                    focus = int(i);
        rows.swap(next);
        dir = p;
        index = focus;
        top = 0;
        error.clear();
    }
    void choose(fs::path p) {
        std::error_code ec;
        if (fs::is_directory(p, ec)) {
            visit(p);
            return;
        }
        if (!accepts(mode, p) || !fs::is_regular_file(p, ec)) {
            error = "Choose a readable file of the type shown above.";
            return;
        }
        result = p;
        done = confirmed = true;
    }
    void enter() {
        if (!selecting()) {
            done = true;
            confirmed = mode != "question" || index == 1;
        } else if (!rows.empty())
            choose(rows[index].path);
    }
    void move(int delta) {
        int count = selecting() ? int(rows.size()) : mode == "question" ? 2 : 1;
        index = std::clamp(index + delta, 0, std::max(0, count - 1));
    }
};

// Read only the glyphs we draw from the same BCF2 font used for local text packs.
struct Face {
    std::ifstream input;
    struct Letter {
        int advance;
        std::streampos mask;
        SDL_Texture *texture;
    };
    std::map<unsigned, Letter> letters;
    explicit Face(const fs::path &file) : input(file, std::ios::binary) {
        input.exceptions(std::ios::failbit | std::ios::badbit);
        char tag[4];
        uint32_t n;
        input.read(tag, 4).read(reinterpret_cast<char *>(&n), 4);
        if (std::memcmp(tag, "BCF2", 4) || n > 24000)
            throw std::runtime_error("Invalid setup font");
        for (unsigned i = 0; i < n; ++i) {
            uint32_t code;
            uint16_t advance;
            input.read(reinterpret_cast<char *>(&code), 4)
                .ignore(2)
                .read(reinterpret_cast<char *>(&advance), 2);
            letters.emplace(code, Letter{advance, input.tellg(), nullptr});
            input.seekg(56 * 56, std::ios::cur);
        }
        if (!letters.contains('?'))
            throw std::runtime_error("Incomplete setup font");
    }
    Letter &get(unsigned c) { return letters.at(letters.contains(c) ? c : '?'); }
    SDL_Texture *texture(SDL_Renderer *renderer, Letter &l) {
        if (!l.texture) {
            unsigned char mask[56 * 56];
            uint32_t pixels[56 * 56];
            input.seekg(l.mask).read(reinterpret_cast<char *>(mask), sizeof mask);
            for (int i = 0; i < 56 * 56; ++i)
                pixels[i] = 0xffffffu | (uint32_t(mask[i]) << 24);
            l.texture =
                SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 56, 56);
            if (!l.texture || SDL_UpdateTexture(l.texture, nullptr, pixels, 56 * 4))
                throw std::runtime_error(SDL_GetError());
            SDL_SetTextureBlendMode(l.texture, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(l.texture, SDL_ScaleModeLinear);
        }
        return l.texture;
    }
};

static std::wstring decode(const string &s) {
    std::wstring out;
    std::mbstate_t state{};
    for (size_t i = 0; i < s.size();) {
        wchar_t c;
        auto n = std::mbrtowc(&c, s.data() + i, s.size() - i, &state);
        if (!n || n > s.size() - i) {
            state = {};
            c = '?';
            n = 1;
        }
        out += c;
        i += n;
    }
    return out;
}

struct Panel {
    Browser &b;
    Face &face;
    SDL_Renderer *r;
    int w, h;
    static constexpr int gold = 0xffda86, plain = 0xf3f5ff, dim = 0xb8cadc, row = 33, list = 108;
    SDL_Rect home{}, up{}, downloads{}, cancel{}, open{};
    void rect(SDL_Rect box, int color) {
        SDL_SetRenderDrawColor(r, color >> 16, color >> 8, color, 255);
        SDL_RenderFillRect(r, &box);
    }
    void text(std::wstring s, int x, int y, int width, int color = plain, int size = 21, bool tail = false) {
        auto step = [&](unsigned c) { return (face.get(c).advance * size + 28) / 56; };
        int total = 0;
        for (auto c : s)
            total += step(c);
        if (total > width) {
            int available = width - 3 * step('.');
            size_t n = 0;
            while (n < s.size() && (available -= step(s[tail ? s.size() - 1 - n : n])) >= 0)
                ++n;
            s = tail ? L"..." + s.substr(s.size() - n) : s.substr(0, n) + L"...";
        }
        for (auto c : s) {
            auto glyph = face.texture(r, face.get(c));
            SDL_SetTextureColorMod(glyph, color >> 16, color >> 8, color);
            SDL_Rect dest{x, y, size, size};
            SDL_RenderCopy(r, glyph, nullptr, &dest);
            x += step(c);
        }
    }
    void button(SDL_Rect &box, int x, int y, int width, const wchar_t *label, bool focus = false) {
        box = {x, y, width, 36};
        rect(box, focus ? gold : 0x314259);
        text(label, x + 13, y + 7, width - 22, focus ? 0x111928 : plain);
    }
    void draw() {
        SDL_GetRendererOutputSize(r, &w, &h);
        rect({0, 0, w, h}, 0x101925);
        if (b.selecting()) {
            text(decode(b.message), 20, 12, w - 36, gold, 25);
            button(home, 20, 54, 84, L"Home");
            button(downloads, 112, 54, 126, L"Downloads");
            button(up, 246, 54, 58, L"Up");
            auto location = b.dir.native();
            if (b.dir == b.home || location.starts_with(b.home.native() + "/"))
                location.replace(0, b.home.native().size(), "~");
            text(decode(location), 320, 60, w - 344, dim, 20, true);
            b.visible = std::max(1, (h - list - 92) / row);
            b.top = std::clamp(b.top, b.index - b.visible + 1, b.index);
            for (int i = b.top; i < int(b.rows.size()) && i < b.top + b.visible; ++i) {
                auto &entry = b.rows[i];
                int y = list + (i - b.top) * row;
                if (i == b.index)
                    rect({20, y, w - 40, row}, 0x345773);
                if (entry.folder)
                    text(L">", 33, y + 5, 20, gold);
                bool parent = entry.path == b.dir.parent_path();
                text(parent ? L".." : decode(entry.path.filename()), 60, y + 5, w - 94, plain, 21,
                     i == b.index);
            }
            if (b.rows.empty())
                text(L"No matching files", 30, list, w - 60, dim);
            string kind = b.mode == "disc" ? "ISO / CHD" : b.mode == "art" ? "GLB" : "NDS / 7z";
            text(decode(b.error.empty() ? kind + "     Drop a file here     Ctrl+H: hidden files" : b.error),
                 22, h - 80, w - 44, b.error.empty() ? dim : gold, 19);
            text(std::to_wstring(b.rows.empty() ? 0 : b.index + 1) + L" / " + std::to_wstring(b.rows.size()),
                 22, h - 46, w - 256, dim);
            button(cancel, w - 230, h - 54, 100, L"Cancel");
            button(open, w - 120, h - 54, 100, L"Open", true);
        } else {
            text(L"Bianca", 24, 20, w - 48, gold, 28);
            int y = 71, line = 0;
            std::wstring run;
            auto flush = [&] {
                if (line >= b.top && y < h - 78) {
                    text(run, 24, y, w - 48);
                    y += 29;
                }
                run.clear();
                ++line;
            };
            int length = 0;
            auto body = decode(b.message);
            for (size_t i = 0; i < body.size(); ++i) {
                auto c = body[i];
                if (c == L' ') {
                    int word = 0;
                    for (size_t j = i; j < body.size() && (j == i || body[j] > L' '); ++j)
                        word += (face.get(body[j]).advance * 21 + 28) / 56;
                    if (length + word > w - 54) {
                        flush();
                        length = 0;
                        continue;
                    }
                }
                int size = (face.get(c).advance * 21 + 28) / 56;
                if (c == '\n' || length + size > w - 54) {
                    flush();
                    length = 0;
                    if (c == '\n')
                        continue;
                }
                run += c;
                length += size;
            }
            flush();
            if (b.mode == "question")
                button(cancel, w - 230, h - 54, 100, L"No", b.index == 0);
            button(open, w - 120, h - 54, 100, b.mode == "question" ? L"Yes" : L"OK",
                   b.mode != "question" || b.index == 1);
            b.visible = line;
        }
        SDL_RenderPresent(r);
    }
    void event(SDL_Event &e) {
        if (e.type == SDL_QUIT)
            b.done = true;
        if (e.type == SDL_DROPFILE) {
            if (b.selecting())
                b.choose(e.drop.file);
            SDL_free(e.drop.file);
        }
        if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
            SDL_Point p{e.button.x, e.button.y};
            if (SDL_PointInRect(&p, &cancel))
                b.done = true;
            else if (SDL_PointInRect(&p, &open)) {
                if (!b.selecting())
                    b.index = 1;
                b.enter();
            } else if (b.selecting()) {
                if (SDL_PointInRect(&p, &home))
                    b.visit(b.home);
                else if (SDL_PointInRect(&p, &downloads))
                    b.visit(b.home / "Downloads");
                else if (SDL_PointInRect(&p, &up))
                    b.visit(b.dir.parent_path());
                else if (p.y >= list && p.y < list + row * b.visible) {
                    int i = b.top + (p.y - list) / row;
                    if (i < int(b.rows.size())) {
                        bool activate = b.index == i && e.button.clicks == 2;
                        b.index = i;
                        if (activate)
                            b.enter();
                    }
                }
            }
        }
        if (e.type == SDL_MOUSEWHEEL) {
            if (b.selecting())
                b.move(-3 * e.wheel.y);
            else
                b.top = std::clamp(b.top - e.wheel.y, 0, b.visible - 1);
        }
        if (e.type != SDL_KEYDOWN)
            return;
        switch (e.key.keysym.sym) {
        case SDLK_ESCAPE:
            b.done = true;
            break;
        case SDLK_KP_ENTER:
        case SDLK_RETURN:
            if (!e.key.repeat)
                b.enter();
            break;
        case SDLK_UP:
        case SDLK_DOWN:
            if (b.selecting())
                b.move(e.key.keysym.sym == SDLK_UP ? -1 : 1);
            else
                b.top = std::clamp(b.top + (e.key.keysym.sym == SDLK_UP ? -1 : 1), 0, b.visible - 1);
            break;
        case SDLK_LEFT:
            b.move(-1);
            break;
        case SDLK_RIGHT:
            b.move(1);
            break;
        case SDLK_TAB:
            if (b.mode == "question")
                b.index = 1 - b.index;
            break;
        case SDLK_PAGEUP:
            b.move(-b.visible);
            break;
        case SDLK_PAGEDOWN:
            b.move(b.visible);
            break;
        case SDLK_HOME:
            b.move(-b.index);
            break;
        case SDLK_END:
            b.move(int(b.rows.size()) - b.index);
            break;
        case SDLK_BACKSPACE:
            if (b.selecting())
                b.visit(b.dir.parent_path());
            break;
        case SDLK_h:
            if (b.selecting() && (e.key.keysym.mod & KMOD_CTRL)) {
                b.hidden = !b.hidden;
                b.visit(b.dir);
            }
            break;
        }
    }
};

int main(int argc, char **argv) try {
    if (argc != 3)
        return 2;
    std::setlocale(LC_CTYPE, "C.UTF-8");
    Browser b;
    b.mode = argv[1];
    b.message = argv[2];
    if (!b.selecting() && b.mode != "info" && b.mode != "question" && b.mode != "warn")
        return 2;
    if (b.selecting()) {
        b.home = std::getenv("HOME") ? std::getenv("HOME") : "/";
        b.visit(b.home);
        if (b.dir.empty())
            b.visit("/");
    }
    Face face(fs::canonical("/proc/self/exe").parent_path().parent_path() / "companions.bft");
    if (SDL_Init(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
    // Wayland needs SDL's texture-backed window surface. X11 and the offline
    // audit driver can render directly to a software framebuffer.
    bool wayland = std::strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0;
    if (!wayland)
        SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
    string title = b.selecting() ? "Bianca - " + b.message : "Bianca";
    auto *window = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 760,
                                    b.selecting() ? 550 : 320, SDL_WINDOW_RESIZABLE);
    if (!window)
        throw std::runtime_error(SDL_GetError());
    SDL_SetWindowMinimumSize(window, 500, 300);
    auto *renderer = SDL_CreateRenderer(window, -1, wayland ? 0 : SDL_RENDERER_SOFTWARE);
    if (!renderer)
        throw std::runtime_error(SDL_GetError());
    SDL_EventState(SDL_MOUSEMOTION, SDL_IGNORE);
    Panel panel{b, face, renderer, 0, 0};
    while (!b.done) {
        panel.draw();
        SDL_Event e;
        if (!SDL_WaitEvent(&e))
            throw std::runtime_error(SDL_GetError());
        do {
            panel.event(e);
        } while (!b.done && SDL_PollEvent(&e));
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    if (!b.result.empty())
        std::cout << b.result.native() << '\n';
    return b.confirmed ? 0 : 1;
} catch (const std::exception &e) {
    std::cerr << "Setup window: " << e.what() << '\n';
    return 2;
}
