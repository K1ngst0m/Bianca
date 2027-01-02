// c++ -std=c++20 -I "$runtime/include" -I "$runtime/src" tools/test_motion.cpp -o test_motion
// The renderer uses the real GS triangle setup. No game data or GPU required.
#include "gs/gpu/setup.hpp"
#include "ps2/os.hpp"
#include "../pc/motion.hpp"
#include "../pc/presentation.hpp"
#include <cassert>
#include <deque>
#include <fstream>
#include <thread>

using namespace ps2::gs;
namespace m = ps2::gs::gpu::motion;
using U = std::uint32_t;

static Vertex point(U x, U y, U z = 100) {
    Vertex p{};
    p.x = x * 16;
    p.y = y * 16;
    p.z = z;
    p.q = 1;
    return p;
}

static void draw(U bp, U x) {
    U setup[40]{}, rec[28]{}, sample[28]{};
    setup[1] = bp;
    setup[2] = 8;
    setup[10] = 511u << 16;
    setup[11] = 447u << 16;
    rec[1] = 1;
    rec[3] = 511u | (447u << 16);
    Vertex clear[] = {point(0, 0, 1), point(512, 448, 1)};
    assert(m::sample(sample, rec, setup, clear, 0, 0, 2, false, false));
    assert(sample[2] == 2048 + 512 * (m::layers - 2) && sample[3] == rec[3] + sample[2]);
    Vertex p[] = {point(x, 0), point(x + 7, 0), point(x, 10)};
    rec[1] = 0;
    rec[2] = x;
    rec[3] = x + 7 + (10 << 16);
    assert(m::sample(sample, rec, setup, p, 0, 0, 2, false, false));
    assert(rec[2] == x && p[0].x == x * 16);
    if (x == 16) assert(std::bit_cast<float>(sample[4]) == 13.f);
}

static void dialogue(bool hd) {
    m::reset();
    U setup[40]{}, rec[28]{}, out[28]{};
    setup[0] = 2;
    setup[2] = 8;
    setup[10] = 511u << 16;
    setup[11] = 447u << 16;
    setup[12] = 0x3f6c;
    setup[14] = 20;
    setup[15] = 0x505;
    rec[1] = 1 | (hd ? 32784u << 16 : 0u);
    const auto letter = [&](U x, U y, U mask, bool name = false) {
        Vertex v[] = {point(x, y), point(x + 16, y + 23)};
        // The speaker tab is pinned above the scissor even while its
        // source row is scrolling off the top of the dialogue panel.
        rec[26] = name;
        if (name) y = 290;
        rec[2] = x | (y << 16);
        rec[3] = (x + 15) | ((y + 22) << 16);
        rec[4] = std::bit_cast<U>(float(x) - 3.5f);
        rec[5] = std::bit_cast<U>(float(y));
        rec[6] = std::bit_cast<U>(18.f);
        rec[7] = std::bit_cast<U>(27.f);
        rec[25] = hd ? mask : 0;
        assert(m::sample(out, rec, setup, v, 0, 0, 2, true, false));
    };

    draw(0, 10);
    letter(45, 321, 4096);
    letter(54, 321, 8192);
    // The first glyph has fallen outside a 64-entry search, but its
    // neighbour and the end of the growing third line are still in it.
    for (U i = 0; i < 63; ++i)
        letter(45 + 9 * (i % 32), 351 + 30 * (i / 32), 8192);
    draw(4096, 10);
    setup[1] = 4096;
    letter(45, 321, 4096);
    assert(out[4] == rec[4] && out[5] == rec[5]);
    letter(45 + 9 * 31, 381, 8192); // next copy of the same letter
    assert(out[4] == rec[4] && out[5] == rec[5]);
    letter(54, 315, 8192);
    assert(out[4] == rec[4] && std::bit_cast<float>(out[5]) == 318.f);
    if (hd) {
        letter(45, 315, 12288); // another letter at the old column
        assert(out[5] == rec[5]);
        setup[11] = (431u << 16) | 316u;
        letter(90, 321, 16384, true);
        letter(120, 351, 20480);
        draw(0, 10);
        setup[1] = 0;
        letter(90, 315, 16384, true);
        assert(out[5] == rec[5] && out[2] == rec[2] + 2048 && out[3] == rec[3] + 2048);
        letter(120, 345, 20480);
        assert(std::bit_cast<float>(out[5]) == 348.f);
    }
}

