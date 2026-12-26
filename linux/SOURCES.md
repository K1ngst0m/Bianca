# Bianca v0.2.0 component sources

The [tagged tree](https://github.com/K1ngst0m/Bianca/tree/v0.2.0) contains the player, [build instructions](README.md), [runtime changes](../tools/runtime.patch) and [packaging scripts](pack.sh). The player includes [NOTICE](NOTICE), third-party license texts and a package inventory in `licenses/`. No game disc is needed to build these two packages.

- [PS2 runtime, translators and CHD reader](https://github.com/exoteric33/ps2-native-recomp/tree/041bc897304148e6a39578b00655781008d6cdef) use the patch above and the compatibility edits in [assemble.sh](assemble.sh).
- [build.sh](build.sh) pins SDL, fmt and the AppImage runtime by SHA-256. The [wgpu-native source](https://github.com/gfx-rs/wgpu-native/tree/v29.0.1.1) includes the Rust dependency lockfile. Each packaged crate notice lists the source archive URL.
- The [AppImage runtime source](https://github.com/AppImage/type2-runtime/tree/fedfad51acc2860b2916a1eef32ba4a500ff31ef) includes [build instructions](https://github.com/AppImage/type2-runtime/blob/fedfad51acc2860b2916a1eef32ba4a500ff31ef/BUILD.md), the [dependency recipes](https://github.com/AppImage/type2-runtime/blob/fedfad51acc2860b2916a1eef32ba4a500ff31ef/scripts/common/install-dependencies.sh) for [libfuse 3.15.0](https://github.com/libfuse/libfuse/releases/download/fuse-3.15.0/fuse-3.15.0.tar.xz) and squashfuse, and the libfuse patch. To use a rebuilt runtime, put it in the build directory as `runtime` alongside `AppDir` and run `bash pack.sh`.

- The [optional cartridge reader](../extras/deps.sh) pins the 7-Zip LZMA SDK, cgltf and stb_image. Both players include their notices and source digests under licenses/cartridge. The Linux player loads system libcurl for HTTPS. The Windows player uses WinHTTP.
- Optional [model files](https://github.com/K1ngst0m/Bianca-Assets/tree/122ff6f9517a05d748b8435eb4e322fa28bd7cae) are fetched separately when requested. The player verifies each file before conversion.

## Ubuntu 22.04 source packages

These are the source versions behind the packaged toolchain, libraries, headers and build dependencies. Each link opens the source descriptor with hashes and filenames for the upstream archives and Ubuntu patches. On Ubuntu with `devscripts` installed, run `dget --download-only URL` using the linked URL. Verify the descriptor against the table, then use `dpkg-source -x FILE.dsc` to unpack. For superseded versions, see the Launchpad lookup in [NOTICE](NOTICE).

| Source descriptor | Version | SHA-256 of descriptor |
| --- | --- | --- |
| [alsa-lib](https://archive.ubuntu.com/ubuntu/pool/main/a/alsa-lib/alsa-lib_1.2.6.1-1ubuntu1.4.dsc) | 1.2.6.1-1ubuntu1.4 | `393a069744e239b4118b059d5a5ecfdb8367bc87c553232c6abb296324504616` |
| [dbus](https://archive.ubuntu.com/ubuntu/pool/main/d/dbus/dbus_1.12.20-2ubuntu4.3.dsc) | 1.12.20-2ubuntu4.3 | `6aec9b0c6895ddbb5b0b2ee775049e363b58afe37f93b5b11e63d993619255d5` |
| [gcc-12](https://archive.ubuntu.com/ubuntu/pool/main/g/gcc-12/gcc-12_12.3.0-1ubuntu1~22.04.5.dsc) | 12.3.0-1ubuntu1~22.04.5 | `b8bc4f46ece0c6b97a74e2cec54f11c4afdcd79c15cc13e60d7755467b8251b3` |
| [glibc](https://archive.ubuntu.com/ubuntu/pool/main/g/glibc/glibc_2.35-0ubuntu3.19.dsc) | 2.35-0ubuntu3.19 | `6d92cce9e459cc392e37506c1d686a757150daf80ee60e2471b32ffe9ab79b4e` |
| [icu](https://archive.ubuntu.com/ubuntu/pool/main/i/icu/icu_70.1-2ubuntu1.2.dsc) | 70.1-2ubuntu1.2 | `650efab1fd4a3edce172e205e3309a97a7f3d7ef4864e79d30625baedab7f43a` |
| [libbsd](https://archive.ubuntu.com/ubuntu/pool/main/libb/libbsd/libbsd_0.11.5-1.dsc) | 0.11.5-1 | `51479863a91fc2293da337d926862465e460bf4afdc3c0b362939749bfee6c53` |
| [libdrm](https://archive.ubuntu.com/ubuntu/pool/main/libd/libdrm/libdrm_2.4.113-2~ubuntu0.22.04.1.dsc) | 2.4.113-2~ubuntu0.22.04.1 | `51aca908b4884d500158077ff66ee0aabbdd1b1ada5271321b25d425eabd1c3e` |
| [libedit](https://archive.ubuntu.com/ubuntu/pool/main/libe/libedit/libedit_3.1-20210910-1build1.dsc) | 3.1-20210910-1build1 | `2bf249abaf47af8fa633f50526a98c00efa6a382712a45cb84a82284c04fe6c8` |
| [libffi](https://archive.ubuntu.com/ubuntu/pool/main/libf/libffi/libffi_3.4.2-4.dsc) | 3.4.2-4 | `c7c4890a434795e41a77bddbca949fb904b022a70d8446c5a005ec0f9ed4c554` |
| [libmd](https://archive.ubuntu.com/ubuntu/pool/main/libm/libmd/libmd_1.0.4-1build1.dsc) | 1.0.4-1build1 | `0f282b79cd8eac2910677fd1f38a5baa5740df50b4e1da0922d35a6726e88e74` |
| [libx11](https://archive.ubuntu.com/ubuntu/pool/main/libx/libx11/libx11_1.7.5-1ubuntu0.4.dsc) | 2:1.7.5-1ubuntu0.4 | `8565b89dbdb083fe62a544ac9475ab33dfe83724989d2254d64ee6706fc37aea` |
| [libxml2](https://archive.ubuntu.com/ubuntu/pool/main/libx/libxml2/libxml2_2.9.13+dfsg-1ubuntu0.14.dsc) | 2.9.13+dfsg-1ubuntu0.14 | `0c43450d95fb5a935610d86e06aa52d56a58d3a7e6348fd4d993b7054e71cf53` |
| [linux](https://archive.ubuntu.com/ubuntu/pool/main/l/linux/linux_5.15.0-208.218.dsc) | 5.15.0-208.218 | `98831c3efa05f28d236ea72bca12bfc12287f65ad8fcc21d707abd04a86a12df` |
| [llvm-toolchain-15](https://archive.ubuntu.com/ubuntu/pool/main/l/llvm-toolchain-15/llvm-toolchain-15_15.0.7-0ubuntu0.22.04.3.dsc) | 1:15.0.7-0ubuntu0.22.04.3 | `ef9ce3a7215c07e1d61f6c8e5de1df7e590d2132de53db0723a67405ca17af0c` |
| [ncurses](https://archive.ubuntu.com/ubuntu/pool/main/n/ncurses/ncurses_6.3-2ubuntu0.4.dsc) | 6.3-2ubuntu0.4 | `2d1a99aede4d0b98f3da64d2c415956ea258857933f74ef46b0348a84d0660cb` |
| [openssl](https://archive.ubuntu.com/ubuntu/pool/main/o/openssl/openssl_3.0.2-0ubuntu1.31.dsc) | 3.0.2-0ubuntu1.31 | `292d3ff2d6d67291ee0df705c686770c625b97fbc656868b0caf387897c2590f` |
| [pulseaudio](https://archive.ubuntu.com/ubuntu/pool/main/p/pulseaudio/pulseaudio_15.99.1+dfsg1-1ubuntu2.2.dsc) | 1:15.99.1+dfsg1-1ubuntu2.2 | `cc48890af204b6e0af061064ea0188ccec99cc28089e442ec3bff0f361f8b952` |
| [systemd](https://archive.ubuntu.com/ubuntu/pool/main/s/systemd/systemd_249.11-0ubuntu3.23.dsc) | 249.11-0ubuntu3.23 | `96d06c4f802aa2a7b4d52dbcbbb04648994f7e8ba2eaef8fe3039075050f1a6d` |
| [wayland](https://archive.ubuntu.com/ubuntu/pool/main/w/wayland/wayland_1.20.0-1ubuntu0.1.dsc) | 1.20.0-1ubuntu0.1 | `bb90c23eea89d2ff74c623f633416be96918e98346c2ec25a31a80440fa7505e` |
| [xz-utils](https://archive.ubuntu.com/ubuntu/pool/main/x/xz-utils/xz-utils_5.2.5-2ubuntu1.2.dsc) | 5.2.5-2ubuntu1.2 | `3c61a0ac421477b976f2b31e5f62d90438c6bf15846f45a850bec4cc1919c6a2` |
| [zlib](https://archive.ubuntu.com/ubuntu/pool/main/z/zlib/zlib_1.2.11.dfsg-2ubuntu9.2.dsc) | 1:1.2.11.dfsg-2ubuntu9.2 | `ac50a5e5803c128eaef7eceda71fa13ffab3ed1e949008be244d8754d9c59e47` |
