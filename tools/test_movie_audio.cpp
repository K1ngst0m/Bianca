// c++ -std=c++20 -I.local/run/native/runtime/include tools/test_movie_audio.cpp
#include "../pc/movie_audio.hpp"
#include <cassert>
#include <vector>

using Bytes = std::vector<std::uint8_t>;
static Bytes image;
static unsigned failure = ~0u;
namespace ps2::disc {
std::optional<Entry> find(const std::string &name) {
    assert(name == "TITLE1.PSS");
    return Entry{0, unsigned(image.size()), false};
}
bool read(std::uint32_t sector, std::uint32_t count, void *out) {
    auto begin = sector * kSector, n = count * kSector;
    if (sector >= failure || begin + n > image.size()) return false;
    std::memcpy(out, image.data() + begin, n);
    return true;
}
}

int main() {
    constexpr unsigned half = 12288;
    // Five DMA halves and one extra block. Neither the packets nor the read
    // windows align with PCM blocks, and the second start code spans two reads.
    Bytes pcm(half * 5 + 1024);
    for (unsigned i = 0; i < pcm.size(); ++i)
        pcm[i] = (i * 37 + i / 512) & 255;
    Bytes stream(40);
    const std::uint32_t header[] = {0, 24, 1, 48000, 2, 512, 0, 0, 0, unsigned(pcm.size())};
    std::memcpy(stream.data(), header, sizeof header);
    std::memcpy(stream.data(), "SShd", 4);
    std::memcpy(stream.data()+32, "SSbd", 4);
    stream.insert(stream.end(), pcm.begin(), pcm.end());
    image.resize(65534 - (4041 + 23), 0xab);
    for (size_t i = 0; i < stream.size();) {
        const unsigned n = std::min<size_t>(4041, stream.size() - i);
        image.insert(image.end(), {0, 0, 1, 0xbd, std::uint8_t((n+17)>>8), std::uint8_t(n+17), 0x83, 0x80, 10});
        image.resize(image.size()+10);
        image.insert(image.end(), {0xff, 0xa0, 0, 0});
        image.insert(image.end(), stream.begin()+i, stream.begin()+i+n);
        i += n;
    }
    image.resize((image.size()+2047)/2048*2048);
    music::MovieAudio movie;
    auto bind = [&] { movie.dma(0, half, 0, pcm.data(), pcm.size()); };
    pcm[half+2] ^= 1;
    bind();
    assert(!movie.playing());
    pcm[half+2] ^= 1;
    bind();
    assert(movie.playing());
    std::int16_t l = 1, r = 2;
    movie.align(32);
    for (int i = 0; i < 32; ++i) movie.sample(l, r);
    assert(l == 1 && r == 2);
    for (unsigned i = 0; i < pcm.size(); i += 4) {
        if (i && i % half == 0) movie.dma(i % (2*half), half, 512, nullptr, 0);
        l = r = 0;
        movie.sample(l, r);
        auto expected = pcm.data() + i/1024*1024 + i%1024/2;
        assert(!std::memcmp(&l, expected, 2) && !std::memcmp(&r, expected+512, 2));
    }
    movie.sample(l, r);
    assert(!l && !r);
    movie.reset();
    bind();
    movie.dma(123, half, 512, nullptr, 0);
    assert(!movie.playing());
    failure = 32;
    bind();
    assert(!movie.playing());
    l = 17; r = 28;
    movie.sample(l, r);
    assert(l == 17 && r == 28);
}
