#!/bin/sh
# runs the volume app on the Mac against a fake screen and a fake audio program
set -e
cd "$(dirname "$0")"
W=$(mktemp -d /tmp/vbt.XXXX); cp fakeas.py "$W/"
clang -g -fsanitize=address,undefined -Wall -fno-builtin -Wno-incompatible-library-redeclaration -Wno-deprecated-declarations -o "$W/vb" ../main.c mock.c
clang -g -fsanitize=address,undefined -Wall -fno-builtin -Wno-incompatible-library-redeclaration -Wno-deprecated-declarations -o "$W/look" look.c mock.c
cd "$W"; export ASAN_OPTIONS=detect_leaks=0
for k in a b c d e f g h i j k l m n o; do mkdir $k; python3 fakeas.py $k/as; done; python3 fakeas.py c/as wrong; python3 fakeas.py e/as muted
run() { k=$1; t=$2; shift 2; (env "$@" FAKEAS=$k/as ./vb $k.log $k.own $k 2>$k.err & p=$!; sleep $t; kill $p; wait $p); }
run a 7 X=1 & run b 6 TAKE=4 & run c 4 X=1 & run d 2 X=1 & run e 2 X=1 & run f 4 MUTE=1 &
run g 6 STILL=1 & run h 10 ONCE=6 & run i 9 MUTE=6 & run j 8 STILL=1 TAKE=5 & run k 6 LOST=1 &
run l 4 MODERN=0 & run m 8 STILL=1 MODERN=2 BACK=5 & run n 4 MODERN=0 NOKEY=1 & run o 13 STILL=1 MODERN=7 & wait
ok=1
clean() { grep -q "bad=0" $1.err && grep -q "device reads 0" $1.err; }
check() { if grep -q "$2" $1.log && clean $1; then echo "ok   $3"; else echo "FAIL $3"; ok=0; fi; }
in_order() { k=$1; what=$2; shift 2; n=0
  for p; do n=$(awk -v n=$n -v p="$p" 'NR > n && $0 ~ p { print NR; exit }' $k.log); [ -n "$n" ] || break; done
  if [ -n "$n" ] && clean $k; then echo "ok   $what"; else echo "FAIL $what"; ok=0; fi; }
check a "volume 9" "follows the volume"
check b "letting go" "moves away when its layer is taken"
check c "another version" "refuses another software version"
check d "0 s volume 18" "shows the volume right after boot"
check e "0 s volume 18 muted" "shows when the sound is muted"
check f "s volume 1$" "shows 1 after mute and VOL +"
in_order g "hides 3 s after the last change" "0 s volume 18" "  [34] s bar hidden"
in_order h "shows again on a volume change" "bar hidden" "s volume 30" "bar shown" "bar hidden"
in_order i "shows on a mute change" "bar hidden" "volume 18 muted" "bar shown"
in_order j "lets go of its layer when taken while hidden" "bar hidden" "letting go" "layer 5: placed hidden"
grep -q "bar shown" g.log j.log && { echo "FAIL showed again with nothing changed"; ok=0; }
first() { grep -n "$2" $1.log | head -1 | cut -d: -f1; }
f=$(first d "volume setting at"); o=$(first d "layer 7: placed")
if [ -n "$f" ] && [ -n "$o" ] && [ "$f" -lt "$o" ]; then echo "ok   switches the layer on only after finding the volume"; else echo "FAIL layer on before the volume was found"; ok=0; fi
check k "s volume 33" "goes off when the volume setting moves, back once found"
check l "s volume 23" "starts with the modern bar"
in_order m "switches the bar while it runs and shows it" "modern bar" "layer 7: placed shown" "small bar" "layer 7: placed shown"
in_order n "goes on with square corners when clear ones are refused" "going on without" "layer 7: placed shown, rc=0"
in_order o "shows the new bar when the old one was hidden" "bar hidden" "modern bar" "layer 7: placed shown" "bar hidden"
grep -q "on:00100000" m.err || { echo "FAIL left a layer on after switching"; ok=0; }
./look 2>look.err || ok=0
grep -q "bad=0" look.err || { echo "FAIL drawing went off the picture"; ok=0; }
grep -q "volume" c.log && grep "s volume [0-9]" c.log && { echo "FAIL wrong version showed a number"; ok=0; }
grep "layer [0-9]: placed" c.log && { echo "FAIL wrong version switched a layer on"; ok=0; }
rm -rf "$W"; [ $ok = 1 ]
