#!/bin/ksh
# turns an installed app on or off, or picks its look, now and at every later start: switch.sh NAME on|off|modern|classic
R=${CICTOOLS_ROOT:-}
BASE=$R/mnt/hbdebug/cic-tools
T=$R/tmp/$1
D=$BASE/apps/$1
LOCK=$R/tmp/cictools-switch
[ -n "$1" ] && [ -f "$D/run.sh" ] || exit 1
case "$2" in
on) rm -f "$D/off" ;;
off) : > "$D/off" ;;
modern) : > "$D/modern"; : > "$T.modern"; sync; exit 0 ;;
classic) rm -f "$D/modern" "$T.modern"; sync; exit 0 ;;
*) exit 1 ;;
esac
sync

# one at a time, the last choice wins
n=0
until (set -C; : > "$LOCK") 2>/dev/null; do
 [ $n -ge 40 ] && exit 1
 sleep 1
 n=$((n + 1))
done
trap 'rm -f "$LOCK"' EXIT

if [ -f "$D/off" ]; then
 [ -f "$T.pid" ] || exit 0
 kill "$(cat "$T.pid")"
 n=0
 while [ -f "$T.pid" ] && [ $n -lt 5 ]; do sleep 1; n=$((n + 1)); done
 [ -f "$T.pid" ] || rm -f "$T.log"
elif [ ! -f "$T.pid" ]; then
 rm -f "$T.log"
 USB=$BASE APP=$D ksh "$D/run.sh" < /dev/null > "$D/out.txt" 2>&1
fi
