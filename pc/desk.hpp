#pragma once
#include <atomic>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

// The parent holds the library lock and owns every path. The child can
// select only an entry in this launch's immutable list, never submit a path.
namespace desk {
enum Kind { erase, backup, send, restore, receive, profile, model, resource, access, large, dark, steady, back };
struct Item { unsigned kind, code; std::string name, detail; };
struct Catalog {
    std::vector<Item> pages[10];
    bool enabled = false;
    Catalog() {
        const char *s = std::getenv("BIANCA_DESK");
        if (!s || !*s) return;
        enabled = true;
        for (unsigned i=erase; i<=access; ++i)
            pages[0].push_back({i, i==backup || i==send ? 90+i : 0, {}, {}});
        std::istringstream input(s);
        unsigned kind, code;
        std::string info;
        while (input >> kind >> code && std::getline(input, info)) {
            if (kind < restore || kind > steady || code < 100 || code > 240 || info.empty()) continue;
            auto sep=info.find('|');
            if (sep!=std::string::npos)
                pages[kind>=large?unsigned(access):kind].push_back({kind,code,info.substr(1,sep-1),info.substr(sep+1)});
        }
        for (auto &page : pages) page.push_back({back,0,{},{}});
    }
};
inline const Catalog &catalog() { static const Catalog c; return c; }
inline std::atomic<unsigned> result{};
inline bool option(unsigned n) {
    static unsigned mask=[] { auto s=std::getenv("BIANCA_READING"); return s?std::atoi(s):0; }();
    return (mask & (1u<<n))!=0;
}
}
