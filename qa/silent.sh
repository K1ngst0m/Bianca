#!/usr/bin/env bash
# Isolate a local Linux QA process. Never retry outside the namespace.
set -eu
qa=$(cd -- "$(dirname -- "$0")" && pwd -P)
test -r "$qa/null-alsa.conf"
export ALSA_CONFIG_PATH="$qa/null-alsa.conf"
export SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy ALSOFT_DRIVERS=null
export PULSE_SERVER=unix:/dev/null PIPEWIRE_REMOTE=/dev/null
unset PULSE_SINK PULSE_SOURCE PIPEWIRE_RUNTIME_DIR JACK_DEFAULT_SERVER
exec bwrap --die-with-parent --unshare-net --unshare-pid --bind / / \
    --proc /proc --dev /dev --dev-bind-try /dev/dri /dev/dri --tmpfs /run -- /bin/sh -ec '
    test ! -e /dev/snd
    exec "$@"
' qa-silent "$@"
