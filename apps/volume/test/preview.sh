#!/bin/sh
# saves the volume bar in every state as PNG pictures, real size and three times bigger: preview.sh DIR
set -e
D=${1:?usage: preview.sh DIR}
mkdir -p "$D"; D=$(cd "$D" && pwd)
cd "$(dirname "$0")"
W=$(mktemp -d /tmp/vbl.XXXX)
clang -Wall -fno-builtin -Wno-incompatible-library-redeclaration -Wno-deprecated-declarations -o "$W/look" look.c mock.c
"$W/look" "$W"
for p in "$W"/*.ppm; do n=$(basename "$p" .ppm); python3 png.py "$p" "$D/$n.png"; python3 png.py "$p" "$D/$n@3x.png" 3; done
rm -rf "$W"
ls "$D"
