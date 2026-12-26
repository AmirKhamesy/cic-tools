#!/bin/ksh
# removes everything install put on the CIC: the plugin first, then the hard disk files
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
  [ "${f##*/}" = OFL.txt ] && continue
  a=${f%/*}
  cp "$f" "$SAVED/${a##*/}-${f##*/}"
 done
 for f in "$BASE"/apps/*/logs/*.csv "$BASE"/apps/*/logs/*.part "$BASE"/apps/*/saved/*.txt; do
  [ -f "$f" ] && cp "$f" "$SAVED/${f##*/}"
 done
 flush
 log "logs saved to APPS/${APP##*/}/saved"
}

# the manifest first so HmiMain stops loading the folder, then our other files, the folder only when empty
remove_plugin() {
 if [ ! -d "$PLUGIN" ]; then
  log "plugin: not there"
  return 0
 fi
 if ! plugin_is_ours; then
  log "plugin: left alone, Plugins/CTL is not ours"
  return 0
 fi
 open_flash || { close_flash; left "$PLUGIN"; return 0; }
 rm -f "$MANIFEST"
 for f in "$PLUGIN"/CicTools.*; do
  [ -e "$f" ] && rm -f "$f"
 done
 is_empty "$PLUGIN" && rm -R "$PLUGIN"
 close_flash
 if [ -e "$MANIFEST" ]; then
  left "$MANIFEST"
 elif [ -d "$PLUGIN" ]; then
  ls -l "$PLUGIN" >> "$LOG" 2>&1
  log "plugin: removed, its folder kept because it holds other files"
 else
  log "plugin: removed, nothing starts at boot any more"
 fi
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
stop_screens
save_logs
remove_plugin
remove_base
if [ -z "$LEFT" ]; then
 log "UNINSTALLED: nothing of cic-tools is left on the CIC, a bar running now stays until the iDrive turns off"
else
 log "UNINSTALL NOT COMPLETE, left:$LEFT. Run it again"
 exit 1
fi
