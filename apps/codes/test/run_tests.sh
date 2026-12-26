#!/bin/sh
# runs the code reader on the Mac against made up cars
set -e
cd "$(dirname "$0")"
W=$(mktemp -d /tmp/cdt.XXXX)
trap 'rm -rf "$W"' EXIT
sh read_test.sh "$W"
clang -g -fsanitize=address,undefined -Wall -Wno-incompatible-library-redeclaration -Wno-incompatible-pointer-types -o "$W/codes_test" codes_test.c
ASAN_OPTIONS=detect_leaks=0 python3 -I codes_test.py "$W/codes_test"
