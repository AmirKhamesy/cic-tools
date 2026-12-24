#!/bin/ksh
# shows the cic-tools menu on the iDrive screen while the stick is in and runs what is picked in it
. "$APP/common.sh"
# the CIC's /tmp holds no folders, so these are files side by side
T=${CICTOOLS_MENU_FILES:-/tmp/cictools-menu}
POLL=${MENU_POLL:-1}
KNOWN=0
OTHER=1

# what the menu shows, one fact per line; the menu only reads it at the start and after done is there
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
  echo "usb $USB"
  echo "log $LOG"
 } > "$T.facts"
}

# install or uninstall, run here so it finishes even if the menu stops
run() {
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

# the last boot log of the installed apps comes back on the stick, to read on a computer
[ -f "$BASE/boot.txt" ] && cp "$BASE/boot.txt" "$APP/boot.txt"
rm -f "$T" "$T".*
facts
cp "$APP/menu" "$T" && chmod 755 "$T" || exit 1
"$T" "$T" "$APP/menu.txt" "$R"/proc/[0-9]* < /dev/null &
menu=$!
while kill -0 $menu 2> /dev/null; do
 [ -f "$T.go" ] && run
 sleep $POLL
done
[ -f "$T.go" ] && run
rm -f "$T" "$T".*
flush
