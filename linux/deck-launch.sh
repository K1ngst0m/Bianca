#!/bin/bash
# Install as ~/Games/Bianca/bin/recomplauncher for the existing Steam shortcut.
set -euo pipefail
umask 077
base=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
image="$base/recomplauncher/DQ5-v0.4.3-Linux-x64.AppImage"
data="$base/recomplauncher/recompdata"
if [[ -x "$base/recomplauncher/dq5" && -f "$base/recomplauncher/version" ]]; then
    image="$base/recomplauncher/dq5"
elif [[ ! -x "$image" && -x "$base/recomplauncher/DQ5-v0.4.2-Linux-x64.AppImage" ]]; then
    image="$base/recomplauncher/DQ5-v0.4.2-Linux-x64.AppImage"
elif [[ ! -x "$image" && -x "$base/recomplauncher/DQ5-v0.4.1-Linux-x64.AppImage" ]]; then
    image="$base/recomplauncher/DQ5-v0.4.1-Linux-x64.AppImage"
elif [[ ! -x "$image" && -x "$base/recomplauncher/DQ5-v0.3.3-Linux-x64.AppImage" ]]; then
    image="$base/recomplauncher/DQ5-v0.3.3-Linux-x64.AppImage"
elif [[ ! -x "$image" && -x "$base/recomplauncher/DQ5-v0.3.2-Linux-x64.AppImage" ]]; then
    image="$base/recomplauncher/DQ5-v0.3.2-Linux-x64.AppImage"
elif [[ ! -x "$image" && -x "$base/recomplauncher/DQ5-v0.3.1-Linux-x64.AppImage" ]]; then
    image="$base/recomplauncher/DQ5-v0.3.1-Linux-x64.AppImage"
elif [[ ! -x "$image" ]]; then
    image="$base/recomplauncher/DQ5-v0.3.0-Linux-x64.AppImage"
fi
if [[ ! -x "$image" ]]; then
    echo 'The complete Bianca AppImage is missing or is not executable.' >&2
    exit 69
fi
for arg in "$@"; do
    case "$arg" in
        --data|--data=*) echo 'This Bianca shortcut uses its own recompdata directory.' >&2; exit 2 ;;
    esac
done
# Keep the AppImage mounted for its bundled shaders, libraries and offline compiler.
# The executable and numeric version must come from the same complete package.
unset RECOMPLAUNCHER_DATA RECOMPLAUNCHER_GAME RECOMPLAUNCHER_TEST_CONTROL RECOMPLAUNCHER_TEST_CONTROL_PORT
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-pulseaudio}"
# Gamescope associates the Xwayland surface with the original Steam shortcut.
if [[ -n ${DISPLAY:-} ]]; then export SDL_VIDEODRIVER=x11; fi
if [[ $# == 0 ]]; then set -- --fullscreen --mode hd --r3-speed; fi
cd -- "$base/recomplauncher"
exec "$image" --data="$data" "$@"
