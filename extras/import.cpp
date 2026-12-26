// Small developer entry point to the same importer as the portable players.
#include "install.hpp"

int main(int argc, char **argv) try {
    if (argc < 3)
        throw std::invalid_argument("Expected work directory and cartridge.");
    using namespace extras;
    const File work = argv[1];
    File art;
    bool offline = false;
    for (int i = 3; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--offline")
            offline = true;
        else if (art.empty() && arg == "--art" && i + 1 < argc)
            art = argv[++i];
        else if (art.empty() && arg.starts_with("--art=") && arg.size() > 6)
            art = arg.substr(6);
        else
            throw std::invalid_argument("Use import-ds FILE [--art=DIR] [--offline].");
    }
    Install(work, work / "cache", work / "hd-ui").run(argv[2], art, offline);
    return 0;
} catch (const std::exception &e) {
    std::cerr << "Cannot import DS content: " << e.what() << '\n';
    return 2;
}
