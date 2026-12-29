# Build the Windows x64 player

Players can [download the ZIP](https://github.com/K1ngst0m/Bianca/releases/download/v0.3.3/DQ5-v0.3.3-Windows-x64.zip) and follow the [v0.3.3 player guide](https://github.com/K1ngst0m/Bianca/blob/v0.3.3/PLAY.md). No developer tools, WSL or Linux machine are required to play.

## Developer build

See [HD interface build requirements](../docs/hd-ui.md) for the fonts and the optional offline build.

Start from a full checkout on Linux x86-64. Use Bash, Git, curl, unzip, GNU tar and coreutils, CMake, Ninja, Python 3.11+ with Pillow, glslangValidator with SPIR-V optimization, rsvg-convert, ImageMagick 7 and the Debian or Ubuntu common license texts in `/usr/share/common-licenses`. Use a fresh build directory on a drive with at least 6 GB free. No game or BIOS is needed.

```sh
bash windows/build.sh
```

The script prints its private build directory under `.local/run/windows`. Set `DQ5_BUILD_ROOT` to change the parent. The ZIP is under `release/`. Its root contains `dq5.exe`, the manifest and [player instructions](PLAY.txt). The script downloads pinned dependencies on the developer machine. The player package builds the game offline.

- [build.sh](build.sh) fetches the [runtime](https://github.com/exoteric33/ps2-native-recomp/tree/041bc897304148e6a39578b00655781008d6cdef) and applies the [shared patch](../tools/runtime.patch). The upstream [cross-build script](https://github.com/exoteric33/ps2-native-recomp/blob/041bc897304148e6a39578b00655781008d6cdef/scripts/fetch_win_cross.sh) verifies LLVM-MinGW, SDL2 and wgpu-native. The build removes the build machine's compiler path from the runtime.
- [assemble.sh](assemble.sh) builds the runtime, host objects, translators and entry. The Windows resource comes from the shared [Bianca icon](../linux/dq5.svg). [toolchain.sh](toolchain.sh) copies the Windows x64 compiler, linker, headers and libraries. [pack.py](pack.py) checks the staged files and ZIP.
- [NOTICE](NOTICE) lists sources and licenses. [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw/tree/20260908) provides the toolchain build scripts. The package includes the shader sources, notices and conversion instructions in `licenses/crt/`.

## Check the package

Extract to an empty local folder. From PowerShell, test a data path containing spaces.

```powershell
.\dq5.exe --prepare --game="D:\Games\Dragon Quest V.iso" --data="D:\Bianca Data"
.\dq5.exe --prepare --data="D:\Bianca Data"
.\dq5.exe --data="D:\Bianca Data" --mode 240p --wide --crt-preset crt-beans-rgb --exp 2 --gold 3 --game-speed 2
```

The second setup should report **Already built**. Check `logs/run0.log` for Vulkan and WebGPU. Verify F1, CRT switching, ordinary saves and a cold restart. RecompLauncher uses the same arguments and data contract. The Windows manifest checks `game/play.exe` alongside the retained ISO, `game/ready-40` and `game/library-40`. The Linux manifest checks `game/play`. Both use the shared [compatibility version](../linux/version).

The Windows build was tested with Wine 11.23 and Vulkan on Linux. The Windows player loaded a Japanese clear save and resumed gameplay under Wine. Native Windows testing is pending.
