#pragma once

// The supported discs have a stripped boot ELF. Its load segment still
// contains the game's VIF upload catalogue, including alternate VU1 banks.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace preparation::vectors {
using Image = std::array<char, 16384>;
struct Upload {
    std::size_t destination;
    std::string bytes;
};

inline void require(bool ok) {
    if (!ok)
        throw std::runtime_error("Invalid vector program catalogue in the boot file");
}
inline std::uint32_t word(std::string_view data, std::size_t at) {
    std::uint32_t value;
    require(at <= data.size() && sizeof value <= data.size() - at);
    std::memcpy(&value, data.data() + at, sizeof value);
    return value;
}

// A RET DMA chain contains a FLUSH followed by one or more MPG commands.
// Each MPG transfers 1..256 instruction pairs. Zero encodes 256.
inline Upload packet(std::string_view segment, std::size_t tag, bool startup) {
    const auto dma = word(segment, tag);
    require((dma >> 16) == 0x6000 && word(segment, tag + 4) == 0);
    const auto end = tag + 16 + (dma & 65535u) * 16;
    require(end <= segment.size());
    auto pos = tag + 8;
    if (startup) {
        // The dispatcher also initializes a single data vector.
        require(word(segment, pos) == 0x01000101 && word(segment, pos + 4) == 0x6c0103f4);
        pos += 24;
    }
    require(word(segment, pos) == 0x11000000);
    Upload result{};
    do {
        const auto cmd = word(segment, pos + 4);
        require(cmd >> 24 == 0x4a);
        const auto dest = (cmd & 65535u) * 8;
        if (result.bytes.empty())
            result.destination = dest;
        const auto count = (cmd >> 16) & 255u;
        const auto bytes = (count ? count : 256u) * 8;
        pos += 8;
        require(dest == result.destination + result.bytes.size() && dest + bytes <= std::tuple_size_v<Image> &&
                pos + bytes <= end);
        result.bytes.append(segment.substr(pos, bytes));
        pos += bytes;
    } while (pos + 8 < end && word(segment, pos) == 0);
    require(pos == end || pos + 8 == end);
    return result;
}

template<class Emit>
void collect(std::string_view elf, Emit emit) {
    const auto ph = word(elf, 28);
    require(word(elf, ph) == 1);
    const auto offset = word(elf, ph + 4), base = word(elf, ph + 8), size = word(elf, ph + 16);
    require(base == 0x480000 && offset <= elf.size() && size <= elf.size() - offset);
    const auto segment = elf.substr(offset, size);
    constexpr std::size_t catalogue = 0x6a9350 - 0x480000;
    constexpr std::size_t dispatcher = 0x6a5400 - 0x480000;
    const auto init = packet(segment, dispatcher, true);
    require(init.destination == 0);
    Image resident{};
    std::memcpy(resident.data(), init.bytes.data(), init.bytes.size());
    std::array<std::vector<Upload>, 17> banks;
    for (unsigned i = 0; i < 23; ++i) {
        const auto pos = catalogue + i * 12;
        const auto address = word(segment, pos), entry = word(segment, pos + 4), bank = word(segment, pos + 8);
        const auto slot = bank & 65535u;
        require(address >= base && (address & 15u) == 0 && (entry & 65535u) == i &&
                slot < banks.size() && (bank >> 16) <= 1);
        auto program = packet(segment, address - base, false);
        require(program.destination == (entry >> 16) * 8);
        banks[slot].push_back(std::move(program));
    }
    auto end = init.bytes.size();
    for (const auto &bank : banks) {
        require(!bank.empty() && bank.front().destination >= end);
        const auto &first = bank.front();
        std::memcpy(resident.data() + first.destination, first.bytes.data(), first.bytes.size());
        for (const auto &variant : bank) {
            require(variant.destination == first.destination);
            end = std::max(end, variant.destination + variant.bytes.size());
        }
    }
    emit(0, resident);
    for (const auto &bank : banks) {
        for (const auto &program : bank) {
            Image image = resident;
            const auto at = program.destination;
            std::memcpy(image.data() + at, program.bytes.data(), program.bytes.size());
            emit(at, image);
            // Include the entry after a branch or end and its delay slot.
            // An I-bit pair holds an immediate, not a lower instruction.
            for (std::size_t i = 0; i + 16 < program.bytes.size(); i += 8) {
                const auto hi = word(program.bytes, i + 4), op = word(program.bytes, i) >> 25;
                const bool jump = !(hi & 0x80000000u) && (op == 0x20 || op == 0x21 || op == 0x24 || op == 0x25);
                if ((jump || (hi & 0x40000000u)) && (word(program.bytes, i + 16) || word(program.bytes, i + 20)))
                    emit(at + i + 16, image);
            }
        }
    }
}

// vurecomp accepts an image per entry, computes the real key from reachable
// code, deduplicates copies and discovers indirect targets. Only used at setup.
inline void extract(std::string_view elf, const std::filesystem::path &dir) {
    require(std::filesystem::create_directory(dir));
    unsigned sequence = 0;
    collect(elf, [&](std::size_t entry, const Image &image) {
        char name[32];
        std::snprintf(name, sizeof name, "%016X_%04X.bin", ++sequence, unsigned(entry));
        const auto path = dir / name;
        std::ofstream output;
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output.open(path, std::ios::binary);
        output.write(image.data(), image.size());
        output.close();
        // The generator uses mtime for ordering recorded input. Keep identical
        // builds independent of filesystem precision or enumeration order.
        std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::from_sys(
            std::chrono::sys_seconds{std::chrono::seconds{946684800 + sequence}}));
    });
}
} // namespace preparation::vectors
