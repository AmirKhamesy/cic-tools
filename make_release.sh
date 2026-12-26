#!/bin/sh
# builds every app, the menu and the installer and packs the USB stick files: ./make_release.sh 0.1.0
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
 # a second program, which draws
 [ -d "apps/$a/screen" ] || continue
 ./build/build.sh "$a/screen"
 cp "out/$a/screen/screen" shared/font/OFL.txt "$D/APPS/$a/"
done
# the menu runs whenever the stick is in; the tools only run once installed from it
for a in apps/*/; do : > "$D/APPS/$(basename "$a")/off"; done
./build/build.sh vercheck
./build/build.sh plugin
./build/build.sh menu
I=$D/APPS/install
U=$D/APPS/uninstall
mkdir -p "$I" "$U"
cp install/menu.sh "$I/run.sh"
cp install/install.sh install/uninstall.sh install/common.sh install/start.sh install/switch.sh install/open.sh install/CicTools.manifest install/CicTools.xml "$I/"
cp out/vercheck/vercheck out/plugin/CicTools.so out/menu/menu "$I/"
echo "$V" > "$I/version"
# uninstall without the menu, off until the owner deletes its off file
cp install/uninstall.sh "$U/run.sh"
cp install/common.sh "$U/"
: > "$U/off"
# install refuses when a file on the stick no longer matches these
python3 -I tools/sums.py "$D/APPS" > "$I/sums"
(cd dist && zip -qrX "cic-tools-$V.zip" "cic-tools-$V")
ls -l "$D.zip"
