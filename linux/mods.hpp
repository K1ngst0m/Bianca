// Verified discs only. Resolve EB2 entries by name; never modify the retained ISO.
#include <map>
#ifndef _WIN32
#include <sys/ioctl.h>
#include <linux/fs.h>
#endif

auto resourceIndex(const Path &disc, const Edition &ed) {
    const uint64_t offset = (ed.lang == "zh" ? 105704ULL : ed.lang == "ar" ? 1244688ULL : 629992ULL) * 2048;
    ifstream in(disc, ios::binary);
    auto word = [](const char *src) {
        uint32_t n;
        memcpy(&n, src, 4);
        return n;
    };
    char buf[2048];
    if (!in.seekg(offset).read(buf, sizeof(buf)) || memcmp(buf, "EB2ChainDH", 10) || word(buf + 16) != 3499)
        throw runtime_error("Unexpected resource archive");
    map<string, pair<uint64_t, uint64_t>> files;
    for (int i = 0; i < 3499; i++) {
        if (!in.read(buf, 64))
            throw runtime_error("Invalid EB2 index");
        files.emplace(string(buf, strnlen(buf, 48)), make_pair(offset + word(buf + 48), word(buf + 52)));
    }
    return files;
}

string modImage(Path &disc, const Edition &ed, const Path &base, const Path &cache, bool translation = false) {
    auto files = resourceIndex(disc, ed);
    if (fs::is_symlink(base) || fs::is_symlink(base / "DATA") || !fs::is_directory(base / "DATA"))
        throw runtime_error("Expected a mods/DATA directory.");
    map<string, string> items;
    for (auto &p : fs::recursive_directory_iterator(base / "DATA")) {
        if (p.is_symlink())
            throw runtime_error("Mod entries cannot be links.");
        if (p.is_directory())
            continue;
        auto name = p.path().lexically_relative(base).generic_string();
        if (!p.is_regular_file() || !files.contains(name) || files.at(name).second != p.file_size())
            throw runtime_error("Unknown resource or wrong size: " + name);
        if (translation && !(name.starts_with("DATA/MAP/") || name.starts_with("DATA/FIELD/") ||
                             name == "DATA/FONT/dq5.msf" || name == "DATA/FONT/system.msd" ||
                             name == "DATA/BTL/btldata.dat" || name == "DATA/EVENTFLAG/flaglist.tbl"))
            throw runtime_error("Unsupported language resource: " + name);
        items[name] = hashFile(p.path());
    }
    if (items.empty())
        throw runtime_error("No Mod files under mods/DATA.");
    string manifest = ed.hash;
    for (auto &[name, sum] : items)
        manifest += "\n" + name + " " + sum;
    if (fs::is_symlink(cache) || fs::is_symlink(cache / "manifest"))
        throw runtime_error("Unexpected linked image cache");
    fs::create_directories(cache);
    writeText(cache / "manifest", manifest);
    auto id = hashFile(cache / "manifest");
    Path image = cache / (id + ".iso"), tmp = cache / "stage", digest = cache / (id + ".sha256");
    if (fs::is_symlink(image) || fs::is_symlink(digest))
        throw runtime_error("Unexpected linked Mod image");
    if (!fs::is_regular_file(image) || !fs::is_regular_file(digest) || hashFile(image) != readText(digest)) {
        if (hashFile(disc) != ed.hash)
            throw runtime_error("Original game changed, repeat setup.");
        fs::remove(tmp);
#ifndef _WIN32
        int fd = open(tmp.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600), source = open(disc.c_str(), O_RDONLY);
        bool cloned = fd >= 0 && source >= 0 && ioctl(fd, FICLONE, source) == 0;
        if (fd >= 0)
            close(fd);
        if (source >= 0)
            close(source);
        if (!cloned)
#endif
        {
            fs::remove(tmp);
            fs::copy_file(disc, tmp);
            fs::permissions(tmp, fs::perms::owner_all, fs::perm_options::replace);
        }
        fstream out(tmp, ios::in | ios::out | ios::binary);
        out.exceptions(ios::failbit | ios::badbit);
        for (auto &[name, sum] : items) {
            auto [at, n] = files.at(name);
            auto bytes = readText(base / name);
            if (bytes.size() != n || at + n > fs::file_size(disc))
                throw runtime_error("Mod size changed");
            out.seekp(at).write(bytes.data(), n);
            string check(n, 0);
            out.seekg(at).read(check.data(), n);
            if (bytes != check || hashFile(base / name) != sum)
                throw runtime_error("Mod verification failed");
        }
        out.close();
        fs::permissions(tmp, fs::perms::owner_read);
        fs::rename(tmp, image);
        writeText(digest, hashFile(image));
    }
    disc = image;
    return id;
}
