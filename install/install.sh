#!/bin/ksh
# installs or updates the apps and the plugin that starts them, keeps settings and logs
. "$APP/common.sh"
TOOLS="start.sh switch.sh open.sh vercheck"
MARGIN_KB=1024
PAGE_TRIES=3
FLASH_MARGIN_KB=128
KNOWN=0
OTHER=1

refuse() {
 log "REFUSED: $*"
 log "nothing was changed"
 exit 1
}

# not called stop, ksh has a built in alias of that name
give_up() {
 log "STOPPED: $*"
 log "nothing starts at boot until install finishes: run install again or uninstall"
 exit 1
}

# sets FILES to an app's program files on the stick: its scripts, its binaries, its texts and the license of its letters
app_files() {
 FILES=
 for f in "$USB/APPS/$1"/*.sh "$USB/APPS/$1/$1" "$USB/APPS/$1/screen" "$USB/APPS/$1/OFL.txt" "$USB/APPS/$1"/*.dat; do
  [ -f "$f" ] && FILES="$FILES $f"
 done
}

# sets KB to the size of a file in KB, rounded up
size_kb() {
 set -- $(ls -l "$1" 2>/dev/null)
 case "$5" in '' | *[!0-9]*) refuse "size of $1 unknown" ;; esac
 KB=$((($5 + 1023) / 1024))
}

# sets FREE to the free KB of the disk holding a folder, from df -k (the number before the first nn%)
free_kb() {
 FREE=
 prev=
 for w in $(df -k "$1" 2>/dev/null); do
  case "$w" in *%) case "$prev" in '' | *[!0-9]*) ;; *) FREE=$prev; break ;; esac ;; esac
  prev=$w
 done
 [ -n "$FREE" ] || refuse "free space of $1 unknown"
}

# copies next to the old file, checks it, then swaps it in
put() {
 if cmp -s "$1" "$2" 2>/dev/null; then
  log "same: $2"
  return 0
 fi
 rm -f "$2.new"
 cp "$1" "$2.new" && cmp -s "$1" "$2.new" || { rm -f "$2.new"; give_up "copy to $2 failed"; }
 chmod "$3" "$2.new"
 mv -f "$2.new" "$2" && cmp -s "$1" "$2" || give_up "replacing $2 failed"
 flush
 log "copied: $2"
}

make_dir() {
 [ -d "$1" ] && return 0
 mkdir "$1" || give_up "could not make $1"
 flush
}

check_stick() {
 NEW=
 [ -f "$APP/version" ] && read NEW < "$APP/version"
 log "== install ${NEW:-without a version}"
 [ -n "$NEW" ] || refuse "no version file in APPS/install"
 if [ -f "$USB/APPS/uninstall/run.sh" ] && [ ! -f "$USB/APPS/uninstall/off" ]; then
  refuse "uninstall is turned on too, put its off file back first"
 fi
 for f in $TOOLS $PLUGIN_FILES sums; do
  [ -f "$APP/$f" ] || refuse "APPS/install/$f is missing"
 done
 damaged=$("$APP/vercheck" sums "$APP/sums" "$USB/APPS") || refuse "files on the stick are damaged, copy the release onto it again:" $damaged
 APPS=
 if [ -n "${CICTOOLS_APPS:-}" ]; then
  for n in $CICTOOLS_APPS; do
   [ -f "$USB/APPS/$n/run.sh" ] || refuse "APPS/$n is not on the stick"
   APPS="$APPS $n"
  done
 else
  for d in "$USB/APPS"/*; do
   n=${d##*/}
   case "$n" in install | uninstall) continue ;; esac
   [ -f "$d/run.sh" ] || continue
   if [ -f "$d/off" ]; then log "skip $n, it is off on the stick"; continue; fi
   APPS="$APPS $n"
  done
 fi
 [ -n "$APPS" ] || refuse "no apps on the stick"
 log "apps:$APPS"
}

check_cic() {
 for d in "$R/mnt/hbdebug" "$PLUGINS"; do
  [ -d "$d" ] || refuse "$d is missing"
 done
 "$APP/vercheck" "$R"/proc/[0-9]*
 case $? in
 $KNOWN) log "software: the known version" ;;
 $OTHER) refuse "another software version than the one cic-tools knows" ;;
 *) refuse "BMW's main program not found" ;;
 esac
}

# HmiMain only loads plugins while REMOTE_HMI is on in the coding
check_remote_hmi() {
 coding=$(codingtool get gHMI fREMOTE_HMI 2>&1)
 case "$coding" in
 *vNICHT_AKTIV*) refuse "REMOTE_HMI is off in the iDrive coding, the iDrive would not start the apps. Code REMOTE_HMI on first" ;;
 *vAKTIV*) log "coding: REMOTE_HMI is on" ;;
 *) refuse "could not read REMOTE_HMI from the coding" ;;
 esac
}

