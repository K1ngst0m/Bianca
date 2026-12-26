#pragma once
// Included by the SPU adapter after the native routing and gain helpers.
// Keep capture, IRQs and native voice order independent of the player mix.
class PlayerMix {
    static_assert(kBatch == 32);
    using Bus = std::int32_t[kBatch][2];
    Bus prior, bed{};
    std::int16_t rawLeft[kBatch]{}, effects[kBatch * 2];
    bool timed;
    bool onset{}, effect{};

  public:
    PlayerMix() {
        auto &bgm = music::stream;
        auto &fx = music::effects;
        unsigned speed = music::speed.load();
        timed = g_sink && (speed > 1 || fx.busy());
        if (timed)
            fx.begin(speed);
        const auto *voices = g_cores[0].voices;
        const bool pair =
            g_sink && voices[0].ssa == 0x2808 && voices[1].ssa == 0xa808 &&
            (voices[0].key_on || voices[0].phase != kOff || voices[1].key_on || voices[1].phase != kOff);
        if (bgm.separate && (!pair || voices[0].key_on || voices[1].key_on))
            bgm.reset();
        if (pair && !bgm.separate && bgm.accelerated.load())
            bgm.begin();
    }
    bool isolated() const { return music::stream.separate; }
    std::int16_t *before(int c, int i, bool active, const Bus &sum, std::int16_t (&rings)[8][kBatch]) {
        onset = g_cores[c].voices[i].key_on;
        effect = timed && active && (c || i >= 2 || !isolated());
        if (effect)
            std::memcpy(prior, sum, sizeof prior);
        if (!c && !i && isolated())
            return rawLeft;
        return i == 1 ? rings[2] : i == 3 ? rings[3] : nullptr;
    }
    void after(int c, int i, const Routing &route, const Bus &sum, const std::int16_t *right) {
        auto &core = g_cores[c];
        if (effect)
            music::effects.voice(c * 24 + i, onset, prior, sum, master(core.mvol[0]), master(core.mvol[1]));
        if (c || i != 1 || !isolated())
            return;
        std::memcpy(bed, sum, sizeof bed);
        int level[4]{};
        for (int channel = 0; channel < 2; channel++)
            for (int j = 0; j < 2; j++)
                if (route.dry[channel] & (1u << j)) {
                    const auto &v = core.voices[j];
                    auto volume = channel ? v.volr : v.voll;
                    level[j * 2 + channel] = (std::int16_t(volume << 1) * master(core.mvol[channel])) >> 15;
                }
        music::stream.feed(rawLeft, right, kBatch, level);
    }
    void split(unsigned n, const Bus &sum, const std::int32_t (&mix)[2]) {
        if (!isolated())
            return;
        for (int ch = 0; ch < 2; ++ch) {
            const auto gain = master(g_cores[0].mvol[ch]);
            const int full = clamp16(sum[n][ch]) * gain >> 15;
            const int fx = clamp16(sum[n][ch] - bed[n][ch]) * gain >> 15;
            effects[n * 2 + ch] = clamp16(mix[ch] - full + fx);
        }
    }
    void finish(const std::int16_t *out) {
        if (timed) {
            const auto frames = music::effects.render(effects);
            g_sink(effects, frames);
        } else if (g_sink)
            g_sink(isolated() ? effects : out, kBatch);
    }
};
