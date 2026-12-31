#pragma once
#include "native_text.hpp"
namespace ps2::gs::gpu::skin {
// Map the active edition only. Addresses and aliases stay out of the
// portable font and paragraph code.
struct GameFont : NativeText {
    std::unordered_map<std::string, unsigned> ink;
    unsigned char tile[288]{};
    size_t want = 0, used = 0;
    unsigned cached = 0;
    unsigned glyphs = 0, edges = 0, misses = 0;
    // Match an authored title block only when every decoded byte agrees.
    // Other video, cuts, and artwork are left in the standard upload.
    std::unordered_map<std::string, unsigned> credits;
    unsigned titleSamples = 0;
    void titles(const std::string &path, std::vector<uint32_t> &words) {
        std::ifstream movie(os::path(path + ".credits"), std::ios::binary);
        char magic[4];
        uint32_t count = 0;
        if (!movie.read(magic, 4) || std::memcmp(magic, "BCR1", 4) ||
            !movie.read(reinterpret_cast<char *>(&count), 4) || count > 4096)
            return;
        std::unordered_map<std::string, unsigned> out;
        std::vector<uint32_t> data(count * 1024);
        for (unsigned i = 0; i < count; i++) {
            std::string key(1028, 0);
            if (!movie.read(key.data(), 1028) ||
                !movie.read(reinterpret_cast<char *>(data.data() + 1024 * i), 4096))
                return;
            out.emplace(std::move(key), unsigned(words.size() / 1024) + i);
        }
        if (out.size() != count || movie.peek() != EOF || words.size() % 1024) return;
        credits.swap(out);
        words.insert(words.end(), data.begin(), data.end());
    }
    unsigned title(unsigned x, unsigned y, const void *data) {
        if (credits.empty()) return 0;
        uint32_t xy = x | ((y % 512) << 16);
        std::string k(reinterpret_cast<const char *>(&xy), 4);
        k.append(reinterpret_cast<const char *>(data), 1024);
        const auto hit = credits.find(k);
        if (hit == credits.end()) return 0;
        ++titleSamples;
        return hit->second << 8;
    }
    // Both bank versions contain open fonts and original outlines. Build the upload dictionary in memory
    // from the selected disc. Never serialize the lookup keys or copy them to a package.
    bool catalog(std::ifstream &in, std::vector<uint32_t> &words) {
        const auto lang = os::env("BIANCA_FONT_LANGUAGE");
        const bool zh = lang == "zh";
        const bool ar = lang == "ar";
        const bool es = lang == "es";
        const bool ko = lang == "ko";
        italianMenus = lang == "it";
        const bool latinDisc = italianMenus || es || lang == "en";
        const bool dsEnglish = os::env("BIANCA_TRANSLATION") == "ds-en";
        const bool translated = lang == "ja" && dsEnglish;
        tacticsEnglish = dsEnglish && (lang == "ja" || lang == "en");
        japanese = lang == "ja" && !translated;
        korean = ko;
        translatedMenus = translated;
        // Japanese command labels have five cells. The English disc
        // uses up to seven. Other discs keep their own menu metrics.
        commandSize = translated ? 1.125f : lang == "en" ? .96f : 0.f;
        if (!ar && !zh && !ko && lang != "ja" && !latinDisc) return false;
        std::ifstream disc(os::path(os::env("BIANCA_FONT_DISC")), std::ios::binary);
        const size_t bytes = ar ? 851872 : zh ? 714376 : ko ? 1025760 : (latinDisc ? 649216 : 647584);
        std::string msf(bytes, 0);
        if (!disc.seekg(ar ? 3594756096LL : zh ? 512720896 : 1291960320).read(msf.data(), bytes)) return false;
        auto word = [&](size_t i) {
            uint32_t v;
            std::memcpy(&v, msf.data() + i, 4);
            return v;
        };
        using Entry = typography::FontCatalog::Entry;
        typography::FontCatalog bank;
        if (!bank.read(in)) return false;
        const auto &lookup = bank.byId;
        const bool joined = ar && lookup.count((11u << 16) | 0xe440);
        const bool tabular = ar && lookup.count((9u << 16) | 0x824f);
        struct Glyph {
            Entry entry;
            unsigned group, advance;
        };
        std::unordered_map<std::string, Glyph> glyph;
        std::unordered_map<unsigned, std::string> aliases;
        const int size = zh ? 20 : 24;
        // Compact Korean syllables fill the active area of a menu cell.
        // They are packed as 16 by 20 samples, other symbols keep 24 by 24.
        constexpr size_t syllable = 16 * 20 / 2;
        size_t cursor = 0x330;
        for (unsigned group : {16u, 32u, 48u}) {
            auto n = word(group);
            if (n > 4096 || n > (bytes - cursor) / 8) return false;
            for (unsigned i = 0; i < n; i++, cursor += 8) {
                unsigned code = word(cursor) & 65535, off = word(cursor + 4);
                auto hangul = ko ? lookup.find(((group == 48 ? 21u : 20u) << 16) | code) : lookup.end();
                const size_t cell = hangul != lookup.end() && group == 48 && (hangul->second.flags & 2)
                                        ? syllable : size * size / 2;
                if (off > bytes - cell) return false;
                // The Arabic disc carries both the old Japanese archive and an
                // active replacement. Reuse unchanged Japanese cells only.
                const unsigned style = ar             ? (code >= 0xe400 ? (joined ? 11 : 8) : 0)
                                       : zh           ? 3
                                       : lang == "ja" || ko ? 0
                                       : group == 48  ? 2
                                                      : 1;
                // Spanish uses spare kana slots for accented letters and inverted marks.
                // The compact Japanese font has a closing double quote
                // but no apostrophe. Local English labels use that slot.
                const bool apostrophe = translated && code == 0x8168;
                auto it = lookup.find((style << 16) | (apostrophe ? 0x8166 : code));
                if (hangul != lookup.end()) it = hangul;
                if ((es || italianMenus) && group != 16) {
                    const unsigned base = es ? 14 : 17;
                    auto accent = lookup.find(((base + (group == 48)) << 16) | code);
                    if (accent != lookup.end()) it = accent;
                }
                if (tabular && (group == 48 || code == 0x1004)) {
                    auto number = lookup.find((9u << 16) | code);
                    if (number != lookup.end()) it = number;
                }
                if (it == lookup.end()) continue;
                auto raw = msf.substr(off, cell);
                // Some local aliases are intentionally blank (English menu
                // spacing shares a kana code). Never replace empty uploads.
                if (raw.find_first_not_of(char(0)) == std::string::npos) continue;
                if (group == 32 || !aliases.count(code)) {
                    aliases[code] = raw;
                    if (journey::playing && (style == 11 || ko))
                        journey::widths[code] = std::clamp(float((word(cursor) >> 16) & 255) + ko, 2.f, 24.f) / 24.f;
                }
                // The compact Arabic font reuses some Japanese cells. Prefer
                // the active cluster over that stale alias, but preserve a
                // basic Arabic positional form shared by multiple clusters.
                if (ar && code >= 0xe4c2) {
                    auto previous = glyph.find(raw);
                    if (previous != glyph.end() && (previous->second.entry.id & 65535) >= 0xe400) continue;
                }
                // Some unused kanji on the Spanish disc alias the same bitmap.
                if ((es || italianMenus) && code >= 256) {
                    auto previous = glyph.find(raw);
                    if (previous != glyph.end() && (previous->second.entry.id >> 16) >= 14) continue;
                }
                glyph[raw] = {it->second, group, (word(cursor) >> 16) & 255};
            }
        }
        if (glyph.empty() || glyph.size() > 4096) return false;
        std::vector<uint32_t> masks(glyph.size() * 4096);
        std::unordered_map<std::string, unsigned> keys;
        std::vector<Metric> pen;
        // Upload one bit per sample for the selected edition only.
        std::vector<uint32_t> variants;
        const typography::FontCatalog::Grid *activeGrid = nullptr;
        auto readMask = [&](unsigned mask, void *dst) {
            if (activeGrid) {
                bank.unpack(*activeGrid, static_cast<uint8_t *>(dst));
                return true;
            }
            return bank.hd(in, mask, dst);
        };
        auto loadVariant = [&](unsigned index, const Entry &e, auto &&load) {
            auto legacy = lookup.find(typography::alternate | e.mask);
            activeGrid = bank.grid(e.id);
            if (!activeGrid && legacy == lookup.end()) return true;
            if (dsOffsets.size() <= index) dsOffsets.resize(index + 1);
            if (dsSteps.size() <= index) dsSteps.resize(index + 1);
            dsSteps[index] = activeGrid ? activeGrid->advance : legacy->second.advance;
            dsOffsets[index] = unsigned(variants.size() + 1);
            typography::Mask grid{};
            if (!load(activeGrid ? e.mask : legacy->second.mask, grid.data())) return false;
            activeGrid = nullptr;
            for (unsigned i = 0; i < grid.size(); i += 32) {
                uint32_t pack = 0;
                for (unsigned j = 0; j < 32; ++j)
                    if (grid[i + j] >= 128) pack |= 1u << j;
                variants.push_back(pack);
            }
            return true;
        };
        for (const auto &[raw, g] : glyph) {
            const auto &e = g.entry;
            auto *dst = reinterpret_cast<unsigned char *>(masks.data() + 4096 * keys.size());
            const bool direct = (e.flags & 2) || (e.id >> 16) == 9 || (e.id >> 16) == 11 || (e.id >> 16) == 15;
            int x0 = 0, x1 = 128, y0 = 0, y1 = 128;
            if (!direct) {
                // Retain side bearings, alignment and baseline of the local cell.
                const bool small = g.group == 48 && !zh;
                // Arabic menus sample the full 24 columns with 20 active rows.
                const int w = small && !ar ? 16 : size, h = small ? 20 : size;
                x0 = w;
                y0 = h;
                x1 = y1 = 0;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++) {
                        unsigned v = static_cast<unsigned char>(raw[(y * size + x) / 2]);
                        if (((v >> ((x & 1) * 4)) & 15) < 4) continue;
                        x0 = std::min(x0, x);
                        x1 = std::max(x1, x + 1);
                        y0 = std::min(y0, y);
                        y1 = std::max(y1, y + 1);
                    }
                if (x1 <= x0 || y1 <= y0) continue;
                auto edge = [](int x, int dim) {
                    return std::clamp((128 * x - 64 + (dim - 1) / 2) / (dim - 1), 2, 126);
                };
                x0 = edge(x0, w);
                x1 = edge(x1, w);
                y0 = edge(y0, h);
                y1 = edge(y1, h);
            }
            auto placeMask = [&](unsigned mask, unsigned char *out) {
                if (direct) return readMask(mask, out);
                typography::Mask src;
                if (!readMask(mask, src.data())) return false;
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++) {
                        const int u = ((x - x0) * 128 + 64) / (x1 - x0), v = ((y - y0) * 128 + 64) / (y1 - y0);
                        out[128 * y + x] = src[128 * v + u];
                    }
                return true;
            };
            if (!placeMask(e.mask, dst) || !loadVariant(unsigned(keys.size()), e, placeMask)) return false;
            if (japanese) {
                const float step = std::clamp(float(g.advance + 1), 12.f, 24.f) * .92f;
                typography::FontMetrics metric{step};
                const unsigned dot = keys.size() < dsOffsets.size() ? dsOffsets[keys.size()] : 0;
                for (unsigned style = 0; style < 2; ++style) {
                    unsigned first = 128, last = 0;
                    for (unsigned i = 0; i < 128 * 128; ++i) {
                        const bool ink =
                            style && dot ? (variants[dot - 1 + i / 32] >> (i % 32)) & 1 : dst[i] >= 128;
                        if (!ink) continue;
                        first = std::min(first, i % 128);
                        last = std::max(last, i % 128 + 1);
                    }
                    metric.left[style] = first * (18.9f / 128);
                    metric.right[style] = last * (18.9f / 128);
                }
                japaneseMetrics.push_back(metric);
            }
            if (joined) {
                float width = 0;
                if ((e.id >> 16) == 11 && g.advance && g.advance <= 24) {
                    // Small menu cells span 23 units. Dialogue samples 21
                    // and advances an extra unit between letters.
                    width = (16.f / e.advance) * (g.group == 48 ? g.advance / 23.f : (g.advance + 1) / 21.f);
                }
                arabicWidths.push_back(width);
            }
            if (tabular) {
                const unsigned code = e.id & 65535;
                figures.push_back({(e.id >> 16) == 9 || code == 0x1008 ? code : 0u, e.advance});
            }
            if (latinDisc || tabular || translated) {
                // The patch uses a full-size alias for the apostrophe,
                // but advances it like narrow punctuation.
                const unsigned code = e.id & 65535;
                const float step = code == 0x8392 ? 8.f : float(g.advance + 1);
                const bool accent = (e.id >> 16) == 14 || (e.id >> 16) == 15;
                const bool italian = (e.id >> 16) == 17 || (e.id >> 16) == 18;
                auto metric = lookup.find(((italian ? 19u : accent ? 16u : 12u) << 16) | code);
                // The Latin battle font stores punctuation under kana IDs.
                // Use the matching ASCII advance and mask for compact runs.
                if (latinDisc && g.group == 48) {
                    constexpr unsigned aliases[]{0x8176, 0x8340, 0x8342, 0x8344, 0x8346, 0x8348, 0x8383, 0x8385, 0x8387};
                    constexpr char punctuation[] = "\"()*+,-./";
                    for (unsigned j = 0; j < std::size(aliases); ++j)
                        if (code == aliases[j]) metric = lookup.find((12u << 16) | punctuation[j]);
                }
                const bool letter = (code >= 0x8260 && code <= 0x8279) || (code >= 0x8281 && code <= 0x829a) ||
                                    (code >= 'A' && code <= 'Z') || (code >= 'a' && code <= 'z');
                // The English patch repurposes some kana cells for punctuation.
                // On a Japanese disc the same codes still belong to names.
                const bool nativeKana =
                    translated && ((code >= 0x829f && code <= 0x82f1) || (code >= 0x8340 && code <= 0x8396));
                const bool use = tabular ? (letter || code == 0x8146) : (g.group == 32 || g.group == 48);
                if (nativeKana)
                    latin.push_back({0, step, 0});
                else if (use && metric != lookup.end())
                    latin.push_back({metric->second.id, step, metric->second.advance});
                else
                    latin.push_back({});
            }
            if (latinDisc) {
                const unsigned code = e.id & 65535;
                const auto jp = lookup.find(code);
                const bool shared = (code >= 0x8340 && code <= 0x8396) ||
                                    (italianMenus && code >= 0x829f && code <= 0x82f1);
                const bool alias = g.group == 48 && shared && jp != lookup.end() && jp->second.mask != e.mask;
                kana.push_back(alias ? jp->second.id : ~0u);
            }
            if (zh) pen.push_back({e.advance, e.flags & 1});
            codes.push_back(e.id & 65535);
            if (g.group != 48 || !dialogueCells.contains(e.id & 65535))
                dialogueCells[e.id & 65535] = {unsigned(keys.size()), float(g.advance + 1)};
            keys.emplace(raw, unsigned(words.size() + keys.size() * 4096));
        }
        if (keys.empty()) return false;
        firstMask = unsigned(words.size());
        words.insert(words.end(), masks.begin(), masks.begin() + keys.size() * 4096);
        std::unordered_map<unsigned, unsigned> offsets;
        auto resolve = [&](unsigned &mask) {
            auto [it, fresh] = offsets.emplace(mask, unsigned(words.size()));
            if (fresh) {
                words.resize(words.size() + 4096);
                const auto &e = lookup.at(mask);
                if (!readMask(e.mask, words.data() + it->second) ||
                    !loadVariant((it->second - firstMask) / 4096, e, readMask))
                    return false;
            }
            mask = it->second;
            return true;
        };
        if (lang == "ja" || ko) {
            for (unsigned i = 0; i < std::size(stats); ++i) {
                auto hit = lookup.find((9u << 16) | statCode(i));
                if (hit == lookup.end()) break;
                stats[i] = {hit->second.id, hit->second.advance};
                if (!resolve(stats[i].mask)) return false;
            }
        }
        for (auto &letter : latin)
            if (letter.advance && !resolve(letter.mask)) return false;
        for (auto &mask : kana) {
            if (mask == ~0u)
                mask = 0;
            else if (!resolve(mask))
                return false;
        }
        for (unsigned i = 0; i < std::size(caps); ++i) {
            auto hit = lookup.find((10u << 16) | i);
            if (hit == lookup.end()) continue;
            auto offset = words.size();
            words.resize(offset + 4096);
            if (!in.seekg(12 + 16384ULL * hit->second.mask)
                     .read(reinterpret_cast<char *>(words.data() + offset), 16384))
                return false;
            caps[i] = unsigned(offset);
        }
        const unsigned pixelCount = (unsigned(words.size()) - firstMask) / 4096;
        const unsigned start = unsigned(words.size());
        words.insert(words.end(), variants.begin(), variants.end());
        for (auto &offset : dsOffsets)
            if (offset) offset = start + offset - 1;
        // A sprite may be shared by several script codes. Resolve every
        // alias before decoding a page, even if history capture is disabled.
        if (journey::playing) journey::glyphs.clear();
        for (const auto &[code, raw] : aliases) {
            const auto it = keys.find(raw);
            if (it == keys.end()) continue;
            const unsigned index = (it->second - firstMask) / 4096;
            const auto &g = glyph.at(raw);
            dialogueCells.try_emplace(code, Cell{index, float(g.advance + 1)});
            if (journey::playing) journey::glyphs[code] = index;
        }
        if (journey::playing) {
            journey::masks.resize(pixelCount);
            journey::alternates.clear();
            auto history = [&](journey::Mask &mask, unsigned offset) {
                auto src = reinterpret_cast<const unsigned char *>(words.data() + offset);
                for (int y = 0; y < 64; y++)
                    for (int x = 0; x < 64; x++) {
                        int i = y * 256 + x * 2;
                        mask[y * 64 + x] = (src[i] + src[i + 1] + src[i + 128] + src[i + 129] + 2) / 4;
                    }
            };
            for (unsigned k = 0; k < pixelCount; ++k) {
                history(journey::masks[k], firstMask + 4096 * k);
                if (k < dsOffsets.size() && dsOffsets[k]) {
                    auto &dst = journey::alternates[k];
                    for (unsigned j = 0; j < dst.size(); ++j) {
                        unsigned bit = (j / 64 * 2 + 1) * 128 + j % 64 * 2 + 1;
                        dst[j] = (words[dsOffsets[k] + bit / 32] >> (bit % 32) & 1) * 255;
                    }
                }
            }
        }
        ink.swap(keys);
        metrics.swap(pen);
        verbose = std::getenv("BIANCA_HD_STATS") != nullptr;
        std::fprintf(stderr, "[ui-hd] %s: %zu open-font masks, %zu proportional advances\n", lang.c_str(),
                     ink.size(), metrics.size());
        return true;
    }
    bool verbose = false;
    void install(std::vector<uint32_t> &words) {
        *this = GameFont{};
        const auto path = os::env("BIANCA_HD_UI");
        if (path.empty()) return;
        std::ifstream in(os::path(path), std::ios::binary);
        if (!in) {
            std::fprintf(stderr, "[ui-hd] cannot open font bank, using original UI\n");
            return;
        }
        auto read = [&](void *dst, size_t len) { return bool(in.read(reinterpret_cast<char *>(dst), len)); };
        char magic[4];
        uint32_t count;
        if (!read(magic, 4)) return;
        if (!std::memcmp(magic, "BFT1", 4) || !std::memcmp(magic, "BFT2", 4)) {
            if (!catalog(in, words)) std::fprintf(stderr, "[ui-hd] invalid font data; keeping original UI\n");
            return;
        }
        if ((std::memcmp(magic, "BHD1", 4) && std::memcmp(magic, "BHD2", 4)) || !read(&count, 4) || !count ||
            count > 4096)
            return;
        std::unordered_map<std::string, unsigned> map;
        std::vector<uint32_t> masks(count * 4096);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t n;
            if (!read(&n, 4) || (n != 200 && n != 288)) return;
            std::string k(n, 0);
            if (!read(k.data(), n) || !read(masks.data() + 4096 * i, 16384)) return;
            map.emplace(std::move(k), unsigned(words.size()) + 4096 * i);
        }
        if (map.size() != count) return;
        if (magic[3] == '2') {
            static_assert(sizeof(Metric) == 8);
            std::vector<Metric> m(count);
            if (!read(m.data(), count * sizeof(Metric))) return;
            for (const auto &a : m)
                if (!(a.advance >= 2.f && a.advance <= 18.f) || a.menu > 1) return;
            if (in.peek() != EOF) return;
            firstMask = unsigned(words.size());
            metrics.swap(m);
            std::fprintf(stderr, "[ui-hd] proportional text, %u advances\n", count);
        }
        if (in.peek() != EOF) return;
        firstMask = unsigned(words.size());
        words.insert(words.end(), masks.begin(), masks.end());
        ink.swap(map);
        titles(path, words);
        verbose = std::getenv("BIANCA_HD_STATS") != nullptr;
        fprintf(stderr, "[ui-hd] enabled %u outline masks and vector windows\n", count);
    }
};
} // namespace ps2::gs::gpu::skin
