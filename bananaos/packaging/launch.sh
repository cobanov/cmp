#!/bin/bash
# Store and manual installs share /data/store/apps/cmp.
set -eu
cd "$(dirname "$0")"
data=$(cd ../../.. && pwd -P)
export CMP_STATE="$data/home/.config/cmp-native"
export FONTCONFIG_FILE="$PWD/fonts.conf" XDG_CACHE_HOME="$CMP_STATE/cache"
mkdir -p "$XDG_CACHE_HOME" "$data/Music" "$data/Videos"
export CMP_AO=alsa SDL_VIDEODRIVER=kmsdrm SDL_KMSDRM_FIRST="${BANANA_TOP:-DSI-2}"
if [[ -n "${CMP_CAPTURE:-}" ]]; then
    export CMP_AO=null SDL_VIDEODRIVER=dummy
    mkdir -p build
fi
exec lib/ld-linux-aarch64.so.1 --library-path "$PWD/lib:/usr/lib:/lib" ./cmp --library "$data/Videos" "$data/Music" "$data/roms/mplayer" "$data/roms/music" >"$CMP_STATE/last.log" 2>&1
