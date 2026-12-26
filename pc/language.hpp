#pragma once

// A preference for the next launch, never an in-place swap of the running disc.
struct LanguageMenu {
    struct Item {
        std::string id, name;
        bool installed;
    };
    std::vector<Item> items;
    std::string file, current, note;
    int selected = 0, saved = 0;

    void open() {
        if (items.empty()) {
            file = ps2::os::env("DQ5_LANGUAGE_FILE");
            current = ps2::os::env("DQ5_LANGUAGE");
            std::istringstream list(ps2::os::env("DQ5_LANGUAGES"));
            Item row;
            while (list >> row.id >> row.name >> row.installed) {
                if (row.id == current)
                    saved = int(items.size());
                items.push_back(row);
            }
        }
        selected = saved;
        note.clear();
    }
    void describe(quickmenu::Values &v) const {
        using State = quickmenu::Values::LanguageState;
        if (items.empty())
            return;
        const auto &row = items[selected];
        v.language = row.name;
        if (!note.empty())
            v.language_state = note == "Could not save choice" ? State::failed
                               : row.installed                 ? State::saved
                                                               : State::importing;
        else if (!ps2::os::env("DQ5_LANGUAGE_PINNED").empty())
            v.language_state = State::locked;
        else if (!row.installed)
            v.language_state = ps2::os::env("DQ5_PICK_DISC").empty() ? State::missing : State::importable;
        else
            v.language_state = row.id != current && selected == saved ? State::saved
                               : row.id == current                    ? State::current
                                                                      : State::pending;
    }
    void change(int step) {
        if (items.empty())
            return;
        note.clear();
        if (step) {
            const int n = int(items.size());
            selected = (selected + step + n) % n;
            return;
        }
        const Item &row = items[selected];
        if (!ps2::os::env("DQ5_LANGUAGE_PINNED").empty())
            return;
        if (!row.installed && ps2::os::env("DQ5_PICK_DISC").empty())
            return;
        const auto value = (row.installed ? row.id : "add-" + row.id) + "\n";
        std::error_code ec;
        if (file.empty() || std::filesystem::is_symlink(ps2::os::path(file + ".tmp"), ec) ||
            !ps2::os::replace_file(file, value.data(), value.size())) {
            note = "Could not save choice";
            return;
        }
        saved = selected;
        note = row.installed ? "Saved for next start" : "Import on next start";
        std::fprintf(stderr, "[menu] language for next start: %s", value.c_str());
    }
};
LanguageMenu g_language;
