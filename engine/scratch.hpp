#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace bianca::detail {
// Each invocation owns a stable snapshot. Guest callbacks may remove a
// handler or dispatch another interrupt before the outer loop resumes.
template <class T, std::size_t N = 8> struct Handlers {
    std::array<T, N> local;
    std::vector<T> overflow;
    std::span<const T> values;
    explicit Handlers(const std::vector<T> &source) {
        if (source.size() <= N) {
            std::copy(source.begin(), source.end(), local.begin());
            values = {local.data(), source.size()};
        } else {
            overflow = source;
            values = overflow;
        }
    }
    Handlers(const Handlers &) = delete;
    Handlers &operator=(const Handlers &) = delete;
};
} // namespace bianca::detail
