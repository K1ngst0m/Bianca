# Build Bianca on Linux x86-64

Install Bash, Git, curl, unzip, CMake, Ninja, Clang with a C++20 standard library, Python 3.11+, pkg-config, Vulkan drivers and development packages for zlib, zstd, libavutil and SDL2. Run these commands from the project root. The first build downloads dependencies.

```sh
./dq5 doctor
./dq5 prepare "path/to/Dragon Quest V.iso"
./dq5
```

Keep the disc at its original location. Use `./dq5 help` for options. See [the player guide](PLAY.md) for controls.
