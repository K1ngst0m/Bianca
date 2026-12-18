#include "disc.hpp"
#include <iostream>
#include <string_view>

int main(int argc, char** argv)
try
{
    if (argc < 4 || std::string_view(argv[1]) != "--disc")
        throw std::runtime_error("usage: disc-probe --disc PATH --probe | --locate RESOURCE...");
    Disc disc(argv[2]);
    if (std::string_view(argv[3]) == "--locate" && argc > 4)
    {
        for (int i = 4; i < argc; ++i)
        {
            const std::string_view path(argv[i]);
            if (!path.starts_with("DATA/"))
                throw std::runtime_error("expected a DATA.DAT member");
            const auto entry = disc.find(argv[i]);
            std::cout << entry.offset << " " << entry.size << "\n";
        }
        return 0;
    }
    if (argc != 4 || std::string_view(argv[3]) != "--probe")
        throw std::runtime_error("invalid arguments");
    disc.probe();
    return 0;
}
catch (const std::exception& e)
{
    std::cerr << e.what() << '\n';
    return 1;
}
