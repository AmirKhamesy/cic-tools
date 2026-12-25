#!/bin/ksh
# nothing to start at boot, the Monitor page starts read.sh
# a log that was cut off by a power loss is finished here, unless the page is in use already
[ -f "${CICTOOLS_ROOT:-}/tmp/cictools-monitor.want" ] && exit 0
for f in "$APP"/logs/*.part; do
 [ -f "$f" ] && mv "$f" "${f%.part}.csv"
done
exit 0
