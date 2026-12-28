// c++ -std=c++20 tools/test_setup_transaction.cpp -o test_setup_transaction
#include "../linux/setup_transaction.hpp"
#include <cassert>
#include <chrono>
#include <fstream>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

int main() {
    namespace fs = std::filesystem;
    auto game = fs::temp_directory_path() /
        ("setup-check-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(game));
    fs::create_directory(game / "en");
    const char *old[] = {"play", "en/play", "ready-51", "en/ready-51", "language", "primary", "disc.iso"};
    const char *added[] = {"ready-52", "en/ready-52", "library-52"};
    for (auto file : old) std::ofstream(game / file) << 'A';
    auto verify = [&] {
        SetupTransaction::recover(game);
        for (auto file : old) assert(std::ifstream(game / file).get() == 'A');
        for (auto file : added) assert(!fs::exists(game / file));
    };
    auto upgrade = [&](int stop) {
        SetupTransaction update(game);
        for (auto name : {old[0], old[2], added[0], old[1], old[3], added[1], old[4], added[2]}) {
            auto file = game / name;
            update.protect(file);
            if (!--stop) std::_Exit(17);
            std::ofstream(file) << 'B';
            if (!--stop) std::_Exit(17);
        }
        if (stop > 0) update.protect(game / "../saves/card.ps2");
        update.commit();
    };
    try { upgrade(17); assert(false); } catch (const std::runtime_error &) {}
    verify();
#ifndef _WIN32
    for (int stop = 1; stop <= 16; ++stop) {
        auto pid = fork();
        assert(pid >= 0);
        if (!pid) { upgrade(stop); std::_Exit(1); }
        int status;
        assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 17);
        verify();
    }
#endif
    upgrade(0);
    SetupTransaction::recover(game);
    for (auto file : added) assert(std::ifstream(game / file).get() == 'B');
    assert(std::ifstream(game / "play").get() == 'B');
    assert(std::ifstream(game / "disc.iso").get() == 'A');
    auto other = game / ".setup-undo.done";
    assert(fs::create_directory(other));
    std::ofstream(other / "personal") << 'C';
    try { SetupTransaction::recover(game); assert(false); } catch (const std::runtime_error &) {}
    assert(std::ifstream(other / "personal").get() == 'C');
    fs::remove_all(game);
}
