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
   [ -d "$BASE/apps/$n" ] && i=1
   echo "app $n $i"
  done
  [ "${CICTOOLS_OPEN:-}" = logs ] && echo "only logs"
  for d in "$USB"/MONITOR-LOGS/*.csv "$BASE"/apps/monitor/logs/*.csv; do
   [ -f "$d" ] && { echo "logs"; break; }
  done
  echo "usb $USB"
  echo "log $LOG"
 } > "$T.facts"
}

# install, uninstall or list the logs, run here so it finishes even if the menu stops
run() {
 wait $saver
 read what apps < "$T.do"
 rm -f "$T.go" "$T.do"
 if [ "$what" = logs ]; then
  for d in "$USB"/MONITOR-LOGS/log-*.csv; do
   [ -f "$d" ] && echo "${d##*/}"
  done > "$T.logs"
  echo 0 > "$T.done"
  return
 fi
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
 [ -f "$USB/APPS/monitor/sync.sh" ] && [ -d "$BASE/apps/monitor/logs" ] || return 0
 ksh "$USB/APPS/monitor/sync.sh"
 said=
 [ -f "$R/tmp/cictools-sync.txt" ] && read said < "$R/tmp/cictools-sync.txt"
 log "monitor logs: ${said#.}"
}

# the last boot log, volume bar log and monitor log, to read on a computer
[ -f "$BASE/boot.txt" ] && cp "$BASE/boot.txt" "$APP/boot.txt"
[ -f "$R/tmp/volume.log" ] && cp "$R/tmp/volume.log" "$APP/volume-log.txt"
for f in txt want log; do
 [ -f "$R/tmp/cictools-monitor.$f" ] && cp "$R/tmp/cictools-monitor.$f" "$APP/monitor-$f.txt"
done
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