check_plugin() {
 plugin_is_ours || refuse "Plugins/CTL holds a plugin that is not ours"
 FLASH_WRITES=
 for f in $PLUGIN_FILES; do
  cmp -s "$APP/$f" "$PLUGIN/$f" 2>/dev/null || FLASH_WRITES="$FLASH_WRITES $f"
 done
 if [ -n "$FLASH_WRITES" ]; then log "plugin: to write:$FLASH_WRITES"; else log "plugin: same"; fi
}

check_space() {
 need=$MARGIN_KB
 for f in $TOOLS; do
  size_kb "$APP/$f"
  need=$((need + 2 * KB))
 done
 for n in $APPS; do
  app_files "$n"
  for f in $FILES; do
   size_kb "$f"
   need=$((need + 2 * KB))
  done
 done
 free_kb "$R/mnt/hbdebug"
 [ "$FREE" -ge "$need" ] || refuse "hard disk needs $need KB, $FREE KB free"
 log "space: $need KB needed, $FREE KB free"
 [ -n "$FLASH_WRITES" ] || return 0
 need=$FLASH_MARGIN_KB
 for f in $FLASH_WRITES; do
  size_kb "$APP/$f"
  need=$((need + KB))
 done
 free_kb "$PLUGINS"
 [ "$FREE" -ge "$need" ] || refuse "flash needs $need KB, $FREE KB free"
 log "flash: $need KB needed, $FREE KB free"
}

copy_files() {
 OLD=
 [ -f "$BASE/version" ] && read OLD < "$BASE/version"
 [ -f "$BASE/boot.txt" ] && cp "$BASE/boot.txt" "$APP/boot.txt" && log "boot log copied to APPS/install/boot.txt"
 make_dir "$BASE"
 : > "$BASE/updating"
 flush
 for f in $TOOLS; do
  put "$APP/$f" "$BASE/$f" 755
 done
 make_dir "$BASE/apps"
 for n in $APPS; do
  make_dir "$BASE/apps/$n"
  app_files "$n"
  for f in $FILES; do
   put "$f" "$BASE/apps/$n/${f##*/}" 755
  done
 done
 rm -f "$BASE/apps/monitor/rows" # what older versions showed
}

# an installed app the menu offered but that was not picked: only its programs go, its logs and settings stay
remove_unpicked() {
 [ -n "${CICTOOLS_APPS:-}" ] || return 0
 for d in "$BASE/apps"/*; do
  n=${d##*/}
  [ -f "$d/run.sh" ] && [ -f "$USB/APPS/$n/run.sh" ] || continue
  case " $APPS " in *" $n "*) continue ;; esac
  app_files "$n"
  rm -f "$d/run.sh"
  for f in $FILES; do rm -f "$d/${f##*/}"; done
  [ -f "$d/run.sh" ] && give_up "could not remove $n"
  log "removed: $n"
 done
 flush
}

# the library first and the manifest last, HmiMain only looks at folders with a manifest
install_plugin() {
 [ -n "$FLASH_WRITES" ] || return 0
 open_flash || give_up "could not open the flash for writing"
 make_dir "$PLUGIN"
 chmod 755 "$PLUGIN"
 for f in $PLUGIN_FILES; do
  put "$APP/$f" "$PLUGIN/$f" 555
 done
 close_flash
}

# the version is written last, it tells a finished install from one that stopped
reset_guard() {
 put "$APP/version" "$BASE/version" 644
 make_dir "$STATE"
 rm -f "$STATE/held" "$STATE/starting" "$STATE/retry"
 echo $PAGE_TRIES > "$STATE/menu"
 rm -f "$BASE/updating"
 flush
 [ -f "$BASE/updating" ] && give_up "could not clear $BASE/updating"
 log "start guard: reset"
}

check_stick
check_cic
check_remote_hmi
check_plugin
check_space
stop_screens
copy_files
remove_unpicked
install_plugin
reset_guard
echo > "$INSTALLED_NOW" 2>/dev/null
# picked in the menu, nothing to put back on the stick
AFTER=". Put the off file back in APPS/install"
[ -n "${CICTOOLS_APPS:-}" ] && AFTER=
if [ -z "$OLD" ]; then
 log "INSTALLED $NEW: starts by itself at every start of the iDrive$AFTER"
else
 log "UPDATED $OLD to $NEW: the new version starts at the next start of the iDrive$AFTER"
fi
