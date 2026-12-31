#!/usr/bin/env bash
# Capture only a disposable headless display. No window on the desktop is read.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
if [[ ${1:-} != --isolated ]]; then
    exec bash "$here/silent.sh" bwrap --bind / / --dev /dev --dev-bind /dev/dri /dev/dri --tmpfs /tmp -- bash "$here/typography-screen.sh" --isolated "$@"
fi
shift
test ! -e /dev/snd && test ! -e /run/user && test "$SDL_AUDIODRIVER" = dummy || exit 1
unset DISPLAY WAYLAND_DISPLAY SWAYSOCK XAUTHORITY DBUS_SESSION_BUS_ADDRESS
tmp=/tmp
export HOME="$tmp"/profile XDG_RUNTIME_DIR="$tmp"/rt XDG_CACHE_HOME="$tmp"/cache
mkdir -m700 "$HOME" "$XDG_RUNTIME_DIR"
export WLR_BACKENDS=headless WLR_RENDERER=gles2 WLR_HEADLESS_OUTPUTS=1 WLR_LIBINPUT_NO_DEVICES=1
printf '%s\n' "output HEADLESS-1 mode ${SIZE:-1920x1080}@60Hz" 'xwayland force' 'default_border none' 'seat seat0 hide_cursor 100' >"$tmp"/config
sway -c "$tmp"/config >"$tmp"/sway.log 2>&1 &
pid=$!
trap 'kill -TERM "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
for _ in {1..150}; do
    if [[ -S $XDG_RUNTIME_DIR/wayland-1 && -S "$tmp"/.X11-unix/X0 ]]; then
        export WAYLAND_DISPLAY=wayland-1 DISPLAY=:0 SDL_VIDEODRIVER=x11 SDL_VIDEO_DRIVER=x11
        if [[ ${1:-} == --sample ]]; then
            shift
            python3 -B "$here/typography_sample.py" "$@"
        else
            python3 -B "$here/typography.py" --screen "$@"
        fi
        exit
    fi
    sleep .05
done
tail "$tmp"/sway.log >&2
exit 1
