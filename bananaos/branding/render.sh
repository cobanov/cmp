#!/bin/sh
set -eu
cd "$(dirname "$0")"
rsvg-convert -w 512 cmp-symbol-dark.svg -o ../assets/pulse.png
rsvg-convert -w 542 cmp-wordmark-white.svg -o ../assets/wordmark.png
rsvg-convert -w 384 app-normal.svg -o ../packaging/CMP.png
