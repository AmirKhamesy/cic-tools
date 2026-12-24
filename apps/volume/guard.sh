#!/bin/ksh
# starts volume once; if it crashes, takes it off the screen
trap "" HUP
cd /
LD_LIBRARY_PATH=/usr/lib:/lib:/lib/dll:/proc/boot
export LD_LIBRARY_PATH
T=/tmp/volume
$T $T.log $T.own /proc/[0-9]* &
echo $! > $T.pid
wait $!
R=$?
rm -f $T.pid
if [ -f $T.own ]; then
 echo "stopped early, exit $R" >> $T.log
 $T --off $T.log $T.own
fi
