// Give the static and live recompilers the same relocatable Clang and linker.
#include <filesystem>
#include <vector>
#include <unistd.h>
#include <iostream>
int main(int argc, char **argv) {
    using namespace std;
    const auto dir = filesystem::canonical("/proc/self/exe").parent_path();
    const auto sys = dir / "sysroot";
    setenv("LD_LIBRARY_PATH", (dir / "lib").c_str(), 1);
    for (auto s : {"CPLUS_INCLUDE_PATH", "CPATH", "LIBRARY_PATH", "COMPILER_PATH", "GCC_EXEC_PREFIX",
                   "CCC_OVERRIDE_OPTIONS", "CLANG_CONFIG_FILE_SYSTEM_DIR", "CLANG_CONFIG_FILE_USER_DIR"})
        unsetenv(s);
    vector<string> args = {(dir / "clang++").string(),
                           "--sysroot=" + sys.string(),
                           "--gcc-toolchain=" + (sys / "usr").string(),
                           "-resource-dir=" + (dir / "resource").string(),
                           "-B" + dir.string(),
                           "-fuse-ld=lld"};
    vector<char *> cmd;
    for (auto &a : args)
        cmd.push_back(a.data());
    for (int i = 1; i < argc; ++i)
        cmd.push_back(argv[i]);
    cmd.push_back(nullptr);
    execv(cmd.front(), cmd.data());
    perror("clang++");
    return 127;
}
