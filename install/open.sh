#!/bin/ksh
# opens the menu of the stick that is plugged in: open.sh, or open.sh logs for its graphs
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
LD_LIBRARY_PATH=/usr/lib:/lib:/lib/dll:/proc/boot
USB=${CICTOOLS_ROOT:-}/fs/usb0
APP=$USB/APPS/install
CICTOOLS_OPEN=${1:-}
export PATH LD_LIBRARY_PATH USB APP CICTOOLS_OPEN
[ -f "$APP/run.sh" ] || exit 1
cd /
exec ksh "$APP/run.sh"
