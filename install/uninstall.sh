#!/bin/ksh
# removes everything install put on the CIC: the boot switch first, then the boot hook, then the hard disk files
# works on a half install too and never needs the installed files
. "$APP/common.sh"
SAVED=$APP/saved
LEFT=

left() {
 LEFT="$LEFT $1"
 log "could not remove $1"
}

is_empty() {
 for e in "$1"/* "$1"/.[!.]*; do
  [ -e "$e" ] && return 1
 done
 return 0
}

save_logs() {
 [ -d "$BASE" ] || return 0
 [ -d "$SAVED" ] || mkdir "$SAVED" || { log "logs not saved: no folder on the stick"; return 0; }
 for f in "$BASE"/boot.txt "$BASE"/boot.old; do
  [ -f "$f" ] && cp "$f" "$SAVED/${f##*/}"
 done
 for f in "$BASE"/apps/*/*.txt; do
  [ -f "$f" ] || continue
  a=${f%/*}
  cp "$f" "$SAVED/${a##*/}-${f##*/}"
 done
 flush
 log "logs saved to APPS/uninstall/saved"
}

remove_switch() {
 if [ ! -f "$SWITCH" ]; then
  log "boot switch: not set"
 elif [ -e "$SLOT" ] && ! slot_is_ours; then
  log "boot switch: left alone, the boot hook belongs to something else"
 else
  rm -f "$SWITCH"
  flush
  if [ -f "$SWITCH" ]; then left "$SWITCH"; else log "boot switch: removed, nothing starts at boot any more"; fi
 fi
}

remove_hook() {
 rm -f "$SLOT.new"
 if [ ! -e "$SLOT" ]; then
  log "boot hook: not there"
 elif slot_is_ours; then
  rm -f "$SLOT"
  flush
  if [ -e "$SLOT" ]; then left "$SLOT"; else log "boot hook: removed"; fi
 else
  log "boot hook: left alone, not ours"
 fi
}

# folders install made for the hook, deepest first, only when empty
remove_made_dirs() {
 [ -f "$MADE_DIRS" ] || return 0
 rev=
 while read d; do
  rev="$d $rev"
 done < "$MADE_DIRS"
 for d in $rev; do
  case "$d" in "$R"/mnt/hbdata/ext/*) ;; *) log "folder skipped: $d"; continue ;; esac
  [ -d "$d" ] || continue
  if is_empty "$d"; then rm -R "$d"; log "folder removed: $d"; else log "folder kept, not empty: $d"; fi
 done
 flush
}

remove_base() {
 if [ ! -d "$BASE" ]; then
  log "hard disk files: not there"
  return 0
 fi
 rm -Rf "$BASE"
 [ -d "$BASE" ] && sleep 1 && rm -Rf "$BASE"
 flush
 if [ -d "$BASE" ]; then
  ls -lR "$BASE" >> "$LOG" 2>&1
  left "$BASE"
 else
  log "hard disk files: removed"
 fi
}

log "== uninstall"
save_logs
remove_switch
remove_hook
remove_made_dirs
remove_base
if [ -z "$LEFT" ]; then
 log "UNINSTALLED: nothing of cic-tools is left on the CIC, a bar running now stays until the iDrive turns off"
else
 log "UNINSTALL NOT COMPLETE, left:$LEFT. Run it again"
 exit 1
fi