static void uploads() {
    // Fill, wrap and reuse a small ring with variable-sized image packets.
    // An earlier append in this batch must not force a new GPU submission.
    constexpr U capacity = 64;
    struct Range { U start, end; };
    std::deque<Range> live;
    U head = 0;
    for (U n = 0; n < 1000; ++n) {
        const U size = n % 13 + 1;
        if (head + size > capacity) {
            while (!live.empty() && live.front().start >= head)
                live.pop_front();
            head = 0;
        }
        while (!live.empty() && upload_cache::overlaps(head, size, live.front().start))
            live.pop_front();
        for (auto range : live)
            assert(range.end <= head || head + size <= range.start);
        live.push_back({head, head + size});
        if (n < 10) assert(live.size() == n + 1);
        head += size;
    }
}

static void presentationRate() {
    presentation::PresentCounter counter;
    // Same 60 clock ticks in each mode, different numbers of presents.
    for (int step : {2, 1}) {
        for (int field = 0; field < 60; ++field)
            if (field % step == 0) counter.record();
        assert(counter.sample(1.0) == 60.0 / step);
    }
    assert(counter.sample(1.0) == 0.0);
    std::thread worker([&] {
        for (int i = 0; i < 75; ++i) counter.record();
    });
    const double first = counter.sample(1.0);
    worker.join();
    assert(first + counter.sample(2.0) * 2.0 == 75.0);
}

static void deadlines() {
    using namespace std::chrono_literals;
    static_assert(presentation::nextTick(100, 149, 16, true) == 116);
    static_assert(presentation::nextTick(116, 151, 16, true) == 132);
    static_assert(presentation::nextTick(100, 149, 16, false) == 149);
    static_assert(presentation::nextTick(100, 199, 16, true) == 199);
    presentation::Schedule queue;
    assert(queue.budget() == 4000);
    queue.feedback(1200);
    assert(queue.budget() > 4000);
    for (int i = 0; i < 200; ++i) queue.feedback(9000);
    assert(queue.budget() == 16000);
    for (int i = 0; i < 2000; ++i) queue.feedback(-700);
    assert(queue.budget() == 4000);
    auto t = presentation::Clock::now();
    queue.post(11, t);
    queue.post(12, t + 17ms);
    queue.post(13, t + 33ms);
    assert(queue.take(11) == t);
    assert(queue.take(11) == presentation::Clock::time_point{});
    assert(queue.take(12) == t + 17ms);
    assert(queue.take(13) == t + 33ms);

    // A light and a heavy field must land on the same clock phase.
    // Drawing on the game thread must not add a whole queued interval.
    for (bool threaded : {false, true}) {
        const auto target = t + (threaded ? 19ms : 4ms);
        for (auto cost : {250us, 3500us}) {
            auto edge = queue.deadline(t + cost, std::chrono::duration<double>(cost).count(), .020, threaded);
            assert(edge >= target - 1us && edge <= target + 1us);
        }
    }
    // A late render can reclaim only the extra time it learned. The
    // threaded schedule still releases the slot before a fresh tick.
    presentation::Schedule worker;
    const auto edge = worker.deadline(t, 0., 1001. / 60000., true);
    assert(edge > t + 15683us && edge < t + 15684us);
    worker.feedback(2000);
    const auto extra = std::chrono::microseconds(worker.budget() - worker.baseUs);
    const auto next = worker.deadline(t + 14ms, .014, 1001. / 60000., true);
    assert(next >= edge + extra - 1us && next <= edge + extra + 1us);
    worker.post(1, {});
    assert(worker.deadline(t, 0., 1001. / 60000., true) == edge);
    // Unconsumed slots must not pace fast-forward, or inherit the
    // renderer's old allowance on the first tick after restoring a save.
    queue.post(14, t + 50ms);
    queue.feedback(1200);
    queue.post(18, queue.deadline(t, .080, .020, true));
    assert(queue.take(18) == presentation::Clock::time_point{});
    assert(queue.budget() == 4000);
    queue.deadline(t, .014, .020, true);
    queue.deadline(t, .050, .020, false);
    assert(queue.budget() == 4000);
    assert(queue.deadline(t, .014, .020, false) <= t);
    assert(queue.budget() == 12000);
    queue.deadline(t, .008, .020, false);
    assert(queue.budget() == 12000);
    queue.post(19, {});
    assert(queue.deadline(t, .008, .020, false) <= t);
    assert(queue.budget() == 8000);
}

