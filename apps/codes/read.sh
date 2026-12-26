#!/bin/ksh
# reads the car's fault codes for the screen: read.sh find, or read.sh read [AA BB..], all modules without an address
D=${0%/*}
. "$D/reader.sh"
begin
[ -f "$R/tmp/cictools-monitor.clock" ] && cat "$R/tmp/cictools-monitor.clock" > "$T.when"
[ $# -gt 0 ] || set -- read
codes "$@"
