// Optional Linux QA clients. Only the separate session_driver submits input.
// Both record the actual latch and leave all card operations to the runtime.
#include "../engine/adapter.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <type_traits>

#include "../engine/port.hpp"
#include "session_semantics.hpp"
#if defined(BIANCA_LEGACY) || defined(BIANCA_SHADOW)
namespace ps2 {
extern unsigned char g_ram[];
uint64_t frame_count();
} // namespace ps2
extern "C" void __real__ZN3ps23iop4sio211set_buttonsEit(int, uint16_t);
static uint16_t latched;
extern "C" void __wrap__ZN3ps23iop4sio211set_buttonsEit(int pad, uint16_t mask) {
    __real__ZN3ps23iop4sio211set_buttonsEit(pad, mask);
    if (pad == 0)
        latched = mask;
}
#endif
namespace {
const char *option(const char *key) {
    if (auto *s = std::getenv(key))
        return s;
    throw std::invalid_argument(key);
}

struct Recorder {

    FILE *file = std::fopen(option("BIANCA_TRACE"), "wbx");
    Recorder() {
        if (!file)
            throw std::runtime_error("Cannot create new trace");
        write("BCT2", 4);
    }
    ~Recorder() {
        if (std::fclose(file))
            std::abort();
    }
    void write(const void *p, size_t n) {
        if (n && std::fwrite(p, 1, n, file) != n)
            throw std::runtime_error("Trace write failed");
    }
    template <class T> void put(T n) {
        static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>);
        write(&n, sizeof(n));
    }
    void text(std::string_view value) {
        put(uint16_t(value.size()));
        write(value.data(), value.size());
    }
    void record(const bianca::View &v) {
        auto frame = v.stamp.tick;
        put(frame);
        put(v.pad);
        put(v.scene);
        put(v.owner);
        put(v.field_mask);
        text(v.map);
        text(v.loading);
        put(uint8_t(v.player.valid));
        for (auto x : v.player.xyz)
            put(x);
        for (auto x : v.player.facing_xz)
            put(x);
        put(v.message.state);
        put(v.message.length);
        put(v.message.printed);
        text(v.message.text);
        put(uint8_t(v.stack.size()));
        for (auto x : v.stack)
            put(x);
        put(uint8_t(v.panels.size()));
        for (const auto &p : v.panels) {
            put(p.window);
            put(p.cursor);
            put(p.cols);
            put(p.x);
            put(p.y);
            put(uint8_t(p.dim));
            text(p.title);
            put(uint8_t(p.rows.size()));
            for (const auto &r : p.rows)
                text(r.text);
        }
        const auto *focus = v.focus();
        put(int16_t(focus ? int(focus->window) : -1));
        put(uint16_t(v.actors.size()));
        for (const auto &a : v.actors) {
            put(uint8_t(a.pose.valid));
            for (auto x : a.pose.xyz)
                put(x);
            for (auto x : a.pose.facing_xz)
                put(x);
            put(a.model);
            put(a.flags);
            put(a.slot);
        }
        for (auto id : v.items)
            put(id);
        put(uint16_t(v.bag.size()));
        for (const auto &item : v.bag) {
            put(item.id);
            put(item.count);
        }
        put(uint8_t(v.enemies.size()));
        for (const auto &e : v.enemies) {
            put(e.slot);
            put(e.group);
            put(e.hp);
            text(e.name);
        }
        if (std::fflush(file))
            throw std::runtime_error("Trace flush failed");
    }
};
} // namespace
#if defined(BIANCA_LEGACY) || defined(BIANCA_SHADOW)
#ifndef BIANCA_SHADOW
extern "C" void __real__ZN3ps22ee4live10frame_tickEv();
extern "C" void __wrap__ZN3ps22ee4live10frame_tickEv() {
    __real__ZN3ps22ee4live10frame_tickEv();
#else
extern "C" void bianca_shadow() {
#endif
    static Recorder recorder;
    static bianca::Session session{{option("BIANCA_DISC"), option("BIANCA_ELF")}};
    recorder.record(bianca::Adapter::observe(session, ps2::frame_count(), latched, {ps2::g_ram, 0x2000000}));
}
#else
namespace {
void soundTrace(const bianca::Playback &audio, uint64_t frame) {
    static std::FILE *out = []() -> std::FILE * {
        const auto *name = std::getenv("BIANCA_SOUND");
        if (!name || !*name)
            return nullptr;
        auto *file = std::fopen(name, "wx");
        if (!file)
            throw std::runtime_error("Cannot create sound trace");
        return file;
    }();
    if (!out)
        return;
    std::fprintf(out, "frame %llu %llu %d", (unsigned long long)frame, (unsigned long long)audio.tick,
                 int(audio.discontinuity));
    for (const auto &voice : audio.channels.first(2))
        std::fprintf(out, " %d %u %d", int(voice.phase), voice.pitch,
                     voice.ringFrame ? int(*voice.ringFrame) : -1);
    std::fputc('\n', out);
    constexpr const char *names[] = {"on", "off", "loop", "end"};
    for (auto cue : audio.cues)
        std::fprintf(out, "cue %llu %u %s\n", (unsigned long long)cue.tick, unsigned(cue.channel),
                     names[unsigned(cue.kind)]);
    if (std::ferror(out))
        throw std::runtime_error("Cannot write sound trace");
}
struct Probe final : bianca::Client {
    bianca::EventFlags prior;
    void progression(const bianca::Session &s, const bianca::Sample &sample) {
        static std::FILE *file = []() -> std::FILE * {
            const auto *name = std::getenv("BIANCA_PROGRESS");
            if (!name || !*name)
                return nullptr;
            auto *out = std::fopen(name, "wx");
            if (!out)
                throw std::runtime_error("Cannot create progress trace");
            return out;
        }();
        if (!file)
            return;
        using U = unsigned long long;
        auto stamp = s.view().stamp;
        const auto &c = sample.card;
        bianca::EventFlags now;
        const bool flags = s.flags(stamp, now);
        std::fprintf(file, "frame %llu %llu %d %d %llu %llu %llu %llu %llu %d\n", U(stamp.tick),
                     U(stamp.generation), int(c.present), int(c.dirty), U(c.reads), U(c.writes), U(c.erases),
                     U(c.commits), U(c.failures), int(flags));
        if (flags) {
            const auto fresh = prior.stamp.generation != now.stamp.generation;
            for (unsigned i = 0; i < now.bits.size(); ++i)
                if (now.bits[i] != (fresh ? 0 : prior.bits[i]))
                    std::fprintf(file, "flags %u %u\n", i * 8, unsigned(now.bits[i]));
        }
        prior = now;
        if (sample.combat.overflow)
            throw std::runtime_error("Incomplete combat sample");
        for (const auto &v : sample.combat.changes)
            std::fprintf(file, "hp %u %u %u %u\n", unsigned(v.side), v.record, v.previous, v.hp);
        if (auto t = sample.combat.victory)
            std::fprintf(file, "victory %u %u %u %u\n", t->base.experience, t->base.gold,
                         t->applied.experience, t->applied.gold);
        if (std::ferror(file))
            throw std::runtime_error("Cannot write progress trace");
    }
#ifdef BIANCA_DRIVER
    void drive(const bianca::View &v, bianca::Reply &reply) {
        using namespace bianca;
        // The independent baseline supplies buttons only. Never use its
        // selected window, row or even the kind of menu in the candidate.
        static auto *file = std::fopen(option("BIANCA_BUTTONS"), "rb");
        uint64_t tick;
        uint16_t current, next;
        if (!file || std::fread(&tick, sizeof tick, 1, file) != 1 ||
            std::fread(&current, sizeof current, 1, file) != 1 ||
            std::fread(&next, sizeof next, 1, file) != 1)
            throw std::runtime_error("Missing button record");
        if (tick != v.stamp.tick || current != v.pad)
            throw std::runtime_error("Unexpected tick or latched input");
        Request request{v.stamp, Intent::sample, Pad { next }};
        if (!current && next == 0x2000) {
            const auto *p =
                v.owner == Owner::command || v.owner == Owner::service ? v.focus() : v.battleCommand();
            if (p) {
                request = {v.stamp, Intent::accept, {}, p->window, p->cursor};
                std::fprintf(stderr, "[choice] %llu %u %d\n", (unsigned long long)tick, unsigned(p->window),
                             int(p->cursor));
            }
        }
        if (reply.submit(request) != Status::accepted)
            throw std::runtime_error("Rejected input");
    }
#endif
    Probe() {
#ifdef BIANCA_DRIVER
        controls = true;
#endif
        bianca::connect(this);
    }
    void step(const bianca::Session &session, const bianca::Sample &sample,
              [[maybe_unused]] bianca::Reply &reply) override {
        static Recorder recorder;
        if (!sample.count || sample.pads[0].buttons != session.view().pad)
            throw std::runtime_error("Latch mismatch");
        soundTrace(sample.playback, session.view().stamp.tick);
        progression(session, sample);
        static observation::Semantics semantics;
        semantics.sample(session);
        recorder.record(session.view());
#ifdef BIANCA_DRIVER
        drive(session.view(), reply);
#endif
    }
} probe;
} // namespace
#endif
