#!/bin/sh
set -eu
# Exercise a rebuild and bundled loader without touching the normal output.
root=$PWD
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
mkdir -p "$d/build/universal/store/apps/cmp/lib"
cp -Rp assets LICENSE Makefile packaging src "$d/"
cp -p build/*.o build/cmp "$d/build/"
cd "$d"
touch build/universal/store/apps/cmp/lib/stale.so build/other-port
sh packaging/pack.sh
test ! -e build/universal/store/apps/cmp/lib/stale.so
test -f build/other-port
bash -n build/universal/store/tiles/CMP.sh
bash -n build/universal/store/apps/cmp/launch.sh
test -x build/universal/store/apps/cmp/launch.sh
cmp packaging/VERSION build/universal/store/apps/cmp/VERSION
cmp packaging/CMP.png build/universal/store/apps/cmp/assets/icon.png
test -s build/universal/store/tiles/media/box/CMP.png
cd build/universal
mkdir -p Videos Music roms/music roms/mplayer
touch Videos/Episode.mkv Videos/._Episode.mkv Music/Track.opus Music/Track.lrc roms/music/Old.flac roms/mplayer/Old.mp4
CMP_CAPTURE=1 bash store/tiles/CMP.sh
grep '4 media files' home/.config/cmp-native/last.log
cd "$d"
test -s build/universal/store/apps/cmp/build/home.bmp
test ! -e build/universal/home/.config/cmp-native/last-video
sh "$root/tests/media.sh" "$d/sample"
cd build/universal/store/apps/cmp
mkdir -p build
test -s fonts.conf && test -s licenses/Inter-LICENSE.txt
export FONTCONFIG_FILE="$PWD/fonts.conf" XDG_CACHE_HOME="$d/cache"
export CMP_CAPTURE=1 CMP_STATE="$d/state" SDL_VIDEODRIVER=dummy CMP_AO=null
lib/ld-linux-aarch64.so.1 --library-path "$PWD/lib:/usr/lib:/lib" ./cmp --video "$d/sample"
test -s build/top.bmp
echo "PASS: package rebuild, unrelated port and ARM64 loader"
