#!/bin/ksh
# shows the menu while the stick is in and runs what is picked
. "$APP/common.sh"
# the CIC's /tmp holds no folders, so these are files side by side
T=${CICTOOLS_MENU_FILES:-/tmp/cictools-menu}
POLL=${MENU_POLL:-1}
KNOWN=0
OTHER=1

# what the menu shows, one fact per line
facts() {
 {
  v=
  [ -f "$APP/version" ] && read v < "$APP/version"
  echo "stick $v"
  v=
  [ -f "$BASE/version" ] && read v < "$BASE/version"
  echo "installed $v"
  [ -d "$BASE" ] && { [ -z "$v" ] || [ -f "$BASE/updating" ]; } && echo "half"
  [ -f "$STATE/held" ] && echo "held"
  if [ -f "$PLUGIN_RAN" ]; then echo "boot started"
  elif [ -f "$PLUGIN_LOADED" ]; then echo "boot loaded"
  elif [ -f "$INSTALLED_NOW" ]; then echo "boot pending"
  else echo "boot not"
  fi
  case "$(codingtool get gHMI fREMOTE_HMI 2>&1)" in
  *vNICHT_AKTIV*) echo "coding off" ;;
  *vAKTIV*) echo "coding on" ;;
  *) echo "coding unknown" ;;
  esac
  "$APP/vercheck" "$R"/proc/[0-9]*
  case $? in
  $KNOWN) echo "software known" ;;
  $OTHER) echo "software other" ;;
  *) echo "software none" ;;
  esac
  for d in "$USB/APPS"/*; do
   n=${d##*/}
   case "$n" in install | uninstall) continue ;; esac
   [ -f "$d/run.sh" ] || continue
   i=0
   [ -f "$BASE/apps/$n/run.sh" ] && i=1
   echo "app $n $i"
  done
  echo "usb $USB"
  echo "log $LOG"
 } > "$T.facts"
}

# install or uninstall, run here so it finishes even if the menu stops
run() {
 wait $saver
 read what apps < "$T.do"
 rm -f "$T.go" "$T.do"
 case "$what" in
 install)
  if [ -n "$apps" ]; then CICTOOLS_APPS="$apps" ksh "$APP/install.sh"; else log "REFUSED: no apps picked"; false; fi
  ;;
 uninstall) ksh "$APP/uninstall.sh" ;;
 *) false ;;
 esac
 rc=$?
 facts
 echo $rc > "$T.done"
 flush
}

# the monitor's logs that are not on the stick yet
save_logs() {
 sloginfo 2> /dev/null | grep "EIDE temperature" > "$APP/disk-temperature.txt" # the CIC notes it now and then, 530 is 53 degrees
 [ -f "$USB/APPS/monitor/sync.sh" ] && [ -d "$BASE/apps/monitor/logs" ] || return 0
 ksh "$USB/APPS/monitor/sync.sh"
 said=
 [ -f "$R/tmp/cictools-sync.txt" ] && read said < "$R/tmp/cictools-sync.txt"
 log "monitor logs: ${said#.}"
}

# the last boot log and what the volume bar, the monitor and the code reader say, to read on a computer
[ -f "$BASE/boot.txt" ] && cp "$BASE/boot.txt" "$APP/boot.txt"
[ -f "$R/tmp/volume.log" ] && cp "$R/tmp/volume.log" "$APP/volume-log.txt"
for f in txt want list log; do
 [ -f "$R/tmp/cictools-monitor.$f" ] && cp "$R/tmp/cictools-monitor.$f" "$APP/monitor-$f.txt"
done
[ -f "$R/tmp/cictools-codes.txt" ] && cp "$R/tmp/cictools-codes.txt" "$APP/codes.txt"
[ -f "$R/tmp/cictools-codes.log" ] && cp "$R/tmp/cictools-codes.log" "$APP/codes-log.txt"
[ -f "$BASE/apps/codes/ended.txt" ] && cp "$BASE/apps/codes/ended.txt" "$APP/codes-ended.txt"
[ -f "$R/tmp/cictools-screen.log" ] && cp "$R/tmp/cictools-screen.log" "$APP/screen-log.txt"
for n in 1 2 3; do
 [ -f "$BASE/apps/monitor/ended-$n.txt" ] && cp "$BASE/apps/monitor/ended-$n.txt" "$APP/monitor-ended-$n.txt"
done
[ -f "$BASE/apps/monitor/last.txt" ] && cp "$BASE/apps/monitor/last.txt" "$APP/monitor-last.txt"
for f in PidinWDWarning.log PidinRESET.log SystemLoad.log CicHighEceUsaSecond.wdog; do # what ran when the CIC restarted itself
 [ -f "$R/mnt/hbdebug/core/$f" ] && cp "$R/mnt/hbdebug/core/$f" "$APP/$f"
done
ls -l "$R/mnt/hbdebug/core" > "$APP/crash-files.txt" 2>&1 # screen.N.core: a memory fault in the monitor. HmiMain.N.core: the iDrive itself
# the launcher and the CIC Tools page can both start it
[ -f "$T.pid" ] && kill -0 "$(cat "$T.pid")" 2> /dev/null && exit 0
rm -f "$T" "$T".*
echo $$ > "$T.pid"
save_logs &
saver=$!
facts
cp "$APP/menu" "$T" && chmod 755 "$T" || exit 1
"$T" "$T" "$APP/menu.txt" "$R"/proc/[0-9]* < /dev/null &
menu=$!
while kill -0 $menu 2> /dev/null; do
 [ -f "$T.go" ] && run
 sleep $POLL
done
[ -f "$T.go" ] && run
wait $saver
rm -f "$T" "$T".*
flush
