#!/bin/sh
# builds the HMI plugin for the Mac with the CIC's calls faked and checks what it does
set -u
cd "$(dirname "$0")"
W=$1/pt
mkdir -p "$W"
clang -g -fsanitize=address,undefined -Wall -Wno-unused-parameter -o "$W/plugin_test" plugin_test.c || exit 1
FAILS=0
python3 -I page_test.py ../CicTools.xml ../plugin.c || FAILS=1
for c in layout start no-script no-null no-mark page monitor logs codes no-apps clock saved last-try no-tries held no-tries-file no-sync no-function; do
 ASAN_OPTIONS=detect_leaks=0 "$W/plugin_test" $c || FAILS=$((FAILS + 1))
done
[ $FAILS = 0 ]
