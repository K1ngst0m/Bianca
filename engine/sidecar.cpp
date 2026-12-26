#include "sidecar.hpp"
#include <fstream>
#include <stdexcept>

namespace bianca::party {
namespace {
namespace fs = std::filesystem;
std::string read(const fs::path &p) {
    if (!fs::is_regular_file(fs::symlink_status(p)))
        return {};
    const auto size = fs::file_size(p);
    if (size > 16448)
        return {};
    std::ifstream f(p, std::ios::binary);
    std::string bytes(size, '\0');
    if (!f.read(bytes.data(), bytes.size()) || f.peek() != EOF)
        return {};
    return bytes;
}
Binding binding(const Store &s, std::string_view disc, unsigned slot, std::span<const uint8_t> base) {
    if (!s.sha256 || base.empty() || base.size() > 1024 * 1024 ||
        !fs::is_directory(fs::symlink_status(s.root)))
        throw std::invalid_argument("Invalid adventure log store");
    return {std::string(disc), s.profile, slot, s.sha256(base)};
}
std::string protect(const Store &s, std::string_view data) {
    auto check = s.sha256({reinterpret_cast<const uint8_t *>(data.data()), data.size()});
    if (check.size() != 64)
        throw std::invalid_argument("Invalid log digest");
    return check + std::string(data);
}
struct Frozen : LogDraft {
    Store store;
    Party state;
    Frozen(unsigned slot, const Store &s, const Party &p) : LogDraft(slot), store(s), state(p) {}
    bool prepare(std::string_view disc, std::span<const uint8_t> base) const override {
        try {
            auto key = binding(store, disc, slot, base);
            auto path = store.root / key.name();
            auto bytes = protect(store, state.save(key));
            // Same log from a retry is idempotent. Never replace another
            // extension state for that exact log or follow a stale link.
            if (fs::symlink_status(path).type() == fs::file_type::not_found) {
                auto tmp = path;
                tmp += ".tmp";
                auto kind = fs::symlink_status(tmp).type();
                if ((kind != fs::file_type::not_found && kind != fs::file_type::regular) ||
                    (kind == fs::file_type::regular && fs::hard_link_count(tmp) != 1) ||
                    !store.atomicWrite(path, bytes))
                    return false;
            }
            return read(path) == bytes;
        } catch (const std::exception &) {
            return false;
        }
    }
};
} // namespace
std::shared_ptr<const LogDraft> Store::freeze(const Party &p, unsigned slot) const {
    if (!sha256 || !atomicWrite)
        throw std::invalid_argument("Incomplete log storage");
    (void)Binding{std::string(64, '0'), profile, slot, std::string(64, '0')}.name();
    return std::make_shared<const Frozen>(slot, *this, p);
}
bool Store::load(Party &to, std::string_view disc, unsigned slot, std::span<const uint8_t> base) const {
    try {
        auto key = binding(*this, disc, slot, base);
        auto bytes = read(root / key.name());
        if (bytes.size() <= 64)
            return false;
        auto data = std::string_view(bytes).substr(64);
        return protect(*this, data) == bytes && to.restore(key, data);
    } catch (const std::exception &) {
        return false;
    }
}
} // namespace bianca::party
