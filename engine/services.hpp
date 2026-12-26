#pragma once
#include "program.hpp"

namespace bianca {
struct Service {
    enum Kind : unsigned {
        weapons,
        armor,
        items,
        general,
        inn,
        church,
        bank,
        churchAlt,
        arena,
        poker,
        slimeRace,
        monsterKeeper,
        coinCounter,
        casinoPrizes,
        partyDesk,
        prizeList,
        medalPrizes,
        board,
        companion
    };
    unsigned chapter, town;
    Kind kind;
    constexpr std::string_view name() const {
        constexpr std::string_view names[]{"weapons",      "armor",         "items",      "general",
                                           "inn",          "church",        "bank",       "church-alt",
                                           "arena",        "poker",         "slime-race", "monster-keeper",
                                           "coin-counter", "casino-prizes", "party-desk", "prize-list",
                                           "medal-prizes", "board",         "companion"};
        return kind <= companion ? names[kind] : "";
    }
    static std::optional<Service> request(std::span<const uint32_t> words) {
        if (words.size() < 3 || words[0] > 2 || words[1] > 127 || words[2] > companion)
            return {};
        return Service{words[0], words[1], Kind(words[2])};
    }
    static std::optional<Service> read(const Instruction &i) {
        return i.opcode == 37 ? request(i.operands) : std::nullopt;
    }
};

struct DialogueRequest {
    enum class Kind { message, choice, service, prefix };
    Kind kind;
    unsigned word{};
    std::optional<Service> service{};
};
struct QueuedDialogue {
    int32_t x{}, y{};
    bool optionA{}, optionB{}, busy{}, alternateChoice{}, restricted{};
    uint8_t reply{};
    // Logical requests. Dispatch of a page or prompt may precede rendering.
    static std::optional<std::vector<DialogueRequest>> parse(std::span<const uint32_t> queue) {
        if (queue.size() > 50)
            return {};
        std::vector<DialogueRequest> result;
        using K = DialogueRequest::Kind;
        for (size_t p = 0; p < queue.size();) {
            auto n = queue[p++];
            switch (n) {
            case 0xffffffff:
                if (p != queue.size())
                    return {};
                result.push_back({K::choice});
                break;
            case 0xfffffffe: {
                auto service = Service::request(queue.subspan(p));
                if (!service)
                    return {};
                result.push_back({K::service, 0, *service});
                p += 3;
                break;
            }
            case 0xfffffffd:
                if (p >= queue.size() || queue[p] > 255)
                    return {};
                result.push_back({K::prefix, queue[p++]});
                break;
            default:
                if (n > 0x7fffffff)
                    return {};
                result.push_back({K::message, n});
            }
        }
        return result;
    }
};
struct DialogueEvent {
    enum class Kind {
        page,
        choice,
        wait,
        close,
        service,
        position,
        firstOption,
        secondOption,
        alternateChoice,
        nameEntry,
        auxiliary,
        restricted,
        literal,
        itemNotice,
        lastItemName,
        firstLivingName,
        setWindow,
        clearWindow,
        guestName,
        guestMessage,
        prefix,
        number,
        memberName
    };
    Kind kind;
    unsigned index{}, value{};
    int x{}, y{};
    std::optional<Service> service{};
    static std::optional<DialogueEvent> read(const Instruction &i) {
        using K = Kind;
        auto &v = i.operands;
        switch (i.opcode) {
        case 33:
            return DialogueEvent{K::page, 0, v[0]};
        case 34:
            return DialogueEvent{K::choice};
        case 35:
            return DialogueEvent{K::wait};
        case 36:
            return DialogueEvent{K::close};
        case 37:
            if (auto s = Service::read(i))
                return DialogueEvent{K::service, 0, 0, 0, 0, s};
            return {};
        case 261: {
            int a = int16_t(v[0]), b = int16_t(v[1]);
            return DialogueEvent{K::position, 0, 0, a == -1 ? 16 : a,
                                 b == -1   ? 32
                                 : b == -2 ? 154
                                 : b == -3 ? 308
                                           : b};
        }
        case 262:
            return DialogueEvent{K::firstOption, 0, 1 - (v[0] & 1)};
        case 263:
            return DialogueEvent{K::secondOption, 0, v[0] & 1};
        case 265:
            return DialogueEvent{K::alternateChoice};
        case 314:
            return DialogueEvent{K::nameEntry, v[0]};
        case 336:
            return DialogueEvent{K::auxiliary, 0, v[0] & 1};
        case 337:
            return DialogueEvent{K::restricted, 0, v[0] & 1};
        case 338:
            return DialogueEvent{K::literal, v[0]};
        case 339:
            return DialogueEvent{K::lastItemName, v[0], v[1]};
        case 341:
            return DialogueEvent{K::itemNotice, v[0], v[1]};
        case 357:
            return DialogueEvent{K::firstLivingName, v[0]};
        case 343:
            return DialogueEvent{K::setWindow};
        case 344:
            return DialogueEvent{K::clearWindow};
        case 381:
            return DialogueEvent{K::guestName, v[1], v[0]};
        case 382:
            return DialogueEvent{K::guestMessage, v[0]};
        case 383:
            return DialogueEvent{K::prefix, 0, v[0]};
        case 385:
            return DialogueEvent{K::number, v[0]};
        case 410:
            return DialogueEvent{K::memberName, v[1], v[0] ? v[0] - 1 : 0};
        default:
            return {};
        }
    }
};

struct Merchants {
    // The verified executable contains the tables. No region's goods or
    // prices need to be copied into a feature.
    static constexpr unsigned address = 0x6b5310;
    static constexpr unsigned imageOffset = address - 0x480000 + 128;
    static constexpr unsigned length = 0x3b0;
    enum class Currency { gold, coins, medals };
    struct Offer {
        unsigned item, cost;
    };
    struct Shelf {
        Currency currency{};
        unsigned count{};
        std::array<Offer, 8> offers{};
        const Offer *find(unsigned item) const {
            for (unsigned j = 0; j < count && j < offers.size(); ++j)
                if (offers[j].item == item)
                    return &offers[j];
            return nullptr;
        }
    };
    struct Shop {
        unsigned town{}, chapters{}, kind{};
        Shelf shelf{};
    };
    struct Rate {
        std::array<char, 2> area;
        unsigned cost;
    };
    std::array<Rate, 27> inns{};
    std::array<Shop, 52> stores{};
    Shelf casino{}, medals{};
    bool available{};
    bool load(std::span<const uint8_t> data) {
        *this = {};
        if (data.size() != length || data[0xe0 + 52 * 11] != 255 || data[162] != 'X' || data[163] != 'X')
            return false;
        auto u16 = [&](size_t n) { return data[n] | (unsigned(data[n + 1]) << 8); };
        auto u32 = [&](size_t n) { return u16(n) | (u16(n + 2) << 16); };
        unsigned p = 0;
        for (auto &x : inns) {
            if (data[p] < 'a' || data[p] > 'z' || data[p + 1] < 'a' || data[p + 1] > 'z' || data[p + 2] ||
                data[p + 3] || !u16(p + 4) || u16(p + 4) > 32767)
                return false;
            x = {{char(data[p]), char(data[p + 1])}, u16(p + 4)};
            p += 6;
        }
        p = 0xe0;
        for (auto &x : stores) {
            x.town = data[p++];
            x.chapters = data[p++];
            x.kind = data[p++];
            if (x.town >= 128 || !x.chapters || x.chapters > 7 || x.kind > 3)
                return false;
            for (unsigned j = 0; j < 8; j++) {
                auto id = data[p++];
                if (id) {
                    if (x.shelf.count != j || j >= 7)
                        return false;
                    x.shelf.offers[x.shelf.count++] = {id, 0};
                }
            }
            if (!x.shelf.count)
                return false;
        }
        auto prizes = [&](Shelf &s, unsigned offset, Currency currency) {
            s.currency = currency;
            for (unsigned j = 0; j < 7; ++j) {
                auto id = u32(offset + j * 8);
                if (id == 0xffffffff)
                    return j != 0;
                auto cost = u32(offset + j * 8 + 4);
                if (!id || id > 259 || !cost || cost > 0x7fffffff)
                    return false;
                s.offers[s.count++] = {id, cost};
            }
            return false;
        };
        available = prizes(casino, 0x330, Currency::coins) && prizes(medals, 0x370, Currency::medals);
        return available;
    }
    bool loadImage(std::span<const uint8_t> image) {
        if (image.size() < imageOffset + length) {
            *this = {};
            return false;
        }
        return load(image.subspan(imageOffset, length));
    }
    // Only prize exchanges set costs here. For a gold shelf look up
    // the item's current buy price in Rules.
    const Shelf *stock(Service s) const {
        if (!available)
            return nullptr;
        if (s.kind == Service::casinoPrizes)
            return &casino;
        if (s.kind == Service::medalPrizes)
            return &medals;
        if (s.kind > Service::general || s.chapter > 2)
            return nullptr;
        for (auto &x : stores)
            if (x.kind == s.kind && x.town == s.town && (x.chapters & (1u << s.chapter)))
                return &x.shelf;
        return nullptr;
    }
    // Unlike the stocked goods, the room price depends on the live era
    // and map prefix, not the town or chapter encoded by the service.
    std::optional<unsigned> room(std::string_view map, Era era, unsigned living) const {
        if (!available || map.size() < 2 || unsigned(era) > 2 || living > 8)
            return {};
        for (unsigned j = era == Era::childhood ? 0 : 2; j < inns.size(); ++j) {
            auto &r = inns[j];
            if (r.area[0] == map[0] && r.area[1] == map[1])
                return r.cost * (j < 22 ? living : 1);
        }
        return {};
    }
};
} // namespace bianca
