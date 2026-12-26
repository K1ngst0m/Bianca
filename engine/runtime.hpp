#pragma once
#include "adapter.hpp"
#include "sound_capture.hpp"
#include "port.hpp"
#include "extensions.hpp"
#include <mutex>
#include <memory>
#include <stdexcept>

namespace bianca::runtime {
struct Port {
    std::unique_ptr<Session> session;
    Client *client{};
    Rewards bonus{};
    detail::SoundCapture sounds;
    detail::BattleLog battle;
    std::mutex draftLock;
    std::shared_ptr<const LogDraft> draft;
    std::optional<Pad> next;
    std::shared_ptr<const LogDraft> pendingDraft() {
        std::lock_guard lock(draftLock);
        return draft;
    }
    bool handedBack = false;
    bool driving() const { return client && client->controls; }
    bool takeBack() {
        const bool result = handedBack;
        handedBack = false;
        return result;
    }
    void check(const Client *c) const {
        if (c && (c->major != api_major || c->minor > api_minor ||
                  (session && (c->required & ~session->capabilities()))))
            throw std::invalid_argument("Incompatible core client");
    }
    void open(Open pair) {
        if (session)
            throw std::logic_error("Already bound to a game");
        session = std::make_unique<Session>(pair);
        check(client);
    }
    void reset() {
        sounds.reset();
        battle.reset();
        if (session)
            session->reset();
        next.reset();
    }
    void attach(Client *c) {
        check(c);
        if (c && client && c != client)
            throw std::logic_error("A client is already connected");
        if (c != client) {
            reset();
            handedBack = driving() && !c;
        }
        client = c;
    }
    void latch(uint64_t frame, Sample sample, std::span<const unsigned char> memory, bool replay,
               unsigned frontPage = 512) {
        if (!session)
            return;
        const auto &view = Adapter::observe(*session, frame, sample.pads[0].buttons, memory, frontPage);
        next.reset();
        if (!client)
            return;
        auto *receiver = client;
        bool writable = receiver->controls && !replay;
        Reply reply(view, writable);
        sample.combat = battle.sample(view);
        const auto source = view.stamp;
        receiver->step(*session, sample, reply);
        // A callback can detach and immediately attach the very same object.
        // Reset invalidates the stamp even when its pointer did not change.
        if (writable && client == receiver && session->view().stamp == source)
            next = reply.next();
    }
    std::optional<Pad> consume() {
        auto pad = next;
        next.reset();
        return pad;
    }
};
Port &port();
Sample latched();
Playback playback();
} // namespace bianca::runtime
