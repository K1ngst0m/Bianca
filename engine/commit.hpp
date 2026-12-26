#pragma once
#include "logs.hpp"
#include "runtime.hpp"

namespace bianca::native {
// Capture the draft under the writer lock. Skip formatting and writes to
// other slots. Never replace the primary card before publishing its sidecar.
struct Pending {
    std::shared_ptr<const LogDraft> snapshot = runtime::port().pendingDraft();
    bool prepare(const Blob &before, const Blob &after) const {
        Blob old, next;
        if (!extract(after, snapshot->slot, next) || (extract(before, snapshot->slot, old) && old == next))
            return true;
        return runtime::port().session && snapshot->prepare(runtime::port().session->disc(), next);
    }
};
} // namespace bianca::native
