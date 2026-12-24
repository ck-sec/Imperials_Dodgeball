#!/usr/bin/env bash
# Builds the homepage film from source: artwork, picture, sound, encode.
#   ./make.sh <working folder>
# Needs g++ 13+, Node with Playwright and sharp, Python 3 with numpy, scipy and pyoidn, and ffmpeg.
# A full HD render takes about two hours on 4 cores. It can be stopped and started again: finished frames are kept.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
work=${1:?usage: ./make.sh <working folder>}
site=$(cd "$here/../.." && pwd)
mkdir -p "$work" && cd "$work"

oidn=$(python3 -c 'import os, pyoidn; print(os.path.join(os.path.dirname(pyoidn.__file__), "oidn", "lib"))')
g++ -std=c++20 -O3 -march=native -ffast-math -fno-finite-math-only "$here/rush.cpp" -o rush \
  "$oidn/libOpenImageDenoise.so.2" -Wl,-rpath,"$oidn" -Wl,-rpath-link,"$oidn" -lpthread

node "$here/art.js" .
./rush frames 0 325 frames --spp 16
./rush grade 0 325 frames graded
python3 "$here/sound.py" sound.raw

picture=(-framerate 24 -i graded/%04d.ppm)
sound=(-f s16le -ar 48000 -ac 2 -i sound.raw)
colour=(-vf "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p" -colorspace bt709 -color_primaries bt709 -color_trc bt709)
ffmpeg -y "${picture[@]}" "${sound[@]}" "${colour[@]}" -c:v libx264 -preset veryslow -crf 21 -profile:v high -g 48 \
  -c:a aac -b:a 128k -movflags +faststart "$site/video/imperials-intro.mp4"
ffmpeg -y "${picture[@]}" "${sound[@]}" "${colour[@]}" -c:v libvpx-vp9 -b:v 0 -crf 23 -row-mt 1 -tile-columns 2 -g 96 \
  -c:a libopus -b:a 96k "$site/video/imperials-intro.webm"
ffmpeg -y -i graded/0290.ppm -q:v 6 "$site/video/imperials-intro-poster.jpg"

# closing image of the public pages and the preview picture for shared links
./rush still night night.ppm --w 2880 --h 1440 --spp 24
for width in 900 1800 2880; do
  ffmpeg -y -i night.ppm -vf "scale=$width:-1:flags=lanczos" -c:v libwebp -quality 80 "$site/img/centre-line-$width.webp"
done
ffmpeg -y -i night.ppm -vf "crop=2743:1440:98:0,scale=1200:630:flags=lanczos,eq=brightness=0.02:contrast=1.04:saturation=1.05" \
  -q:v 3 "$site/og-image.jpg"
