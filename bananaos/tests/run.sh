#!/bin/sh
set -eu
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
export CMP_STATE="$d/state" CMP_AO=null SDL_VIDEODRIVER=dummy
mkdir "$CMP_STATE"
rm -f build/return.bmp build/background.bmp build/brand.bmp build/home.bmp build/subs.bmp build/songs.bmp build/top.bmp build/remote.bmp build/browser.bmp build/settings.bmp build/flow.bmp build/queue.bmp build/music.bmp
sh tests/media.sh "$d/sample"
touch "$d/file"
if CMP_STATE="$d/file" build/cmp "$d/sample" 2>"$d/error"; then exit 1; fi
grep -F "Invalid state directory: $d/file" "$d/error"
build/test "$d/sample"
i=0
for album in "Orbit - Dawn" "Orbit - Signals" "Orbit - Dusk"; do
  mkdir -p "$d/music/$album"
  cp "$d/sample/sample."* "$d/music/$album/"
  i=$((i+1))
  python3 tests/cover.py "$i" "$d/music/$album/cover.png"
done
ffmpeg -v error -i "$d/music/Orbit - Dusk/cover.png" -vf scale=4000:4000:flags=neighbor -frames:v 1 "$d/large.png"
mv "$d/large.png" "$d/music/Orbit - Dusk/cover.png"
mkdir "$d/missing"
ln -s "$PWD/assets" "$d/missing/assets"
exe="$PWD/build/cmp"
if (cd "$d/missing" && CMP_STATE="$d/bad-capture" CMP_CAPTURE=1 "$exe" --video "$d/sample") 2>"$d/error"; then exit 1; fi
grep 'snapshot build/top.bmp' "$d/error"
CMP_CAPTURE=1 build/cmp --music "$d/music"
test "$(find "$CMP_STATE/covers" -name '*.png' | wc -l)" -eq 3
mkdir -p "$d/id3"
ffmpeg -v error -i "$d/sample/sample.flac" -i "$d/music/Orbit - Dawn/cover.png" -map 0:a -map 1:v -c:a libmp3lame -c:v copy -id3v2_version 3 -disposition:v attached_pic "$d/id3/test.mp3"
CMP_STATE="$d/tagstate" CMP_CAPTURE=1 build/cmp --music "$d/id3"
test "$(find "$d/tagstate/covers" -name '*.png' | wc -l)" -eq 1
echo "PASS: embedded MP3 cover"
CMP_CAPTURE=1 build/cmp --music "$d/music"
touch "$d/before-reopen"
mv build/flow.bmp "$d/first-flow.bmp"
rm -f build/top.bmp build/remote.bmp
CMP_CAPTURE=1 build/cmp --music "$d/music"
test -z "$(find "$CMP_STATE/covers" -newer "$d/before-reopen" -name '*.png')"
cmp "$d/first-flow.bmp" build/flow.bmp
mv build/top.bmp build/music.bmp
mv build/remote.bmp build/queue.bmp
rm -f build/browser.bmp build/settings.bmp
CMP_CAPTURE=1 build/cmp --video "$d/sample/Orbit - 002 - Into the Blue.mkv"
CMP_CAPTURE=1 build/cmp --library "$d/sample" "$d/music"
python3 tests/screens.py
small="$d/small"
mkdir -p "$small/build"
ln -s "$PWD/assets" "$small/assets"
(cd "$small" && CMP_SMALL=1 CMP_CAPTURE=1 "$exe" --library "$d/sample" "$d/music")
python3 - "$small" <<'PYEND'
import pathlib,sys,struct
for screen in ('home','brand'):
    data=(pathlib.Path(sys.argv[1])/'build'/(screen+'.bmp')).read_bytes()
    assert struct.unpack_from('<ii',data,18)==(640,480)
    assert len(set(data[122:]))>16
    if screen == 'brand':
        start = struct.unpack_from('<I', data, 10)[0]
        footer = data[start + 18*640*4:start + 49*640*4]
        # Scaling to 640 px blends the blue glyph edges into the black background.
        ink = sum(b > 160 and b > 2*r for b,r in zip(footer[::4],footer[2::4]))
        assert ink > 300, 'Missing repository URL'
print('PASS: small-panel home and brand')
PYEND
