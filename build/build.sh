#!/bin/sh
# builds one app (apps/NAME/main.c, for screen apps/monitor/screen/main.c), install tool (install/NAME.c) or the HMI plugin (install/plugin.c, as CicTools.so) for the CIC (QNX 6.3, SH4) with GCC 14 in Docker: ./build/build.sh volume
set -e
cd "$(dirname "$0")/.."
A=${1:?usage: ./build/build.sh NAME}
S=apps/$A/main.c
[ "$A" = screen ] && S=apps/monitor/screen/main.c
[ -f "$S" ] || S=install/$A.c
[ -f "$S" ] || { echo "no apps/$A/main.c or install/$A.c"; exit 1; }
OUT=$A
[ "$A" = plugin ] && OUT=CicTools.so
docker image inspect cic-sh4 >/dev/null 2>&1 || docker build --platform linux/amd64 -t cic-sh4 build
docker run --rm --platform linux/amd64 -v "$PWD:/n" -w /n -e A="$A" -e S="$S" -e OUT="$OUT" cic-sh4 sh -ec '
CC=sh4-linux-gnu-gcc; O=out/$A; mkdir -p $O/stubs
$CC --version | head -1 | grep -q " 1[4-9]\." || { echo "need GCC 14 or newer"; exit 1; }
$CC -shared -nostdlib -fno-builtin -fPIC -DLIBC -Wl,-soname,libc.so.2 -Wl,--hash-style=sysv -o $O/stubs/libc.so.2 build/stubs.c
$CC -shared -nostdlib -fno-builtin -fPIC -DLIBGF -Wl,-soname,libgf.so.1 -Wl,--hash-style=sysv -o $O/stubs/libgf.so.1 build/stubs.c
$CC -shared -nostdlib -fno-builtin -fPIC -DLIBSOCKET -Wl,-soname,libsocket.so.2 -Wl,--hash-style=sysv -o $O/stubs/libsocket.so.2 build/stubs.c
CF="-m4 -ml -mdiv=call-div1 -O2 -fno-builtin -fno-stack-protector -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions -Wall"
LF="-Wl,--hash-style=sysv -Wl,-z,norelro -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=0x1000 -Wl,--no-warn-rwx-segments"
if [ "$A" = plugin ]; then
 $CC $CF -fPIC -fno-strict-aliasing -c $S -o $O/main.o
 $CC -m4 -ml -shared -nostdlib -o $O/$OUT $O/main.o $O/stubs/libc.so.2 -Wl,-soname,$OUT -Wl,-init,on_load -Wl,-z,text -Wl,-z,nocombreloc -Wl,--no-undefined $LF
else
 LIBS=$O/stubs/libgf.so.1
 [ "$A" = monitor ] && LIBS=$O/stubs/libsocket.so.2
 $CC $CF -fno-pic -fno-pie -c build/start.S -o $O/start.o
 $CC $CF -fno-pic -fno-pie -c $S -o $O/main.o
 $CC -m4 -ml -nostdlib -no-pie -o $O/$OUT $O/start.o $O/main.o $LIBS $O/stubs/libc.so.2 -lgcc \
    -Wl,--dynamic-linker=/usr/lib/ldqnx.so.2 -Wl,-z,now -Wl,-Ttext-segment=0x08040000 -Wl,-e,_start $LF 2>&1 | grep -v "GNU-stack\|deprecated" || true
fi
sh4-linux-gnu-strip $O/$OUT
python3 tools/fixelf.py $O/$OUT
'
[ "$A" = plugin ] && python3 -I tools/check_plugin.py "out/$A/$OUT"
ls -l "out/$A/$OUT"
