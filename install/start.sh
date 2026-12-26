#!/bin/ksh
# run by the plugin at boot, starts the installed apps once the iDrive has settled
# two unfinished starts or a crash report hold the apps off until install runs again
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
export PATH
R=${CICTOOLS_ROOT:-}
BASE=$R/mnt/hbdebug/cic-tools
STATE=$BASE/state
LOG=$BASE/boot.txt
CORES=$R/mnt/hbdebug/core
STICK_OFF=$R/fs/usb0/cic-tools-off
HMI_WAIT=${HMI_WAIT:-120}
SETTLE=${SETTLE:-30}
GOOD_AFTER=${GOOD_AFTER:-60}
POLL=5
LOG_MAX=32768
PAGE_TRIES=3
NO_TRIES_LEFT=x
KNOWN=0

rotate_log() {
 set -- $(ls -l "$LOG" 2>/dev/null)
 case "$5" in '' | *[!0-9]*) return 0 ;; esac
 [ "$5" -gt $LOG_MAX ] && mv -f "$LOG" "$BASE/boot.old"
 return 0
}

count_boot() {
 BOOT=0
 [ -f "$STATE/boots" ] && read BOOT < "$STATE/boots"
 case "$BOOT" in '' | *[!0-9]*) BOOT=0 ;; esac
 BOOT=$((BOOT + 1))
 echo $BOOT > "$STATE/boots"
}

say() {
 echo "boot $BOOT: $*"
 sync
}

hold() {
 : > "$STATE/held"
 rm -f "$STATE/starting" "$STATE/retry"
 say "held off: $1. Run install again to start again"
 exit 0
}

hmi_up() {
 pidin -f n 2>/dev/null | grep HmiMain > /dev/null
}

# the monitor and the fault codes start long after the boot, a crash of theirs is no reason to hold the other apps off
cores() {
 for f in "$CORES"/*; do
  [ -f "$f" ] || continue
  case "${f##*/}" in screen.* | monitor.* | codes.*) ;; *) echo "${f##*/}" ;; esac
 done
}

switched_off() {
 [ -f "$BASE/off" ] && { say "switched off on the hard disk, nothing started"; return 0; }
 [ -f "$BASE/updating" ] && { say "an update did not finish, nothing started. Run install again"; return 0; }
 [ -f "$STATE/held" ] && { say "held off after starts that did not finish. Run install again to start again"; return 0; }
 [ -f "$STICK_OFF" ] && { say "switched off by the stick, nothing started"; return 0; }
 return 1
}

check_last_start() {
 [ -f "$STATE/starting" ] || return 0
 [ "$(cores)" = "$(cat "$STATE/cores" 2>/dev/null)" ] || hold "the iDrive wrote a crash report during the last start"
 [ -f "$STATE/retry" ] && hold "the last two starts did not finish"
 : > "$STATE/retry"
 say "the last start did not finish, trying once more"
}

# the plugin uses up a try at every start
refill_page_tries() {
 left=
 [ -f "$STATE/menu" ] && read left < "$STATE/menu"
 if [ "$left" = $NO_TRIES_LEFT ]; then
  say "the CIC Tools page is held off after starts that did not finish. Run install again to show it"
 else
  echo $PAGE_TRIES > "$STATE/menu"
 fi
}

wait_for_hmi() {
 waited=0
 until hmi_up; do
  [ $waited -ge $HMI_WAIT ] && return 1
  sleep $POLL
  waited=$((waited + POLL))
 done
 sleep $SETTLE
}

start_apps() {
 for d in "$BASE"/apps/*; do
  [ -f "$d/run.sh" ] || continue
  n=${d##*/}
  if [ -f "$d/off" ]; then say "skip $n"; continue; fi
  USB=$BASE APP=$d ksh "$d/run.sh" < /dev/null > "$d/out.txt" 2>&1
  say "started $n, exit $?"
 done
}

[ -d "$STATE" ] || exit 0
rotate_log
exec >> "$LOG" 2>&1
count_boot
wait_for_hmi || { say "the iDrive was not up after $HMI_WAIT s, nothing started"; exit 0; }
switched_off && exit 0
"$BASE/vercheck" "$R"/proc/[0-9]*
rc=$?
[ $rc = $KNOWN ] || { say "software not known (vercheck $rc), nothing started"; exit 0; }
check_last_start
cores > "$STATE/cores"
: > "$STATE/starting"
sync
start_apps
sleep $GOOD_AFTER
hmi_up || { say "the iDrive went down after the start, counted as a start that did not finish"; exit 0; }
[ "$(cores)" = "$(cat "$STATE/cores")" ] || hold "the iDrive wrote a crash report after the start"
rm -f "$STATE/starting" "$STATE/retry"
refill_page_tries
say "running fine"
