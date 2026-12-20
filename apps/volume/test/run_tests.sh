#!/bin/sh
# runs the volume app on the Mac against a fake screen and a fake audio program
set -e
cd "$(dirname "$0")"
W=$(mktemp -d /tmp/vbt.XXXX); cp fakeas.py "$W/"
clang -g -fsanitize=address,undefined -Wall -fno-builtin -Wno-incompatible-library-redeclaration -Wno-deprecated-declarations -o "$W/vb" ../main.c mock.c
cd "$W"; export ASAN_OPTIONS=detect_leaks=0
for k in a b c d e; do mkdir $k; python3 fakeas.py $k/as; done; python3 fakeas.py c/as wrong; python3 fakeas.py e/as near
run() { k=$1; t=$2; shift 2; (env "$@" FAKEAS=$k/as ./vb $k.log $k.own $k 2>$k.err & p=$!; sleep $t; kill $p; wait $p); }
run a 7 X=1 & run b 6 TAKE=1 & run c 4 X=1 & run d 2 X=1 & run e 2 X=1 & wait
ok=1
check() { if grep -q "$2" $1.log && grep -q "bad=0" $1.err && grep -q "device reads 0" $1.err; then echo "ok   $3"; else echo "FAIL $3"; ok=0; fi; }
check a "volume 9" "follows the volume"
check b "letting go" "moves away when its layer is taken"
check c "another version" "refuses another software version"
check d "0 s volume 18" "shows the volume right after boot"
check e "searched 1 areas, 256 KB" "finds it quickly in the usual place"
grep -c searched e.log | grep -qx 1 || { echo "FAIL searched everything anyway"; ok=0; }
grep -q "volume" c.log && grep "s volume [0-9]" c.log && { echo "FAIL wrong version showed a number"; ok=0; }
rm -rf "$W"; [ $ok = 1 ]