static void restoredProjection() {
    presentation::RestoredView view;
    view.restore(.7f, .9f, true);
    view.draw(0);                         // Prepared before the new projection.
    assert(view.hold(4096));
    view.view(.525f, .9f);
    assert(view.hold(4096));
    view.draw(4096);                      // New back page, old front page.
    assert(view.hold(0));
    view.view(.525f, .9f);
    assert(!view.hold(4096));
    assert(!view.hold(0));

    view.restore(.525f, .9f, false);
    view.view(.525f, .9f);
    view.draw(0);
    assert(view.hold(0));
    view.view(.7f, .9f);
    view.draw(0);
    assert(!view.hold(0));
    view.restore(.525f, .9f, true);
    assert(!view.hold(0));                // Same aspect.
    view.restore(0, 0, true);
    assert(!view.hold(0));                // No active camera.
    view.restore(.755f, 1.001f, true);
    assert(view.hold(0));                 // Battle projection.
    for (int i = 0; i < 8; ++i) view.view(0, 0);
    assert(!view.hold(0));                // No permanent hold on a cut.
}

static void refreshRates() {
    assert(journey::rateIndex("") == 1 && journey::rateIndex("30") == 0);
    assert(journey::rateIndex("unlimited") == 7);
    journey::motion = journey::rateIndex("unlimited");
    assert(!m::requestedRate() && !m::frameLatency(0));
    journey::gamescopeHz = 90;
    assert(m::requestedRate() == 90 && m::frameLatency(0) == 4 && m::frameLatency(2) == 2);
    journey::motion = journey::rateIndex("120");
    assert(m::requestedRate() == 90 && journey::motion == journey::rateIndex("120"));
    journey::gamescopeHz = 45;
    assert(m::requestedRate() == 30 && !m::frameLatency(0));
    journey::gamescopeHz = 60;
    assert(m::requestedRate() == 60 && !m::frameLatency(0));
    journey::gamescopeHz = 90;
    journey::motion = 1;
    assert(m::requestedRate() == 60 && !m::frameLatency(0));
    journey::gamescopeHz = 0;
    m::Cadence cadence;
    for (U rate : {60, 90, 120, 144, 165, 240}) {
        assert(journey::frameRates[journey::rateIndex(std::to_string(rate))] == int(rate));
        U samples = 0;
        for (U pose = 0; pose < 30; ++pose) {
            auto b = cadence.next(rate);
            assert(b.split && b.split < b.count);
            U previous = 0;
            for (U i = 0; i < b.count; ++i) {
                // Every picture represents a new position. Sample spacing
                // must be uniform even across page and vblank boundaries.
                assert((b.time(i) <= .5f) == (i < b.split));
                assert(b.layer(i) < m::storage(rate));
                assert(std::abs((pose + b.time(i)) * rate - 30.f * ++samples) < .001);
                auto v = point(120, 10);
                m::between(v, point(0, 10), false, 1 - b.time(i));
                assert(v.x > previous);
                previous = v.x;
            }
        }
        assert(samples == rate);
    }
    m::layers = 8;
    journey::motion = journey::rateIndex("240");
    m::reset();
    draw(0, 10);
    draw(4096, 12);
    m::select(4096);
    assert(m::beginSlot == 0 && m::endSlot == 4 && m::displayLayer == 4);
    m::finish(4096, 1);
    m::select(4096);
    assert(m::beginSlot == 4 && m::endSlot == 8 && !m::displayLayer);
    m::finish(4096, 2);
    m::select(4096);
    assert(m::endSlot == 0); // no replay of a stale generation
    m::layers = 2;
    journey::motion = 1;
    m::reset();
}

