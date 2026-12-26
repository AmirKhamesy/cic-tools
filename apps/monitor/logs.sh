#!/bin/ksh
# lists the finished logs for the CIC Tools page, of this CIC and of the USB stick: logs.sh ID
# lists them again when a stick comes or goes, until the page writes another id to WATCH
# first line: how many logs are not on the stick yet (- without a stick), a blank, words about the stick
# then a line for each log: name of its summary, a blank, title. The last line is a full stop
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
export PATH
R=${CICTOOLS_ROOT:-}
FROM=${0%/*}/logs
STICK=$R/fs/usb0
TO=$R/tmp/cictools-logs.txt
WATCH=$R/tmp/cictools-logs.watch
SUMS=$R/tmp/cictools-usb # the stick's summaries, so the page never has to wait for the stick
LOOK_EVERY=${LOOK_EVERY:-2}
LOOKS=300
MOST=30

# sets SIZE, empty when the file is not there
size() {
 set -- $(ls -l "$1" 2> /dev/null)
 SIZE=${5:-}
}

# sets NUMBER of log-0012.csv or log-0012-2026-12-24_2015.csv to 12 and LOG to log-0012
number() {
 LOG=${1##*/}
 LOG=${LOG%.csv}
 NUMBER=${LOG#log-}
 NUMBER=${NUMBER%%-*}
 LOG=log-$NUMBER
 while [ "${NUMBER#0}" != "$NUMBER" ]; do NUMBER=${NUMBER#0}; done
}

# sets TITLE from a summary, or from the number of the log
title() {
 began=-
 TITLE=
 [ -f "$1" ] && { read began; read TITLE; } < "$1"
 case "$began" in 2*) ;; *) TITLE="Log $NUMBER${TITLE:+: $TITLE}" ;; esac
}

# list WORDS [1]: WORDS about the stick, 1 = with the logs on it
list() {
 here=
 there=
 n=0
 for f in "$FROM"/log-*.csv; do
  [ -f "$f" ] && here="$f $here"
 done
 [ -n "${2:-}" ] && for f in "$STICK"/MONITOR-LOGS/log-*.csv; do
  case "$f" in *' '*) continue ;; esac
  [ -f "$f" ] && there="$f $there" && n=$((n + 1))
 done
 words=$1
 left=-
 [ -n "${2:-}" ] && left=$(ksh "${0%/*}/sync.sh" count)
 [ -n "${2:-}" ] && case $n in
 0) words="$words, no logs on it" ;;
 1) words="$words, 1 log on it" ;;
 *) words="$words, $n logs on it" ;;
 esac
 rm -f "$SUMS"-*.sum
 n=0
 {
  echo "${left:-0} $words"
  for f in $here; do
   [ $n -lt $MOST ] || break
   n=$((n + 1))
   number "$f"
   title "${f%.csv}.sum"
   echo "$LOG $TITLE"
  done
  for f in $there; do
   [ $n -lt $MOST ] || break
   number "$f"
   if [ -f "$FROM/$LOG.csv" ]; then # the same log is on this CIC too
    size "$f"
    theirs=$SIZE
    size "$FROM/$LOG.csv"
    [ "$SIZE" = "$theirs" ] && continue
   fi
   n=$((n + 1))
   [ -f "${f%.csv}.sum" ] && cp "${f%.csv}.sum" "$SUMS-$n.sum"
   title "$SUMS-$n.sum"
   echo "usb-$n USB: $TITLE"
  done
  echo .
 } > "$TO.$$" 2> /dev/null
 cp "$TO.$$" "$TO" # /tmp can not rename
 rm -f "$TO.$$"
}

# another page came up, or this one again
gone() {
 [ -n "$ID" ] || return 1
 now=
 [ -f "$WATCH" ] && read now < "$WATCH"
 [ "$now" != "$ID" ]
}

ID=${1:-}
gone && exit 0
# a log that was just stopped gets its final name within a second
n=0
while [ $n -lt 3 ]; do
 busy=
 for f in "$FROM"/*.part; do [ -f "$f" ] && busy=1; done
 [ -n "$busy" ] || break
 sleep 1
 n=$((n + 1))
done
list "Looking for a USB stick" # a slow stick does not hold up the logs of this CIC
was=
looks=0
while [ $looks -lt $LOOKS ]; do
 gone && exit 0
 stick=no
 [ -d "$STICK" ] && stick=yes
 if [ "$stick" != "$was" ]; then
  was=$stick
  if [ $stick = yes ]; then list "USB stick plugged in" 1; else list "No USB stick plugged in"; fi
 fi
 [ -n "$ID" ] || exit 0
 sleep $LOOK_EVERY
 looks=$((looks + 1))
done
