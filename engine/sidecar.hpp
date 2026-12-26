#pragma once
#include "extensions.hpp"
#include "party.hpp"
#include <filesystem>

namespace bianca::party {
// Only a trusted host selects the storage root, profile, hash and durable
// replacement primitive. The root is private to a single locked profile.
using Hash = std::string (*)(std::span<const uint8_t>);
using Write = bool (*)(const std::filesystem::path &, std::string_view);
struct Store {
    std::filesystem::path root;
    std::string profile;
    Hash sha256;
    Write atomicWrite;

    std::shared_ptr<const LogDraft> freeze(const Party &, unsigned slot) const;
    bool load(Party &, std::string_view disc, unsigned slot, std::span<const uint8_t> base) const;
};
} // namespace bianca::party
