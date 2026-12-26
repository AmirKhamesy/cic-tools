#!/bin/sh
# checks the screen program on the Mac: the pictures and the knob, then the whole program with a fake CIC
# PICTURES=FOLDER keeps the pictures, LOGS=FILE also draws a real log
cd "$(dirname "$0")" || exit 1
W=$(mktemp -d /tmp/sXXXX) # short, the fake CICs are in it too
[ -n "${KEEP:-}" ] || trap 'rm -rf "$W"' EXIT
export ASAN_OPTIONS=detect_leaks=0
build() {
 clang -g -O1 -fsanitize=address,undefined -Wall -fno-builtin -Wno-incompatible-library-redeclaration -DSTEADY_CLOCK=6 "$@"
}
mkdir "$W/pictures"
build -o "$W/look" look_test.c &
build -include ../../../../shared/test/mock.h -c -o "$W/main.o" ../main.c &
clang -g -O1 -Wall -c -o "$W/mock.o" ../../../../shared/test/mock.c &
wait
clang -fsanitize=address,undefined -o "$W/screen" "$W/main.o" "$W/mock.o" || exit 1
for part in gauges settings graphs; do
 ("$W/look" $part "$W/pictures" > "$W/$part.out" 2>&1 || echo "FAIL $part") > "$W/$part.end" &
done
(python3 program_test.py "$W/screen" "$W" > "$W/program.out" 2>&1 || echo "FAIL program") > "$W/program.end" &
wait
cat "$W"/*.out "$W"/*.end
[ -n "${PICTURES:-}" ] && python3 ../../../../shared/test/pictures.py "$W/pictures" "$PICTURES"
! grep -q "^FAIL" "$W"/*.out "$W"/*.end
