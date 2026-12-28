#include "card_health.hpp"
#include "bindings.hpp"
#include "vector_programs.hpp"
#include "options.hpp"
#include <iterator>
#include <map>
#include <iostream>

// Private pipe to the source launcher. Keys and values come from the plan,
// never from executable shell text. The two shader variants follow the map.
static void plan(int argc, char **argv) {
    using namespace launch;
    Plan p;
    std::string_view kind = argv[2];
    auto mode = kind == "standard"   ? Display::standard
                : kind == "custom"   ? Display::custom
                : kind == "raw"      ? Display::raw
                : kind == "headless" ? Display::headless
                                     : throw std::invalid_argument("Invalid display mode");
    for (int i = 3; i < argc; ++i)
        if (!p.consume(argv[i], [&]() {
                if (++i >= argc)
                    throw std::invalid_argument("Missing argument");
                return argv[i];
            }))
            throw std::invalid_argument("Invalid session argument");
    std::map<std::string, std::string> environment;
    p.configure(
        mode, [&](auto key, auto value) { environment[key] = value; },
        [&](auto key) { environment[key] = ""; });
    std::string text{std::istreambuf_iterator<char>(std::cin), {}};
    if (text.find('\0') != text.npos)
        throw std::invalid_argument("Binary shader");
    auto on = mode == Display::standard || mode == Display::custom ? p.shader(text, true) : "";
    auto off = mode == Display::custom ? p.shader(text, false) : "";
    for (const auto &[k, v] : environment)
        std::cout << k << "=" << v << "\n";
    std::cout << '\0' << on << '\0' << off;
}

// Development builds use the same parser and exact-match hooks as both players.
int main(int argc, char **argv) try {
    if (argc == 3 && std::string_view(argv[1]) == "card-ok") return card_health::valid(argv[2]) ? 0 : 1;
    if (argc >= 3 && std::string_view(argv[1]) == "plan") {
        plan(argc, argv);
    } else if (argc == 5 && std::string_view(argv[1]) == "receipt") {
        std::cout << launch::receipt(argv[2], argv[3], argv[4]) << '\n';
    } else if (argc == 5 && std::string_view(argv[1]) == "prepared") {
        std::cout << launch::preparedHash(argv[2], argv[3], argv[4]);
    } else if (argc == 3 && std::string_view(argv[1]) == "resources") {
        for (const auto &file : launch::resources(argv[2]))
            std::cout << file << '\0';
    } else if (argc == 4 && std::string_view(argv[1]) == "vectors") {
        preparation::vectors::extract(preparation::readText(argv[2]), argv[3]);
    } else if (argc == 5 && std::string_view(argv[1]) == "entries") {
        preparation::writeText(argv[3], preparation::translationEntries(preparation::readText(argv[2]), argv[4]));
    } else if (argc == 5 && std::string_view(argv[1]) == "overlays") {
        preparation::textOverlays(argv[2], argv[3], argv[4]);
    } else if (argc == 6 && std::string_view(argv[1]) == "bind") {
        preparation::bindGame(argv[2], argv[3], argv[4], argv[5]);
    } else {
        throw std::invalid_argument(
            "Expected entries ELF OUT LANGUAGE, vectors ELF DIRECTORY, overlays LANGUAGE ISO DIRECTORY or "
            "bind FRESH_UNITS REWARDS_HEADER DISC_HASH ELF_HASH");
    }
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
