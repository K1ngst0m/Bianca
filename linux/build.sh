#!/usr/bin/env bash
# Only this developer-side command downloads dependencies. Its work folder has no game data.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
src="$root/linux"
parent="${DQ5_BUILD_ROOT:-$root/.local/run/rl}"
mkdir -p "$parent"
parent=$(cd -- "$parent" && pwd -P)
job=$(mktemp -d "$parent/build-XXXXXXXX")
echo "Build directory: $job"
cd "$job"
mkdir AppDir
cp -r "$root/extras" .
mkdir -p deps
cp -r "$(pkg-config --variable=includedir libcurl)/curl" deps/
cp "$root"/{recomplauncher.json,config/keys.ini,shaders/display.wgsl} "$src"/{version,PLAY.txt,NOTICE,dq5.desktop,dq5.svg} AppDir/
cp "$src"/{*.hpp,*.cpp,assemble.sh,toolchain.sh,licenses.sh,pack.sh} .
python3 -B - <<'PY'
import json, pathlib, re, subprocess
from jsonschema import validate
p = pathlib.Path('AppDir')
m = json.loads((p/'recomplauncher.json').read_text())
validate(m, json.loads(subprocess.check_output(['curl','-fsSL','https://recomplauncher.com/schema/recomplauncher.json'])))
version = (p/'version').read_text()
if not re.fullmatch(r'[1-9][0-9]*\n', version):
    raise ValueError('Expected a numeric build compatibility version')
stamp = 'ready-' + version.strip()
if set(m['prepare']['done']) != {'{data}/game/'+name for name in (stamp, 'library-' + version.strip(), 'disc.iso', 'play')}:
    raise ValueError('Build compatibility version mismatch')
PY
fetch() {
    curl -fLsS --retry 3 "$1" -o "$2"
    printf '%s  %s\n' "$3" "$2" | sha256sum -c -
}
git init -q native
git -C native fetch --depth=1 https://github.com/exoteric33/ps2-native-recomp.git 041bc897304148e6a39578b00655781008d6cdef
git -C native checkout -q --detach FETCH_HEAD
git -C native apply "$root/tools/runtime.patch"
python3 -B "$root/tools/stage_runtime.py" native
cp "$root"/tools/{bindings.hpp,card_health.hpp,vector_programs.hpp,editions.inc,options.inc,options.hpp} .
python3 -B "$root/shaders/upstream/fetch.py" slang
python3 -B "$root/tools/crt.py" slang AppDir/crt --notices AppDir/licenses/crt
bash "$root/tools/ui-fonts.sh" AppDir
bash "$root/extras/deps.sh" deps AppDir/licenses
mkdir -p AppDir/libexec
cp "$root/tools/rewards.hpp" AppDir/libexec/
bash native/scripts/fetch_wgpu.sh
fetch https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz SDL.tgz \
    5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
tar xzf SDL.tgz
fetch https://codeload.github.com/fmtlib/fmt/tar.gz/refs/tags/12.2.1 fmt.tar.gz \
    449374d74f31b67796dece454d59b93e6f1538efcce0e9ac78000c98142c139e
tar xzf fmt.tar.gz --strip-components=2 fmt-12.2.1/include/fmt
fetch https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64 runtime \
    617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46
python3 -B "$src/notices.py"
docker build -t dq5-rl-jammy - < "$src/Dockerfile"
docker run --rm --network none -u "$(id -u):$(id -g)" -v "$job:/w" -w /w dq5-rl-jammy bash assemble.sh
cd release
sha256sum -c SHA256SUMS
echo "Local candidates: $PWD"
