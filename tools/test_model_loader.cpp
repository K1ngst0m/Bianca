// Exercise the same decoder as the GPU backend. No disc or graphics device required.
#include "../models/pack.hpp"
#include <chrono>
#include <iostream>

using namespace ps2::gs::model;
namespace fs = std::filesystem;

struct Scratch {
    fs::path root;
    Scratch() {
        auto id = std::chrono::steady_clock::now().time_since_epoch().count();
        root = fs::temp_directory_path() / ("bianca-loader-" + std::to_string(id));
        if (!fs::create_directory(root)) throw std::runtime_error("Cannot create test directory");
    }
    ~Scratch() { fs::remove_all(root); }
};

int main() {
    Scratch scratch;
    auto dir = scratch.root / "models";
    fs::create_directory(dir);
    auto file = dir / "sample.bmodel";
    // One synthetic triangle, one single-pixel material and the v1 rest rig.
    std::vector<Word> good{0x4d414942, 0x3130444f, 1, 1, 3, 1, 21};
    constexpr size_t vertex = 7 + 21 * 3, face = vertex + 3 * 16;
    good.resize(face);
    const auto one = std::bit_cast<Word>(1.f);
    for (size_t i = vertex; i < face; i += 16) good[i + 5] = good[i + 12] = one;
    good[vertex + 16] = good[vertex + 33] = one;
    good.insert(good.end(), {0, 1, 2, 0, 1, 1, 0xff00ffff});
    auto test = [&](const std::vector<Word> &words, bool valid, Word target = adultNormal) {
        {
            std::ofstream out(file, std::ios::binary);
            out.write(reinterpret_cast<const char *>(words.data()), words.size() * 4);
            if (!out) throw std::runtime_error("Cannot write fixture");
        }
        std::vector<Word> table{42};
        load(file, table, mesh, target);
        bool accepted = mesh.target == target && mesh.colors.size() == (target == adultNormal ? 0u : 3u) &&
                        mesh.points.size() == 3 && mesh.faces.size() == 1 &&
                        table.size() == 14 && table[1] == good.back() && table[2] == 1 && table[3] == 1 &&
                        table[4] == 1;
        bool rejected = !mesh.target && mesh.points.empty() && mesh.faces.empty() && table.size() == 1;
        if (table.front() != 42 || !(valid ? accepted : rejected)) throw std::runtime_error("Loader mismatch");
    };
    test(good, true);
    auto bad = [&](size_t offset, Word value) {
        auto copy = good;
        copy.at(offset) = value;
        test(copy, false);
    };
    bad(1, 0);                            // version
    bad(2, 2);                            // unknown target
    bad(3, 5);                            // material count
    bad(4, 65536);                        // vertex count
    bad(5, 0);                            // missing faces
    bad(6, 22);                           // rig
    bad(7, 0x7fc00000);                   // NaN pivot
    bad(vertex + 5, 0);                   // zero normal
    bad(vertex + 6, 0x7f800000);          // infinite U
    bad(vertex + 8, std::bit_cast<Word>(1.5f));
    bad(vertex + 8, std::bit_cast<Word>(21.f));
    bad(vertex + 12, 0);                  // no influence
    bad(face, 3);                         // index range
    bad(face + 1, 2);                     // repeated index
    bad(face + 3, 1);                     // missing material
    bad(face + 4, 4096);                  // texture limit
    bad(face + 5, 3);                     // non-power-of-two texture
    auto copy = good;
    copy.pop_back();
    test(copy, false);
    copy = good;
    copy.push_back(0);
    test(copy, false);
    test(good, true);
    // Painted targets have their own identity, vertex colors and version.
    copy = good;
    copy[1] = 0x3230444f;
    copy[2] = deboraYoung;
    copy.insert(copy.begin() + face, 3, 0xffffffff);
    test(copy, true, deboraYoung);
    test(copy, false, deboraAdult);
    test(copy, false);
    copy[2] = deboraAdult;
    test(copy, true, deboraAdult);
    copy[3] = 2;
    test(copy, false, deboraAdult);
    copy[3] = 1;
    copy.erase(copy.begin() + face);
    test(copy, false, deboraAdult);
    test(good, true);
    std::cout << "Model validation and atlas rollback passed\n";
}