static void repeatedFaces() {
    Vertex face[] = {point(32, 32), point(38, 32), point(32, 40)};
    Vertex left[] = {point(31, 32), point(37, 32), point(31, 40)};
    Vertex right[] = {point(33, 32), point(39, 32), point(33, 40)};
    for (bool reverse : {false, true}) {
        m::Pose pose;
        if (!reverse) pose.add(7, face, 3);
        for (int i = 0; i < 256; ++i) pose.add(7, right, 3);
        if (reverse) pose.add(7, face, 3);
        assert(pose.match(7, face, 3, nullptr)->x == face->x);
        pose.clear();
        // Search across the cell boundary, including the oldest candidate.
        pose.add(7, left, 3);
        for (int i = 0; i < 128; ++i) {
            auto copy = std::to_array(right);
            for (auto &p : copy) p.x += i + 32;
            pose.add(7, copy.data(), 3);
        }
        assert(pose.match(7, face, 3, nullptr)->x == left->x);
        pose.clear();
        pose.add(7, reverse ? right : left, 3);
        pose.add(7, reverse ? left : right, 3);
        assert(!pose.match(7, face, 3, nullptr));
        assert(pose.match(7, face, 3, right)->x == right->x);
        assert(!pose.match(7, face, 2, nullptr));
    }

    m::Corners cache;
    Vertex other = face[0];
    do {
        ++other.z;
    } while (m::bucket(m::position(0, other)) != m::bucket(m::position(0, face[0])));
    cache.resolve(face[0], left[0], true);
    cache.resolve(other, right[0], true);
    assert(cache.resolve(face[0], right[0], true).x == left[0].x);
    assert(cache.resolve(other, left[0], true).x == right[0].x);
    // Mixed perspective and affine materials still share one trajectory.
    auto textured = face[1], affine = face[1];
    textured.q = 2;
    auto old = cache.resolve(textured, left[1], true);
    auto seam = cache.resolve(affine, right[1], false);
    m::interpolateCorner(textured, old, true, .5f);
    m::interpolateCorner(affine, seam, false, .5f);
    assert(m::same(textured, affine) && affine.q == 1);
    cache.clear();
    assert(cache.resolve(face[0], right[0], true).x == right[0].x);
}

// Optional v63 trace replay. Supply the raw Shape arrays from poses 89 and 90.
static void foliageTrace(const char *odd, const char *even) {
    struct Recorded {
        U key, next;
        Vertex p[3];
    } face;
    static_assert(sizeof(face) == 128);
    std::ifstream last(odd, std::ios::binary), current(even, std::ios::binary);
    m::Pose pose;
    while (last.read(reinterpret_cast<char *>(&face), sizeof(face))) pose.add(face.key, face.p, 3);
    unsigned checked = 0;
    for (int i = 0; current.read(reinterpret_cast<char *>(&face), sizeof(face)); ++i) {
        if (i != 649 && i != 650 && i != 655 && i != 656) continue;
        const auto *match = pose.match(face.key, face.p, 3, nullptr);
        assert(match && std::equal(face.p, face.p + 3, match, m::same));
        ++checked;
    }
    assert(checked == 4);
}

