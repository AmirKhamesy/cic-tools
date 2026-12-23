# paths and helpers shared by install and uninstall (sourced, run by the stick launcher with USB and APP set)
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
export PATH
R=${CICTOOLS_ROOT:-}
BASE=$R/mnt/hbdebug/cic-tools
STATE=$BASE/state
# HmiMain loads every plugin folder here at boot, ours only starts start.sh
PLUGINS=$R/mnt/EFS_RO/Hmi/data/ro/Plugins
PLUGIN=$PLUGINS/CicTools
PLUGIN_FILES="CicTools.so CicTools.manifest"
MANIFEST=$PLUGIN/CicTools.manifest
OUR_NAME="<name>CicTools</name>"
LOG=$USB/CICTOOLS.TXT
FLASH_OPEN=

flush() {
 sync
 return 0
}

log() {
 echo "$*" >> "$LOG"
 flush
}

# a folder with our name but someone else's manifest is not ours
plugin_is_ours() {
 [ ! -f "$MANIFEST" ] || grep "$OUR_NAME" "$MANIFEST" > /dev/null
}

# the flash with the plugins is read only, it is opened only around a write
open_flash() {
 flush
 FLASH_OPEN=1
 mount -uw /mnt/EFS_RO 2>/dev/null || mount -u -w /dev/fs0p3 /mnt/EFS_RO
}

# runs on every exit too, a failed remount is undone by the next start of the iDrive
close_flash() {
 [ -n "$FLASH_OPEN" ] || return 0
 flush
 if mount -ur /mnt/EFS_RO 2>/dev/null || mount -u -r /dev/fs0p3 /mnt/EFS_RO; then
  FLASH_OPEN=
  log "flash: read only again"
 else
  log "flash: could not set it read only again, it is at the next start of the iDrive"
 fi
 flush
 return 0
}

trap close_flash EXIT
