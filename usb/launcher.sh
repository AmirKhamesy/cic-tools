#!/bin/ksh
# runs each APPS/<name>/run.sh on the stick; output goes to APPS/<name>/out.txt
# an empty file named "off" in an app's folder skips that app
PATH=/bin:/usr/bin:/sbin:/usr/sbin:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
export PATH
USB=/fs/usb0
A=$USB/APPS
[ -d "$A" ] || exit 0
L=$A/launcher.txt
echo "launcher" > "$L" || exit 0
for d in "$A"/*; do
 [ -f "$d/run.sh" ] || continue
 n=${d##*/}
 if [ -f "$d/off" ]; then echo "skip $n" >> "$L"; continue; fi
 echo "run $n" >> "$L"
 USB="$USB" APP="$d" ksh "$d/run.sh" > "$d/out.txt" 2>&1
 echo "exit $n $?" >> "$L"
 sync
done
echo "done" >> "$L"
sync
