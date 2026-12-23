#!/bin/sh
# builds every app and the installer and packs the USB stick files: ./make_release.sh 0.1.0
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
# install and uninstall, both off until the owner deletes their off file
./build/build.sh vercheck
./build/build.sh plugin
I=$D/APPS/install
U=$D/APPS/uninstall
mkdir -p "$I" "$U"
cp install/install.sh "$I/run.sh"
cp install/common.sh install/start.sh install/CicTools.manifest out/vercheck/vercheck out/plugin/CicTools.so "$I/"
echo "$V" > "$I/version"
cp install/uninstall.sh "$U/run.sh"
cp install/common.sh "$U/"
: > "$I/off"
: > "$U/off"
(cd dist && zip -qrX "cic-tools-$V.zip" "cic-tools-$V")
ls -l "$D.zip"
