#!/usr/bin/env bash
# images.sh | testing/images.sh | rev 1.0.0
# Download once or reuse a local copy. Never add image files to the repository.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/images
cd build/images
url=https://raw.githubusercontent.com/scikit-image/scikit-image/v0.24.0/skimage/data
if command -v magick >/dev/null; then convert=magick; else convert=convert; fi
for name in astronaut coffee; do
    if [[ ! -f $name.png ]]; then
        curl -fsSL --retry 2 "$url/$name.png" -o "$name.png.part"
        mv "$name.png.part" "$name.png"
    fi
done
sha256sum -c <<'SUMS'
88431cd9653ccd539741b555fb0a46b61558b301d4110412b5bc28b5e3ea6cb5  astronaut.png
cc02f8ca188b167c775a7101b5d767d1e71792cf762c33d6fa15a4599b5a8de7  coffee.png
SUMS
for name in astronaut coffee; do
    "$convert" "$name.png" -strip -depth 8 "$name.ppm"
done
