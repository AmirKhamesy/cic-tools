#!/bin/ksh
# reads the engine's live values for the CIC Tools page, until the page is left: read.sh ID ROWS
# Record log writes to the logs folder next to this script, on the hard disk. A finished log ends in .csv
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
LD_LIBRARY_PATH=/usr/lib:/lib:/lib/dll:/proc/boot
export PATH LD_LIBRARY_PATH
cd /
D=${0%/*}/logs
T=${CICTOOLS_ROOT:-}/tmp/cictools-monitor
MAX_LOGS=20
[ -d "$D" ] || mkdir "$D"

# the next number is one more than the highest. When all places are taken the oldest log that is on a stick already goes
logs=0
last=0
oldest=
for f in "$D"/log-*.csv "$D"/log-*.part; do
 [ -f "$f" ] || continue
 logs=$((logs + 1))
 n=${f##*/log-}
 n=${n%.*}
 while [ "${n#0}" != "$n" ]; do n=${n#0}; done
 case "$n" in '' | *[!0-9]*) continue ;; esac
 [ "$n" -gt $last ] && last=$n
 [ -z "$oldest" ] && [ -f "${f%.*}.copied" ] && oldest=${f%.*}
done
if [ $logs -ge $MAX_LOGS ] && [ -n "$oldest" ]; then
 rm -f "$oldest.csv" "$oldest.sum" "$oldest.copied"
 logs=$((logs - 1))
fi
L=
if [ $logs -lt $MAX_LOGS ]; then
 n=000$((last + 1))
 while [ ${#n} -gt 4 ] && [ "${n#0}" != "$n" ]; do n=${n#0}; done
 L=$D/log-$n
fi
"${0%/*}/monitor" $T.txt $T.want $T.log "$1" "${2:-}" "${L:+$L.part}" "${L:+$L.sum}" $T.clock
[ -n "$L" ] && [ -f "$L.part" ] && mv "$L.part" "$L.csv" && sync
exit 0
