#!/bin/sh
# runs the monitor on the Mac against a fake engine and a fake page
set -e
cd "$(dirname "$0")"
W=$(mktemp -d /tmp/mont.XXXX)
trap 'rm -rf "$W"' EXIT
clang -g -fsanitize=address,undefined -Wall -Wno-incompatible-library-redeclaration -Wno-incompatible-pointer-types -o "$W/test" test.c
ASAN_OPTIONS=detect_leaks=0 python3 -I test.py "$W/test"
