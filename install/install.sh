#!/bin/ksh
# installs the apps on the stick to the hard disk and starts them at every boot of the iDrive
# running it again with a newer release updates them and keeps settings and logs
. "$APP/common.sh"
TOOLS="start.sh vercheck"
MARGIN_KB=1024
KNOWN=0
OTHER=1

refuse() {
 log "REFUSED: $*"
 log "nothing was changed"
 exit 1
}

stop() {
 log "STOPPED: $*"
 log "nothing starts at boot until install finishes: run install again or uninstall"
 exit 1
}

# sets FILES to an app's program files on the stick: its scripts and its binary
app_files() {
 FILES=
 for f in "$USB/APPS/$1"/*.sh "$USB/APPS/$1/$1"; do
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

# copies a file next to its place, checks it, then swaps it in
put() {
 if cmp -s "$1" "$2" 2>/dev/null; then
  log "same: $2"
  return 0
 fi
 rm -f "$2.new"
 cp "$1" "$2.new" && cmp -s "$1" "$2.new" || { rm -f "$2.new"; stop "copy to $2 failed"; }
 chmod "$3" "$2.new"
 mv -f "$2.new" "$2" && cmp -s "$1" "$2" || stop "replacing $2 failed"
 flush
 log "copied: $2"
}

make_dir() {
 [ -d "$1" ] && return 0
 mkdir "$1" || stop "could not make $1"
 [ -n "$2" ] && echo "$1" >> "$2"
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
 for f in $TOOLS hook.sh; do
  [ -f "$APP/$f" ] || refuse "APPS/install/$f is missing"
 done
 APPS=
 for d in "$USB/APPS"/*; do
  n=${d##*/}
  case "$n" in install | uninstall) continue ;; esac
  [ -f "$d/run.sh" ] || continue
  if [ -f "$d/off" ]; then log "skip $n, it is off on the stick"; continue; fi
  APPS="$APPS $n"
 done
 [ -n "$APPS" ] || refuse "no apps on the stick"
 log "apps:$APPS"
}

check_cic() {
 for d in "$R/mnt/hbdebug" "$R/mnt/hbdata/ext" "$R/mnt/HBpersistence"; do
  [ -d "$d" ] || refuse "$d is missing"
 done
 "$APP/vercheck" "$R"/proc/[0-9]*
 case $? in
 $KNOWN) log "software: the known version" ;;
 $OTHER) refuse "another software version than the one cic-tools knows" ;;
 *) refuse "BMW's main program not found" ;;
 esac
}

check_hook() {
 prev=
 last=
 for w in $(ls -l "$SLOT_LINK" 2>/dev/null); do
  prev=$last
  last=$w
 done
 [ "$prev" = "->" ] && [ "$last" = "$SLOT_TARGET" ] || refuse "$SLOT_LINK does not link to $SLOT_TARGET"
 if [ -r "$R/etc/starter.cfg" ]; then
  grep "/mnt/HBpersistence/START_CSA /mnt/EFS_RO/usr/bin/ChannelSocketAdapter" "$R/etc/starter.cfg" > /dev/null || refuse "the starter does not run the boot hook"
  log "starter: runs the boot hook"
 else
  log "starter: config not readable, check skipped"
 fi
 if slot_is_ours; then
  log "boot hook: ours"
 elif [ -e "$SLOT" ]; then
  refuse "$SLOT_TARGET belongs to something else"
 elif [ -f "$SWITCH" ]; then
  refuse "START_CSA is already set by something else"
 else
  log "boot hook: free"
 fi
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
 free_kb "$R/mnt/hbdata"
 [ "$FREE" -ge "$MARGIN_KB" ] || refuse "data disk has only $FREE KB free"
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
 put "$APP/version" "$BASE/version" 644
}

install_hook() {
 make_dir "$R/mnt/hbdata/ext/usr" "$MADE_DIRS"
 make_dir "${SLOT%/*}" "$MADE_DIRS"
 put "$APP/hook.sh" "$SLOT" 755
}

reset_guard() {
 make_dir "$STATE"
 rm -f "$STATE/held" "$STATE/starting" "$STATE/retry"
 rm -f "$BASE/updating"
 flush
 [ -f "$BASE/updating" ] && stop "could not clear $BASE/updating"
 log "start guard: reset"
}

set_switch() {
 [ -f "$SWITCH" ] || : > "$SWITCH"
 flush
 [ -f "$SWITCH" ] || stop "could not set $SWITCH"
 log "boot switch: set"
}

check_stick
check_cic
check_hook
check_space
copy_files
install_hook
reset_guard
set_switch
if [ -z "$OLD" ]; then
 log "INSTALLED $NEW: starts by itself at every start of the iDrive. Put the off file back in APPS/install"
else
 log "UPDATED $OLD to $NEW: the new version starts at the next start of the iDrive. Put the off file back in APPS/install"
fi