int main(int argc, char **argv) {
    assert(argc == 1 || argc == 3);
    if (argc == 3) foliageTrace(argv[1], argv[2]);
    repeatedFaces();
    restoredProjection();
    refreshRates();
    uploads();
    presentationRate();
    deadlines();
    dialogue(false);
    dialogue(true);
    // A 1/4096-grid UV can straddle a half step on the old 512 grid.
    const float u = 451.f / 1024;
    assert(m::uv(u - 1e-7f) == m::uv(u + 1e-7f));
    assert(m::uv(u) != m::uv(u + 1.f / 4096));

    // A camera pan must not drag a stationary-on-screen party member.
    m::Pose pose;
    Vertex actor[] = {point(10, 12), point(14, 12), point(10, 18)};
    Vertex wall[] = {point(50, 12), point(54, 12), point(50, 18)};
    // The statue has more faces than the bounded UV search and never
    // moves. A half frame must reproduce even its first face exactly.
    {
        U material[40]{};
        m::Pose mesh;
        auto key = [&] { return m::identity(actor, 3, material, 7u << 16, false); };
        U first = key();
        mesh.add(first, actor, 3);
        for (U i = 1; i <= 1800; ++i) {
            actor[2].u = i;
            assert(key() != first);
            mesh.add(key(), wall, 3);
        }
        actor[2].u = 0;
        auto *same = mesh.match(key(), actor, 3, nullptr);
        assert(same && same[0].x == actor[0].x && same[2].y == actor[2].y);
    }
    pose.add(10, actor, 3);
    pose.add(20, wall, 3);
    assert(pose.match(10, actor, 3, wall)->x == actor[0].x);
    assert(pose.match(20, actor, 3, wall)->x == wall[0].x);
    assert(!pose.match(20, actor, 3, nullptr));
    // The nearer limb in depth wins even if the other projects closer.
    Vertex step[] = {point(11, 12), point(15, 12), point(11, 18)};
    pose.add(30, step, 3);
    for (auto &v : actor) v.z = 105;
    pose.add(30, actor, 3);
    for (auto &v : actor) v.z = 100;
    assert(pose.match(30, actor, 3, nullptr)->x == step[0].x);

    // A partial search can find another tree, even when the real one
    // was drawn first. None of the visible neighbours may pull it aside.
    pose.add(42, wall, 3);
    for (int i = 0; i < 96; ++i) pose.add(42, step, 3);
    assert(pose.match(42, actor, 3, wall)->x == wall[0].x);
    assert(pose.match(42, actor, 3, actor)->x == step[0].x);
    pose.add(42, wall, 3);
    assert(pose.match(42, actor, 3, wall)->x == wall[0].x);

    // A static surface swings by 40 pixels, well outside the local UV
    // search. Reconstruct its previous position even with no old triangle.
    float camera[80]{};
    camera[0] = camera[5] = camera[10] = camera[15] = 1;
    camera[16] = camera[21] = camera[27] = camera[32] = camera[37] = 1;
    camera[64] = 40;
    camera[69] = -40;
    camera[74] = 1;
    camera[30] = 100;
    m::Camera view;
    view.read(1, camera);
    m::Orbit orbit;
    assert(!orbit.advance(view));
    assert(!orbit.active);
    assert(orbit.advance(view) && !orbit.active); // still view, actors may move
    // With an unchanged view, a smooth zoom still needs a midpoint.
    auto zoom = orbit;
    auto closer = view;
    closer.fx *= 1.0625f;
    closer.fy *= 1.0625f;
    assert(zoom.advance(closer) && zoom.active);
    auto corner = point(170, 85);
    Vertex prior{};
    assert(zoom.project(corner, prior));
    assert(prior.x == 160 * 16 && prior.y == 80 * 16);
    m::between(corner, prior, true);
    assert(corner.x == 165 * 16 && corner.y == 82 * 16 + 8);
    assert(zoom.advance(view) && zoom.active);
    closer.fx = view.fx;
    assert(!zoom.advance(closer) && !zoom.active);
    closer.fx *= 2;
    closer.fy *= 2;
    assert(!zoom.advance(closer) && !zoom.active);

    camera[12] = 1;
    view.read(1, camera);
    assert(orbit.advance(view));
    assert(orbit.active);
    auto current = point(100, 80);
    Vertex old{};
    assert(orbit.project(current, old) && old.x == 60 * 16 && old.y == current.y);
    m::between(current, old, true);
    assert(current.x == 80 * 16);
    current.z = 10;
    assert(!orbit.project(current, old)); // unrelated depth pass
    camera[12] = 1024;
    view.read(1, camera);
    assert(!orbit.advance(view) && !orbit.active); // teleport, same camera ID
    camera[12] = 0;
    view.read(2, camera);
    assert(!orbit.advance(view));
    assert(!orbit.active); // scene cut
    camera[0] = -1;
    view.read(2, camera);
    assert(!orbit.advance(view));
    assert(!orbit.active); // abrupt turn
    camera[27] = 0;
    view.read(2, camera);
    assert(!view.id);

    // A loaded page can predate a widescreen projection change. Its UVs
    // still match, but averaging those screen positions shears the scene.
    m::reset();
    camera[0] = camera[27] = 1;
    m::pending.read(1, camera);
    draw(0, 10);
    camera[32] = .75f;
    m::pending.read(1, camera);
    draw(4096, 12);
    m::select(4096);
    assert(!m::secondary(4096));
    draw(0, 14);
    m::select(0);
    assert(m::secondary(0));

    m::reset();
    draw(0, 10);
    m::select(0);
    assert(!m::secondary(0));
    m::finish(0, 1);
    draw(4096, 16);
    m::select(4096);
    assert(m::secondary(4096) && !m::secondary(0));
    m::select(4096); // repaint
    assert(m::secondary(4096));
    m::finish(4096, 2);
    m::select(4096);
    assert(!m::secondary(4096));
    draw(0, 18);
    m::finish(0, 4); // sparse capture
    m::select(0);
    assert(!m::secondary(0));
    draw(4096, 66); // same material, different actor
    m::select(4096);
    assert(!m::secondary(4096));
    auto a = point(30, 30), b = point(0, 0);
    a.q = 2;
    a.s = 1;
    m::between(a, b, true);
    assert(a.x == 160 && a.y == 160 && a.s / a.q == .5f);
    // A clipped sliver may have nonzero area but cover no sample.
    m::reset();
    draw(0, 10);
    draw(4096, 11);
    U setup[40]{}, rec[28]{}, out[28]{};
    setup[1] = 4096;
    setup[2] = 8;
    setup[10] = (511u << 16) | 18u;
    setup[11] = 447u << 16;
    Vertex p[] = {point(11, 0), point(18, 0), point(11, 10)};
    assert(!m::sample(out, rec, setup, p, 0, 0, 1, false, false));
    m::reset();
    assert(!m::secondary(4096));
}
