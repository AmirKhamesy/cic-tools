# paths and helpers shared by install and uninstall (sourced, run by the stick launcher with USB and APP set)
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
export PATH
R=${CICTOOLS_ROOT:-}
BASE=$R/mnt/hbdebug/cic-tools
STATE=$BASE/state
MADE_DIRS=$BASE/made-dirs
# the CIC starts /mnt/EFS_RO/usr/bin/ChannelSocketAdapter at boot when START_CSA exists; that file links to the hard disk
SLOT_LINK=$R/mnt/EFS_RO/usr/bin/ChannelSocketAdapter
SLOT_TARGET=/mnt/hbdata/ext/usr/bin/ChannelSocketAdapter
SLOT=$R$SLOT_TARGET
SWITCH=$R/mnt/HBpersistence/START_CSA
HOOK_MARK="cic-tools boot hook"
LOG=$USB/CICTOOLS.TXT

flush() {
 sync
 return 0
}

log() {
 echo "$*" >> "$LOG"
 flush
}

slot_is_ours() {
 [ -f "$SLOT" ] && grep "$HOOK_MARK" "$SLOT" > /dev/null
}
