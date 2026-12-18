#!/bin/sh
# Store package and manual installation. Leave KMSDRM, display drivers and ALSA to BananaOS.
set -eu
test "$(uname -m)" = aarch64
make
mkdir -p build
stage=$(mktemp -d build/pack.XXXXXX)
dest=build/universal
cleanup() {
    if [ -d "$stage/previous" ] && [ ! -e "$dest" ]; then
        mv "$stage/previous" "$dest" || return 1
    fi
    rm -rf "$stage"
}
trap cleanup EXIT
root="$stage/universal/store"
app="$root/apps/cmp"
mkdir -p "$app/lib" "$app/licenses"
cp -R assets LICENSE packaging/fonts.conf "$app/"
mv "$app/assets/Inter-LICENSE.txt" "$app/licenses/"
cp build/cmp "$app/"
strip "$app/cmp"
mkdir -p "$root/tiles/media/box" "$root/tiles/media/label"
install -m755 packaging/launch.sh "$app/launch.sh"
install -m755 packaging/tile.sh "$root/tiles/CMP.sh"
cp packaging/VERSION "$app/"
cp packaging/CMP.png "$app/assets/icon.png"
cp packaging/CMP.png "$root/tiles/media/box/CMP.png"
cp packaging/CMP.png "$root/tiles/media/label/CMP.png"
cp -L /lib/ld-linux-aarch64.so.1 "$app/lib/"
ldd build/cmp >"$stage/ldd"
if grep -q 'not found' "$stage/ldd"; then exit 1; fi
awk '$2=="=>" && $3 ~ /^\// {print $3}' "$stage/ldd" | while read -r lib; do
    case "${lib##*/}" in
    libSDL2-2.0.so.*|libasound.so.*|libdrm.so.*|libgbm.so.*|libEGL.so.*) continue ;;
    esac
    cp -L "$lib" "$app/lib/"
done
python3 packaging/sources.py "$app/lib" >"$app/licenses/sources.tsv"
dpkg-query -W >"$app/licenses/build-packages.tsv"
for notice in /usr/share/doc/*/copyright; do
    [ -f "$notice" ] || continue
    name=${notice%/*}
    cp -L "$notice" "$app/licenses/${name##*/}.txt"
done
cp -RL /usr/share/common-licenses "$app/licenses/"
# Only replace the dedicated staging tree, never unrelated ports or apps.
if [ -e "$dest" ]; then mv "$dest" "$stage/previous"; fi
mv "$stage/universal" "$dest"
