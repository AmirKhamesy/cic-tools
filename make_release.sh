#!/bin/sh
# builds every app and packs the USB stick files: ./make_release.sh 0.1.0
set -e
cd "$(dirname "$0")"
V=${1:?usage: ./make_release.sh VERSION}
D=dist/cic-tools-$V
rm -rf "$D" "$D.zip"; mkdir -p "$D/APPS"
python3 -I tools/encode_script.py usb/launcher.sh "$D/copie_scr.sh"
for a in apps/*/; do
 a=$(basename "$a")
 ./build/build.sh "$a"
 mkdir -p "$D/APPS/$a"
 cp "out/$a/$a" apps/$a/*.sh "$D/APPS/$a/"
done
(cd dist && zip -qrX "cic-tools-$V.zip" "cic-tools-$V")
ls -l "$D.zip"
