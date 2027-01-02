#pragma once
#include "memory.hpp"
#include <string>
#include <vector>

namespace bianca::detail::translation {
// FNV-1a identifies the exact local bytes expected at a message ID or
// display cell. Never apply a label for a different edition or modded row.
inline uint32_t fingerprint(std::string_view bytes) {
    uint32_t value = 2166136261u;
    for (unsigned char c : bytes) value = (value ^ c) * 16777619u;
    return value;
}

// Only replace validated fields. Restore the disc bytes before serialization.
struct Caption { unsigned address, key, capacity; };
inline constexpr Caption captions[]{
    {0x6d9bb0, 1010420, 32},
    {0x6d9bd0, 1010421, 24},
    {0x6d9bf0, 1010422, 24},
    {0x6d9c08, 1010423, 16},
    {0x6d9c18, 1010424, 16},
    {0x6d9c28, 1010425, 16},
    {0x6d9c38, 1010100, 16},
    {0x6d9c48, 1010102, 16},
    {0x6d9c58, 1010104, 16},
    {0x6d9c68, 1010101, 16},
    {0x6d9c78, 1010103, 16},
    {0x6d9c88, 1010105, 16},
    {0x6d9d18, 1010209, 8},
    {0x6d9f08, 1010011, 16},
    {0x6d9f18, 1010162, 16},
    {0x6d9f28, 1010012, 16},
    {0x6d9f38, 1010163, 16},
    {0x6d9f48, 1010532, 16},
    {0x6d9f68, 1010007, 8},
    {0x6d9ff8, 1010012, 8},
    {0x6da050, 1010200, 8},
    {0x6da058, 1010201, 8},
    {0x6da060, 1010202, 8},
    {0x6da068, 1010203, 8},
    {0x6da070, 1010204, 16},
    {0x6da080, 1010206, 16},
    {0x6da090, 1010208, 16},
    {0x6da0c0, 1010217, 16},
    {0x6da0d0, 1010218, 16},
    {0x6da0e0, 1010219, 16},
    {0x6da0f0, 1010226, 16},
    {0x6da100, 1010225, 16},
    {0x6da1d0, 1010222, 24},
    {0x6da360, 1010324, 24},
    {0x6da4d8, 1010006, 16},
    {0x6da500, 1010284, 8},
    {0x6da508, 1010286, 16},
    {0x6da710, 1010003, 16},
    {0x6da720, 1010350, 16},
    {0x6da730, 1010353, 16},
    {0x6da740, 1010352, 16},
    {0x6da750, 1010354, 16},
    {0x6da760, 1010355, 16},
    {0x6da7c0, 1010035, 8},
    {0x6da7d8, 1010043, 16},
    {0x6da7f0, 1010005, 16},
    {0x6daa38, 1010723, 8},
    {0x6daa40, 1010721, 8},
    {0x6daa48, 1010722, 8},
    {0x6dac28, 1010530, 16},
    {0x6dac38, 1010531, 16},
    {0x6dacc0, 1010165, 16},
    {0x6dad10, 1010170, 8},
    {0x6dad18, 1010171, 24},
    {0x6daee0, 1010276, 8},
    {0x6daee8, 1010277, 8},
    {0x6db2a0, 1010002, 16},
    {0x6db2b0, 1010004, 16},
    {0x6db2c0, 1010420, 24},
    {0x6db2e0, 1010421, 24},
    {0x6db300, 1010422, 24},
    {0x6db320, 1010423, 24},
    {0x6db340, 1010424, 24},
    {0x6db360, 1010425, 24},
    {0x6db378, 1010005, 16},
    {0x6db388, 1010006, 16},
    {0x6db398, 1010008, 16},
    {0x6db3a8, 1010007, 16},
    {0x6db3b8, 1010012, 16},
    {0x6db3c8, 1010013, 16},
    {0x6db3d8, 1010010, 16},
    {0x6db448, 1010001, 16},
    {0x6db458, 1010003, 16},
    {0x6db468, 1010002, 16},
    {0x6db478, 1010004, 8},
    {0x6db6e8, 1010170, 8},
    {0x6db6f0, 1010171, 16},
};

// Only display tables are eligible. Never change a party member, the bag,
// character creation defaults, item mechanics or the card image.
struct Labels {
    struct Change { unsigned address; std::string old, label; };
    std::vector<Change> changes;
    unsigned inventory{};
    void restore(unsigned char *ram) {
        for (auto &c : changes) {
            auto ptr = ram+c.address;
            if (std::memcmp(ptr,c.label.data(),c.label.size())==0)
                std::memcpy(ptr,c.old.data(),c.old.size());
        }
        changes.clear();
        inventory = 0;
    }
    template<class Lookup, class Action>
    void update(unsigned char *ram, bool jp, Lookup menu, std::span<const unsigned> monsters,
                std::span<const unsigned> skills, std::span<const unsigned> articles, Action action) {
        bianca::detail::Memory m{{ram,0x2000000}};
        auto items = m.word(0x7047d4);
        if (inventory && inventory == items) return;
        if (m.word(0x7047b4)!=0x7493c0 || m.word(0x7493c0)!=0x41525043 ||
            m.word(0x7047c4)!=0x74e1b0 || m.word(0x7047d0)!=0x7526c0 ||
            m.word(0x7526c0)!=0x52504d49 || m.word(0x7047d8)!=0x75c960 ||
            (items!=0x7526e0 && items!=0xc1000)) return;
        // An expanded stock is copied from the live base table. Roll
        // both copies back before applying labels to the selected one.
        if (inventory == 0x7526e0 && items == 0xc1000) {
            for (auto &c : changes) {
                if (c.address < inventory || c.address >= inventory + 260*160) continue;
                auto ptr = ram + items + (c.address - inventory);
                if (std::memcmp(ptr,c.label.data(),c.label.size()) == 0)
                    std::memcpy(ptr,c.old.data(),c.old.size());
            }
        }
        restore(ram);
        inventory = items;
        auto put = [&](unsigned p,unsigned size,std::string s,bool compact,bool space = false,bool record = false) {
            if (s.empty() || !ram[p] || !std::memchr(ram+p,0,size)) return;
            if (compact) {
                if (s.front()>='a' && s.front()<='z') s.front()-=32;
                if (space) s.insert(s.begin(),' ');
                std::string encoded;
                for (char c:s) {
                    if (c==' ') encoded+=jp ? (space && encoded.empty() ? "\x81\x40" : " ") : "\xaf";
                    else if (c=='\'') encoded+=jp ? "\x81\x68" : "\xa6";
                    else if (jp && c=='.') encoded+="\x81\x44";
                    else if (jp && c=='!') encoded+="\x81\x49";
                    else encoded+=c;
                }
                s.swap(encoded);
            }
            if (s.size() >= size || (record && s.size() + 2 > size)) return;
            auto *ptr = reinterpret_cast<char *>(ram+p);
            // Battle records end in a double NUL. A stale suffix is
            // interpreted as another message, delaying the next action.
            s.resize(record ? size : s.size() + 1, 0);
            if (std::memcmp(ptr,s.data(),s.size())==0) return;
            changes.push_back({p,std::string(ptr,s.size()),s});
            std::memcpy(ptr,s.data(),s.size());
        };
        for (unsigned i=0; i<std::size(monsters); ++i)
            if (monsters[i] && m.half(0x74e1b0+i*72)==i)
                put(0x74e1b2+i*72,22,menu(1002000+monsters[i]),true);
        for (unsigned i=1; i<std::size(skills); ++i)
            if (skills[i]) put(0x75c960+i*124,20,menu(1003000+skills[i]),true);
        for (unsigned i=1; i<std::size(articles); ++i) {
            if (!articles[i]) continue;
            auto s=menu(1000000+articles[i]);
            put(items+i*160,24,s,true);
            put(items+i*160+24,24,s,false);
        }
        // Every battle message owns a bounded record. Retain the page
        // separators and final double NUL without moving any other record.
        constexpr unsigned offsets = 0x762fc0, bank = 0x7633c0;
        if (m.half(offsets) == 0 && m.half(offsets + 2) == (jp ? 20 : 22)) {
            for (unsigned i = 0; i < 511; ++i) {
                unsigned begin = m.half(offsets + 2*i), end = m.half(offsets + 2*i + 2);
                if (begin >= end || end > 0x9c00) continue;
                auto first = ram + bank + begin, last = ram + bank + end;
                if (jp) {
                    using namespace std::string_view_literals;
                    struct BattleText { unsigned index, hash; std::string_view body; };
                    static constexpr BattleText additional[]{
#include "english_battle.inc"
                    };
                    auto it = std::lower_bound(std::begin(additional), std::end(additional), i,
                        [](auto entry, unsigned id) { return entry.index < id; });
                    if (it != std::end(additional) && it->index == i &&
                        fingerprint({reinterpret_cast<const char *>(first), end - begin}) == it->hash) {
                        put(bank + begin, end - begin, std::string(it->body), true, false, true);
                        continue;
                    }
                }
                auto stop = std::find(first, last, 0);
                if (stop == last || std::any_of(stop, last, [](auto c) { return c != 0; })) continue;
                put(bank + begin, end - begin, action(i), true, false, true);
            }
        }
        // Preserve the type and count of the native numeric substitutions.
        if (jp) {
            // Compact JP menus outside the DS directory. The expanded
            // item table must use the same display names as the base table.
            struct LocalText { unsigned address, capacity, hash; const char *caption; };
            static constexpr LocalText additional[]{
#include "english_labels.inc"
            };
            for (auto [address, capacity, hash, caption] : additional) {
                if (address >= 0x7526e0 && address < 0x7526e0 + 260*160)
                    address = items + (address - 0x7526e0);
                auto cell = m.string(address,capacity,true);
                if (cell.empty() || fingerprint(cell) != hash) continue;
                put(address,capacity,caption,true);
            }
            // Native F1 audio rows use the Japanese slider columns. Retain
            // the original numbers and the cursor's leading padding.
            auto effects = m.string(0x6d9e20, 32, true);
            auto channels = m.string(0x6d9e40, 32, true);
            if (effects.size() == 27 && effects.starts_with("\x81\x40") &&
                effects.substr(12) == " \x82\x50 \x82\x51 \x82\x52 \x82\x53 \x82\x54")
                put(0x6d9e20, 32, "\x81\x40SFX\x81\x40\x81\x40" + std::string(effects.substr(12)), false);
            if (channels.size() == 25 && channels.starts_with("\x81\x40     "))
                put(0x6d9e40, 32, "\x81\x40     Stereo    Mono", false);
            if (m.string(0x6da770,16,true).size() == 10)
                put(0x6da770,16,"Setup",true,true);
            // The victory announcement is assembled outside the battle
            // table. Keep the three subjects and their shared suffix in
            // sync. Only the native formatter supplies the monster name.
            auto subject = [&](unsigned start, unsigned size, unsigned length) {
                auto value = m.string(start,size,true);
                return value.size() == length && value.starts_with("%s");
            };
            if (m.string(0x6dba08,16,true).size() == 14 && subject(0x6dba18,16,8) &&
                subject(0x6dba28,8,4) && subject(0x6dba30,24,16)) {
                put(0x6dba08,16,"The enemy are",false);
                put(0x6dba18,16,"%s and co. are",false);
                put(0x6dba28,8,"%s is",false);
                put(0x6dba30,24,"%s defeated.",true);
            }
            put(0x6dbb18,24,"Each member earns",true);
            put(0x6dbb30,32,"%d XP!",false);
            put(0x6dbb50,32,"Found %d gold!",false);
        }
        for (auto [address,key,size]:captions) {
            auto cell=m.string(address,size,true);
            auto caption = menu(key);
            // The field command grid has only five full-width cells per column.
            if (key == 1010104) caption = "Stats";
            if (jp && key == 1010103) caption = "Look";
            if (jp && key == 1010105) caption = "Misc";
            // The native Plan window has six printable cells after the cursor.
            if (jp && key == 1010350) caption = "Heal";
            if (jp && key == 1010352) caption = "Lineup";
            if (jp && key == 1010353) caption = "Orders";
            if (key == 1010354) caption = jp ? "Tidy" : "Tidy Items";
            if (jp && key == 1010355) caption = "Sort";
            if (jp && key == 1010423) caption = "Focus on HP";
            if (jp && key == 1010284) caption = "Str";
            if (jp && key == 1010723) caption = "Kana";
            // Two five-cell columns share a cursor gutter in combat.
            if (key == 1010013) caption = "Skill";
            if (jp && key == 1010005) caption = "Hit";
            if (jp && key == 1010008) caption = "Guard";
            if (jp && key == 1010003) caption = "Plan";
            if (jp && key == 1010010) caption = "Swap";
            put(address,size,caption,true,cell.starts_with("\x81\x40") || cell.starts_with("\xaf"));
        }
    }
};

// A temporary return buffer, outside program and overlay memory. Never
// rewrite a directory or card. Retain the original address for observers.
template<class Render>
unsigned message(unsigned char *ram, unsigned row, Render render) {
    if (row > 0x2000000 - 12 ||
        (row < 0x480000 && (row < 0xe0020 || row > 0xf0000 - 12))) return row;
    bianca::detail::Memory m{{ram,0x2000000}};
    auto original = m.word(row+8);
    if (original < 0x480000 || original > 0x2000000 - 2048) return row;
    const unsigned pages = ram[row+4], id = m.word(row);
    if (!pages || pages > 13 || (pages > 1 && id < 1000000)) return row;
    unsigned size = 0;
    for (unsigned page = 0; page < pages; ++page) {
        auto text = m.string(original + size, 2048 - size, true);
        if (text.empty()) return row;
        size += unsigned(text.size()) + 1;
    }
    std::string_view source(reinterpret_cast<const char *>(ram+original), size-1);
    auto line = render(id, source, m.word(0x799df4), m.word(0x799db0) == 0x788030);
    if (line.empty() || line.size() > (pages == 1 ? 900u : 990u) ||
        line.front() == '\0' || line.back() == '\0' || line.find(std::string_view("\0\0",2)) != line.npos ||
        std::count(line.begin(),line.end(),'\0') != pages-1) return row;
    constexpr unsigned base = 0x80000, magic = 0x31545854, stride = 1024;
    auto at = base + (id % 128) * stride;
    if (m.word(at) != magic && std::any_of(ram+at,ram+at+stride,[](auto c){return c!=0;})) return row;
    unsigned header[]{magic,original,row,unsigned(line.size()),id,m.word(row+4),at+32,0};
    std::memcpy(ram+at,header,sizeof(header));
    std::memcpy(ram+at+32,line.c_str(),line.size()+1);
    ram[at+33+line.size()] = 0;
    return at+16;
}
} // namespace bianca::detail::translation
