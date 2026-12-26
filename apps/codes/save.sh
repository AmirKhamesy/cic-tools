#!/bin/ksh
# copies the report of the last check to USB, says how it went in /tmp/cictools-codes.saved
# what clear.sh has saved on the hard disk goes along
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
export PATH
R=${CICTOOLS_ROOT:-}
T=$R/tmp/cictools-codes
USB=$R/fs/usb0
TO=$USB/FAULT-CODES
SAVED=${0%/*}/saved

finish() {
 rm -f "$T.report"
 echo ".$*" > "$T.saved"
 exit 0
}

# copies a file under this name, or the next free one. The same one is there only once
copy() {
 n=1
 file=$2.txt
 while [ -f "$TO/$file" ]; do
  cmp -s "$1" "$TO/$file" && return 0
  n=$((n + 1))
  file=$2-$n.txt
 done
 cp "$1" "$TO/copying" 2> /dev/null && sync && cmp -s "$1" "$TO/copying" && mv "$TO/copying" "$TO/$file" && sync && return 0
 rm -f "$TO/copying" 2> /dev/null
 return 1
}

[ -d "$USB" ] || finish "USB not plugged in"
[ -d "$TO" ] || mkdir "$TO" 2> /dev/null || finish "Could not write to the USB"
for f in "$SAVED"/cleared*.txt; do
 [ -f "$f" ] && [ ! -f "$f.copied" ] || continue
 name=${f##*/}
 copy "$f" "${name%.txt}" || break
 : > "$f.copied"
done
when=
[ -f "$T.when" ] && when=$(cat "$T.when")
case "$when" in
2???-??-??\ ??:??*)
 clock=${when#* }
 name=codes-${when%% *}_${clock%%:*}${clock#*:}
 ;;
*) name=codes ;;
esac
copy "$T.report" "$name" && finish "Saved to USB: FAULT-CODES/$file"
[ -d "$TO" ] || finish "The USB was pulled out"
finish "The USB is full or not working"
