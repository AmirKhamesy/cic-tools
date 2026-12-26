#!/bin/sh
# runs the monitor on the Mac against a fake engine and a fake page
set -e
cd "$(dirname "$0")"
W=$(mktemp -d /tmp/mont.XXXX)
trap 'rm -rf "$W"' EXIT
FLAGS="-g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wno-incompatible-library-redeclaration -Wno-incompatible-pointer-types"
clang $FLAGS -o "$W/test" test.c &
clang $FLAGS -DTICK_US=10000 -o "$W/test-slow" test.c # waits as long as in the car
wait $!
ASAN_OPTIONS=detect_leaks=0 python3 -I test.py "$W/test" "$W/test-slow"
