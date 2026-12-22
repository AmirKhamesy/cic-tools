#!/bin/ksh
# cic-tools boot hook: the CIC runs this at boot while START_CSA is set, it hands over to the installed start script
S=${CICTOOLS_ROOT:-}/mnt/hbdebug/cic-tools/start.sh
[ -f "$S" ] && exec /bin/ksh "$S"
exit 0
