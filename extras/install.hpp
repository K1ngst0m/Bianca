#pragma once
#include "fetch.hpp"
#include "library.hpp"
#include <iostream>
#include <thread>
#include <chrono>

namespace extras {
namespace fs = std::filesystem;
inline void local(const File &p) {
    require(!fs::is_symlink(p), "Refusing a linked companion path.");
}
inline void folder(const File &dir) {
    local(dir);
    fs::create_directories(dir);
}

// Stage all inputs first. Each destination is either the old verified file or a
// complete replacement. Publish conversation data last so a partial first setup
// cannot expose the new adventure mode.
class Install {
    struct Target { File from, to; };
    std::vector<Target> queue;
    void flush() {
        for (auto &target : queue)
            fs::rename(target.from, target.to);
        queue.clear();
    }
    void add(const File &dest, View bytes) {
        local(dest);
        auto temp = dest;
        temp += ".building";
        local(temp);
        if (fs::exists(temp)) {
            require(fs::is_regular_file(temp), "Invalid temporary companion path.");
            fs::remove(temp);
        }
        queue.push_back({temp, dest});
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
        out.close();
        require(bool(out) && fs::file_size(temp) == bytes.size(), "Cannot write companion data. Check disk space.");
    }
    void publish(const File &dest, View bytes) {
        add(dest, bytes);
        auto receipt = dest;
        receipt += ".sha256";
        const auto sha = digest(bytes);
        add(receipt, View(reinterpret_cast<const uint8_t *>(sha.data()), sha.size()));
    }
    static bool verified(const File &file) {
        auto receipt = file;
        receipt += ".sha256";
        local(file);
        local(receipt);
        if (!fs::is_regular_file(file) || !fs::is_regular_file(receipt) ||
            fs::file_size(receipt) != 64 || fs::file_size(file) > (64 << 20) || !fs::file_size(file))
            return false;
        return digest(readFile(file, 64 << 20)) == chars(readFile(receipt, 64));
    }
    static bool matching(const File &path, const Model &asset) {
        local(path);
        return fs::is_regular_file(path) && fs::file_size(path) == asset.length &&
               asset.valid(readFile(path, asset.length));
    }
    Bytes fetch(const Model &asset, const File &art, bool offline) {
        if (!art.empty()) {
            auto path = art / asset.name;
            if (!fs::exists(path))
                path = art / "models" / "debora" / asset.name;
            require(matching(path, asset), "Art is missing or outdated. Choose the matching Bianca-Assets folder.");
            return readFile(path, asset.length);
        }
        auto copy = cache / asset.name;
        if (matching(copy, asset))
            return readFile(copy, asset.length);
        if (!offline) {
            std::cout << "Downloading optional art from Bianca-Assets" << std::endl;
            for (int i = 0; i < 3; ++i) {
                if (i)
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                try {
                    auto data = download(asset, i == 1);
                    require(asset.valid(data), "Companion art failed SHA-256 verification.");
                    return data;
                } catch (const std::runtime_error &e) {
                    if (i == 2)
                        throw std::runtime_error(std::string(e.what()) +
                            "\nRetry or select your local Bianca-Assets folder with --art=DIR.");
                    std::cerr << e.what() << " Retrying..." << std::endl;
                }
            }
        }
        throw std::runtime_error("Choose the local Bianca-Assets folder with --art=DIR or retry with internet access.");
    }

public:
    File dest, cache, bank;
    Install(const File &game, const File &tmp, const File &root)
        : dest(game / "companions"), cache(tmp / "companion-art"), bank(root / "companions.bft") {}
    Install(const Install &) = delete;
    ~Install() {
        for (auto &target : queue) {
            std::error_code ec;
            fs::remove(target.from, ec);
        }
    }
    // The player never goes online during play. If a cached mesh was lost,
    // rebuild it from the two verified local source files. A damaged script
    // needs the player's cartridge, and must never be treated as Classic.
    bool hasEnglish() const { return verified(dest / "en.bwords") && verified(dest / "en.bchat"); }
    File select(std::string_view language) {
        bool japanese = language == "ja";
        try {
            local(dest);
            if (!fs::exists(dest))
                return {};
            auto script = dest / (japanese ? "ja.bchat" : "en.bchat");
            if (language == "ko" && (fs::exists(dest / "ko.bchat") || fs::exists(dest / "ko.bchat.sha256")))
                script = dest / "ko.bchat";
            if (language == "es" && (fs::exists(dest / "es.bchat") || fs::exists(dest / "es.bchat.sha256")))
                script = dest / "es.bchat";
            auto receipt = script;
            receipt += ".sha256";
            // A missing preferred script is expected on a single-language
            // cartridge, but a leftover receipt means this install lost data.
            if (!fs::exists(script) && !fs::exists(receipt))
                script = dest / (japanese ? "en.bchat" : "ja.bchat");
            if (!fs::exists(script) && !fs::exists(receipt))
                return {};
            require(verified(script), "Damaged companion data. Reimport your DS game.");
            for (const auto &asset : models) {
                if (!verified(dest / asset.output)) {
                    run({}, {}, true);
                    break;
                }
            }
            return script;
        } catch (const std::exception &e) {
            std::cerr << "[party] " << e.what() << " Expanded adventures are protected.\n";
            return {};
        }
    }
    void run(const File &source, const File &art, bool offline) {
        Bytes en, ja, es, ko, words, icons;
        if (!source.empty()) {
            std::cout << "Checking DS image" << std::endl;
            std::unique_ptr<Cartridge> cartridge;
            try {
                cartridge = std::make_unique<Cartridge>(source);
            } catch (const std::exception &e) {
                throw std::invalid_argument(e.what());
            }
            Files files(*cartridge);
            icons = files.itemIcons();
            Font font(bank);
            if (cartridge->us) {
                words = englishStory(files);
                en = library(files, font, Edition::english);
                es = library(files, font, Edition::spanish);
                // The US cartridge also includes a Japanese script. Keep the
                // Japanese edition's own icons if that edition was imported first.
                ja = library(files, font, Edition::japanese);
                if (verified(dest / "ja.bchat")) {
                    auto old = readFile(dest / "ja.bchat", 64 << 20);
                    constexpr unsigned portraits = 96 * 48 * 48 * 4;
                    if (old.size() >= 32 + portraits && chars(part(old, 0, 8)) == "B5TALK02")
                        std::copy_n(old.begin() + 32, portraits, ja.begin() + 32);
                }
            } else if (cartridge->korean)
                ko = library(files, font, Edition::korean);
            else
                ja = library(files, font, Edition::japanese);
        }
        folder(dest);
        folder(cache);
        std::array<Bytes, std::size(models)> meshes;
        for (size_t i = 0; i < meshes.size(); ++i) {
            const auto &asset = models[i];
            auto bytes = fetch(asset, art, offline);
            meshes[i] = rig::convert(asset, bytes);
            // A failed second download should not discard the first one.
            // Only the cache changes until every asset has been verified.
            if (!matching(cache / asset.name, asset)) {
                add(cache / asset.name, bytes);
                flush();
            }
        }
        for (size_t i = 0; i < meshes.size(); ++i)
            publish(dest / models[i].output, meshes[i]);
        if (!icons.empty())
            publish(dest / "items.bicons", icons);
        if (!words.empty())
            publish(dest / "en.bwords", words);
        if (!ja.empty())
            publish(dest / "ja.bchat", ja);
        if (!en.empty())
            publish(dest / "en.bchat", en);
        if (!es.empty())
            publish(dest / "es.bchat", es);
        if (!ko.empty())
            publish(dest / "ko.bchat", ko);
        flush();
        std::cout << "Verified companion art";
        if (!ja.empty()) std::cout << ", Japanese";
        if (!en.empty()) std::cout << ", English, Spanish";
        if (!ko.empty()) std::cout << ", Korean";
        std::cout << std::endl;
    }
};
} // namespace extras
