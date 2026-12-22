#!/bin/sh
# builds vercheck for the Mac with a fake /proc and checks its answers
set -u
cd "$(dirname "$0")"
W=$1/vc
mkdir -p "$W"
clang -g -fsanitize=address,undefined -Wall -fno-builtin -Wno-incompatible-library-redeclaration -o "$W/vercheck" ../vercheck.c vercheck_mock.c || exit 1
# fake address spaces: DIR CODE_SIZE [NAME]
fake() {
 mkdir -p "$W/$1"
 python3 -I -c "import struct,sys; f=open(sys.argv[1],'wb'); f.seek(0x8040000); f.write(struct.pack('<I',0x464c457f)); f.seek(0x8040084); f.write(struct.pack('<I',int(sys.argv[2],16))); f.seek(0x804009c); f.write(struct.pack('<I',0x84a7444))" "$W/$1/as" "$2"
 [ -n "${3:-}" ] && echo "$3" > "$W/$1/name"
 return 0
}
fake 14 466444 usr/HBproject/CicHighEceUsaRoot
fake 15 466000 usr/HBproject/CicHighEceUsaRoot
fake 16 466444 usr/bin/layermanager
fake 17 466444
fake 18 466000
mkdir -p "$W/19"
FAILS=0
expect() {
 want=$1
 shift
 (cd "$W" && ASAN_OPTIONS=detect_leaks=0 ./vercheck "$@")
 got=$?
 if [ $got = $want ]; then echo "ok   vercheck $* -> $want"; else echo "FAIL vercheck $* -> $got, wanted $want"; FAILS=$((FAILS + 1)); fi
}
expect 0 14
expect 1 15
expect 2 16
expect 0 17
expect 2 18
expect 2 19
expect 2
expect 0 15 16 14
expect 1 19 15
expect 2 /a/path/that/is/much/too/long/to/be/a/proc/entry/at/all/really
[ $FAILS = 0 ]
