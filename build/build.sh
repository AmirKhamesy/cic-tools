#!/bin/sh
# builds one app (apps/NAME/main.c) or install tool (install/NAME.c) for the CIC (QNX 6.3, SH4) with GCC 14 in Docker: ./build/build.sh volume
set -e
cd "$(dirname "$0")/.."
A=${1:?usage: ./build/build.sh NAME}
S=apps/$A/main.c
[ -f "$S" ] || S=install/$A.c
[ -f "$S" ] || { echo "no apps/$A/main.c or install/$A.c"; exit 1; }
docker image inspect cic-sh4 >/dev/null 2>&1 || docker build --platform linux/amd64 -t cic-sh4 build
docker run --rm --platform linux/amd64 -v "$PWD:/n" -w /n -e A="$A" -e S="$S" cic-sh4 sh -ec '
CC=sh4-linux-gnu-gcc; O=out/$A; mkdir -p $O/stubs
$CC --version | head -1 | grep -q " 1[4-9]\." || { echo "need GCC 14 or newer"; exit 1; }
$CC -shared -nostdlib -fno-builtin -fPIC -DLIBC -Wl,-soname,libc.so.2 -Wl,--hash-style=sysv -o $O/stubs/libc.so.2 build/stubs.c
$CC -shared -nostdlib -fno-builtin -fPIC -DLIBGF -Wl,-soname,libgf.so.1 -Wl,--hash-style=sysv -o $O/stubs/libgf.so.1 build/stubs.c
CF="-m4 -ml -mdiv=call-div1 -O2 -fno-pic -fno-pie -fno-builtin -fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions -Wall"
$CC $CF -c build/start.S -o $O/start.o
$CC $CF -c $S -o $O/main.o
$CC -m4 -ml -nostdlib -no-pie -o $O/$A $O/start.o $O/main.o $O/stubs/libgf.so.1 $O/stubs/libc.so.2 -lgcc \
   -Wl,--dynamic-linker=/usr/lib/ldqnx.so.2 -Wl,-z,now -Wl,--hash-style=sysv -Wl,-z,norelro \
   -Wl,-Ttext-segment=0x08040000 -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=0x1000 -Wl,-e,_start \
   -Wl,--no-warn-rwx-segments 2>&1 | grep -v "GNU-stack\|deprecated" || true
sh4-linux-gnu-strip $O/$A
python3 tools/fixelf.py $O/$A
'
ls -l "out/$A/$A"
