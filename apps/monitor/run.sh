#!/bin/ksh
# nothing to start at boot, the CIC Tools page starts screen.sh
# a log that was cut off by a power loss is finished here, unless the monitor was opened already
[ -f "${CICTOOLS_ROOT:-}/tmp/cictools-monitor.want" ] && exit 0
for f in "$APP"/logs/*.part; do
 [ -f "$f" ] && mv "$f" "${f%.part}.csv"
done
exit 0
