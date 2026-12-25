#!/bin/ksh
# copies the logs that are not on the stick yet, the CIC keeps its own: sync.sh
# only says how many that are: sync.sh count
# says how it goes in /tmp/cictools-sync.txt, the last line starts with a full stop
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
export PATH
R=${CICTOOLS_ROOT:-}
FROM=$R/mnt/hbdebug/cic-tools/apps/monitor/logs
STICK=$R/fs/usb0
TO=$STICK/MONITOR-LOGS
SAYS=$R/tmp/cictools-sync.txt
LOCK=$R/tmp/cictools-sync-lock

say() {
 echo "$*" > "$SAYS.new" && mv -f "$SAYS.new" "$SAYS"
}

finish() {
 say ".$*"
 exit 0
}

# sets SIZE, empty when the file is not there
size() {
 set -- $(ls -l "$1" 2> /dev/null)
 SIZE=${5:-}
}

# sets NAME to where a log goes, with its date, and HAS when the stick has it already. Another CIC can have used the same name, 1 = too often
find_name() {
 size "$1"
 want=$SIZE
 n=${1##*/}
 n=${n%.csv}
 began=-
 [ -f "${1%.csv}.sum" ] && read began < "${1%.csv}.sum"
 case "$began" in 2*) n=$n-$began ;; esac
 HAS=
 for more in "" -a -b -c -d -e -f -g; do
  NAME=$n$more.csv
  size "$TO/$NAME"
  [ -z "$SIZE" ] && return 0
  [ "$SIZE" = "$want" ] && { HAS=1; return 0; }
 done
 return 1
}

# sets TODO
count() {
 TODO=0
 for f in "$FROM"/*.csv; do
  [ -f "$f" ] || continue
  find_name "$f"
  [ -n "$HAS" ] || TODO=$((TODO + 1))
 done
}

# the summary goes next to its log, for the page of any CIC
copy_summary() {
 [ -f "$1" ] && [ ! -f "$2" ] || return 0
 cp "$1" "$TO/copying" 2> /dev/null && mv -f "$TO/copying" "$2"
}

if [ "${1:-}" = count ]; then
 count
 echo $TODO
 exit 0
fi
(set -C; : > "$LOCK") 2> /dev/null || exit 0
trap 'rm -f "$LOCK"' EXIT
[ -d "$STICK" ] || finish "Plug in a USB stick first"
# a log that was just stopped gets its final name within a second
n=0
while [ $n -lt 3 ]; do
 busy=
 for f in "$FROM"/*.part; do [ -f "$f" ] && busy=1; done
 [ -n "$busy" ] || break
 sleep 1
 n=$((n + 1))
done
total=0
for f in "$FROM"/*.csv; do
 [ -f "$f" ] && total=$((total + 1))
done
[ $total = 0 ] && finish "No logs yet"
new=0
[ -d "$TO" ] || mkdir "$TO" 2> /dev/null || finish "Can not write to the stick"
rm -f "$TO/copying" 2> /dev/null
count
for f in "$FROM"/*.csv; do
 [ -f "$f" ] || continue
 find_name "$f" || finish "Too many logs called $n on the stick"
 if [ -z "$HAS" ]; then
  say "Saving $((new + 1)) of $TODO"
  if cp "$f" "$TO/copying" 2> /dev/null && sync && cmp -s "$f" "$TO/copying" && mv -f "$TO/copying" "$TO/$NAME"; then
   sync
   new=$((new + 1))
  else
   rm -f "$TO/copying" 2> /dev/null
   [ -d "$TO" ] || finish "The stick was pulled out"
   finish "Stick full or not working"
  fi
 fi
 copy_summary "${f%.csv}.sum" "$TO/${NAME%.csv}.sum"
 [ -f "${f%.csv}.copied" ] || : > "${f%.csv}.copied"
done
sync
if [ $new = 0 ]; then finish "Nothing new, the stick has them all"
elif [ $new = 1 ]; then finish "1 log saved to USB"
else finish "$new logs saved to USB"
fi
