// Use only the packaged Windows compiler. The response file keeps long profile paths
// below CreateProcess's command line limit, even with hundreds of translation units.
void windowsGame(const Path &tools, const Path &out, const Path &gen, const vector<Path> &src) {
    const auto cxx = tools / "bin/clang++.exe", host = tools / "host";
    ostringstream rsp;
    auto add = [&](Path p) {
        auto u = p.generic_u8string();
        rsp << '"' << string(u.begin(), u.end()) << "\"\n";
    };
    for (auto &f : fs::directory_iterator(host))
        if (f.path().extension() == ".obj") add(f.path());
    size_t batch = clamp(thread::hardware_concurrency(), 1u, 8u);
    for (size_t i = 0; i < src.size(); i += batch) {
        cout << "progress " << .25 + .68 * i / src.size() << " Compiling " << i << "/" << src.size() << endl;
        vector<HANDLE> children;
        try {
            for (size_t j = i; j < min(src.size(), i + batch); ++j) {
                Path obj = src[j];
                obj += ".o";
                add(obj);
                children.push_back(startProcess({cxx, "-std=gnu++20", "-DPS2_GPU", "-DNDEBUG", "-O3",
                    "-ffp-contract=off", "-w", "-I", host / "include", "-I", gen, "-c", src[j], "-o", obj}));
            }
        } catch (...) {
            for (auto h : children) finish(h);
            throw;
        }
        bool ok = true;
        for (auto h : children) if (finish(h)) ok = false;
        if (!ok) throw runtime_error("Offline compiler failed");
    }
    cout << "progress 0.95 Linking native game" << endl;
    for (auto name : {"icon.o", "libps2runtime.a", "libSDL2.a", "libwgpu_native.a"}) add(tools / name);
    rsp << "-lws2_32 -luserenv -lntdll -lsynchronization -lpthread -ldinput8 -ldxguid -ldxerr8 "
           "-luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lshell32 -lsetupapi -lversion -luuid\n";
    writeText(out / "link.rsp", rsp.str());
    if (run({cxx, "-static", "-s", "-mwindows", "-Wl,--stack,16777216", "-o", out / "play.exe",
             Path(L"@" + (out / "link.rsp").wstring())}))
        throw runtime_error("Native linking failed");
}
