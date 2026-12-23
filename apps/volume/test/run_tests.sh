#!/bin/sh
# runs the volume app on the Mac against a fake screen and a fake audio program
set -e
cd "$(dirname "$0")"
W=$(mktemp -d /tmp/vbt.XXXX); cp fakeas.py "$W/"
clang -g -fsanitize=address,undefined -Wall -fno-builtin -Wno-incompatible-library-redeclaration -Wno-deprecated-declarations -o "$W/vb" ../main.c mock.c
clang -g -fsanitize=address,undefined -Wall -fno-builtin -Wno-incompatible-library-redeclaration -Wno-deprecated-declarations -o "$W/look" look.c mock.c
cd "$W"; export ASAN_OPTIONS=detect_leaks=0
for k in a b c d e f g; do mkdir $k; python3 fakeas.py $k/as; done; python3 fakeas.py c/as wrong; python3 fakeas.py e/as muted
run() { k=$1; t=$2; shift 2; (env "$@" FAKEAS=$k/as ./vb $k.log $k.own $k 2>$k.err & p=$!; sleep $t; kill $p; wait $p); }
run a 7 X=1 & run b 6 TAKE=1 & run c 4 X=1 & run d 2 X=1 & run e 2 X=1 & run f 4 MUTE=1 & run g 6 LOST=1 & wait
ok=1
check() { if grep -q "$2" $1.log && grep -q "bad=0" $1.err && grep -q "device reads 0" $1.err; then echo "ok   $3"; else echo "FAIL $3"; ok=0; fi; }
check a "volume 9" "follows the volume"
check b "letting go" "moves away when its layer is taken"
check c "another version" "refuses another software version"
check d "0 s volume 18" "shows the volume right after boot"
check e "0 s volume 18 muted" "shows when the sound is muted"
check f "s volume 1$" "shows 1 after mute and VOL +"
first() { grep -n "$2" $1.log | head -1 | cut -d: -f1; }
f=$(first d "volume setting at"); o=$(first d "layer 7: on")
if [ -n "$f" ] && [ -n "$o" ] && [ "$f" -lt "$o" ]; then echo "ok   switches the layer on only after finding the volume"; else echo "FAIL layer on before the volume was found"; ok=0; fi
check g "s volume 33" "goes off when the volume setting moves, back once found"
./look 2>look.err || ok=0
grep -q "bad=0" look.err || { echo "FAIL drawing went off the picture"; ok=0; }
grep -q "volume" c.log && grep "s volume [0-9]" c.log && { echo "FAIL wrong version showed a number"; ok=0; }
grep "layer [0-9]: on" c.log && { echo "FAIL wrong version switched a layer on"; ok=0; }
rm -rf "$W"; [ $ok = 1 ]
