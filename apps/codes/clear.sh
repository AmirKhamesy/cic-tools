#!/bin/ksh
# clears the fault codes of these modules and reads them again: clear.sh AA [BB..]
# what is cleared goes to the hard disk first, one file for each time. save.sh takes them to USB
D=${0%/*}
. "$D/reader.sh"
SAVED=$D/saved
MOST=50
[ $# -gt 0 ] || exit 2
begin
[ -d "$SAVED" ] || mkdir "$SAVED"

# the oldest go when they are on USB already
n=0
for f in "$SAVED"/cleared*.txt; do n=$((n + 1)); done
for f in "$SAVED"/cleared*.txt; do
 [ $n -gt $MOST ] || break
 [ -f "$f.copied" ] && rm -f "$f" "$f.copied"
 n=$((n - 1))
done

when=
[ -f "$R/tmp/cictools-monitor.clock" ] && when=$(cat "$R/tmp/cictools-monitor.clock")
case "$when" in
2???-??-??\ ??:??*)
 clock=${when#* }
 name=cleared-${when%% *}_${clock%%:*}${clock#*:}
 ;;
*) name=cleared ;;
esac
n=1
file=$name.txt
while [ -f "$SAVED/$file" ]; do
 n=$((n + 1))
 file=$name-$n.txt
done
codes clear "$SAVED/$file" "$@"
