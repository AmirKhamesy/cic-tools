#!/bin/sh
# checks read.sh, clear.sh and save.sh with a fake reader and a fake monitor: read_test.sh WORK_FOLDER
cd "$(dirname "$0")/.."
FAILS=0
ok() { if "$@"; then echo "ok   $SH read: $NAME"; else echo "FAIL $SH read: $NAME"; FAILS=$((FAILS + 1)); fi; }
result() { grep "^=" "$R/tmp/cictools-codes.txt" | sed -n '$p'; }
start() { CICTOOLS_ROOT=$R $SH "$R/apps/codes/read.sh" "$@"; }
clear() { CICTOOLS_ROOT=$R $SH "$R/apps/codes/clear.sh" "$@"; }
files() { ls "$1" | grep -c "$2"; }
save() {
 echo "${1:-report}" > "$R/tmp/cictools-codes.report"
 rm -f "$R/tmp/cictools-codes.saved"
 CICTOOLS_ROOT=$R $SH "$R/apps/codes/save.sh"
 [ ! -f "$R/tmp/cictools-codes.report" ] || echo "FAIL the report is left"
}
said() { cat "$R/tmp/cictools-codes.saved"; }
gone() { ! kill -0 "$1" 2> /dev/null; }
monitor_opens() {
 (trap 'rm -f "$R/tmp/cictools-screen.pid"; exit 0' TERM; while :; do sleep 0.1; done) &
 pid=$!
 echo $pid > "$R/tmp/cictools-screen.pid"
}

for SH in /bin/ksh /bin/dash; do
 R=$1/${SH##*/}
 mkdir -p "$R/apps/codes" "$R/apps/monitor/logs" "$R/tmp"
 cp reader.sh read.sh clear.sh save.sh "$R/apps/codes/"
 cat > "$R/apps/codes/codes" << 'END'
#!/bin/sh
echo "$*" >> "${0%/*}/ran"
[ -n "$SLOW" ] && { echo "= Reading" > "$1"; exec sleep 20; }
[ "$3" = clear ] && echo backup > "$4"
echo "= done $2 $3" > "$1"
echo . >> "$1"
END
 chmod 755 "$R/apps/codes/codes"

 NAME="reads with the list next to it"
 start
 ok test "$(result)" = "= done $R/apps/codes/faults.dat read"
 ok test ! -f "$R/tmp/cictools-codes.pid"

 NAME="closes a monitor that is still open"
 monitor_opens
 start
 ok gone $pid
 ok test "$(result)" = "= done $R/apps/codes/faults.dat read"

 NAME="leaves a recording alone"
 monitor_opens
 : > "$R/apps/monitor/logs/log-0001.part"
 : > "$R/tmp/cictools-codes.txt"
 start
 ok test "$(result)" = "= Stop the recording in the monitor first"
 ok kill -0 $pid
 kill $pid
 wait $pid 2> /dev/null
 rm "$R/apps/monitor/logs/log-0001.part"

 NAME="says so when it is stopped, as the monitor does"
 SLOW=1 start 2> /dev/null &
 sleep 1
 kill "$(cat "$R/tmp/cictools-codes.pid")"
 wait $!
 ok test "$(result)" = "= Stopped. Try again"

 NAME="notes the car's time"
 echo "2026-12-25 18:20" > "$R/tmp/cictools-monitor.clock"
 start
 ok cmp -s "$R/tmp/cictools-monitor.clock" "$R/tmp/cictools-codes.when"

 NAME="passes on what to do"
 start find
 ok test "$(result)" = "= done $R/apps/codes/faults.dat find"
 start read 12 40
 ok test "$(sed -n '$p' "$R/apps/codes/ran")" = "$R/tmp/cictools-codes.txt $R/apps/codes/faults.dat read 12 40"

 NAME="only one at a time"
 rm "$R/apps/codes/ran"
 SLOW=1 start read 2> /dev/null &
 sleep 1
 start read
 clear 12
 ok test "$(wc -l < "$R/apps/codes/ran")" -eq 1
 ok test "$(cat "$R/tmp/cictools-codes.txt")" = "= Reading"
 kill "$(cat "$R/tmp/cictools-codes.pid")"
 wait $!
 NAME="  one that was cut off is not in the way"
 echo 999999 > "$R/tmp/cictools-codes.pid"
 start
 ok test "$(result)" = "= done $R/apps/codes/faults.dat read"

 NAME="clears nothing without an address"
 rm "$R/apps/codes/ran"
 clear
 ok test ! -f "$R/apps/codes/ran"
 ok test ! -d "$R/apps/codes/saved"
 NAME="clears with a backup that has the car's time"
 S=$R/apps/codes/saved
 clear 12 40
 ok test "$(cat "$R/apps/codes/ran")" = "$R/tmp/cictools-codes.txt $R/apps/codes/faults.dat clear $S/cleared-2026-12-25_1820.txt 12 40"
 ok test ! -f "$R/tmp/cictools-codes.pid"
 NAME="  never over an older one"
 clear 12
 ok test -f "$S/cleared-2026-12-25_1820-2.txt"
 mv "$R/tmp/cictools-monitor.clock" "$R/clock"
 clear 12
 clear 12
 ok test -f "$S/cleared-2.txt"
 NAME="  not while the monitor records"
 monitor_opens
 : > "$R/apps/monitor/logs/log-0001.part"
 : > "$R/tmp/cictools-codes.txt"
 clear 12
 ok test "$(result)" = "= Stop the recording in the monitor first"
 ok test "$(files "$S" txt)" -eq 4
 kill $pid
 wait $pid 2> /dev/null
 rm "$R/apps/monitor/logs/log-0001.part"
 NAME="  says so when it is stopped"
 SLOW=1 clear 12 2> /dev/null &
 sleep 1
 kill "$(cat "$R/tmp/cictools-codes.pid")"
 wait $!
 ok test "$(result)" = "= Stopped. Try again"

 NAME="keeps old backups that are not on USB"
 for i in 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37 38 39 40 41 42 43 44 45 46 47 48 49 50 51 52 53 54 55 56 57 58 59; do echo $i > "$S/cleared-2025-01-01_00$i.txt"; done
 clear 12
 ok test "$(files "$S" 'txt$')" -eq 55
 NAME="  the oldest go when they are"
 for i in 10 11 12; do : > "$S/cleared-2025-01-01_00$i.txt.copied"; done
 clear 12
 ok test "$(files "$S" 'txt$')" -eq 53
 ok test ! -f "$S/cleared-2025-01-01_0012.txt.copied"
 rm "$S"/cleared-2025*
 mv "$R/clock" "$R/tmp/cictools-monitor.clock"

 NAME="saves nothing without USB"
 save
 ok test "$(said)" = ".USB not plugged in"
 NAME="saves with the time in the name"
 mkdir -p "$R/fs/usb0"
 save
 ok test "$(said)" = ".Saved to USB: FAULT-CODES/codes-2026-12-25_1820.txt"
 ok test "$(cat "$R/fs/usb0/FAULT-CODES/codes-2026-12-25_1820.txt")" = report
 NAME="  the same one only once"
 save
 ok test "$(files "$R/fs/usb0/FAULT-CODES" codes-)" -eq 1
 NAME="  the backups go along, once"
 ok test "$(files "$R/fs/usb0/FAULT-CODES" cleared)" -eq "$(files "$S" 'txt$')"
 ok cmp -s "$S/cleared-2.txt" "$R/fs/usb0/FAULT-CODES/cleared-2.txt"
 ok test -f "$S/cleared-2.txt.copied"
 NAME="  another one of that minute next to it"
 save different
 ok test "$(said)" = ".Saved to USB: FAULT-CODES/codes-2026-12-25_1820-2.txt"
 NAME="  without a clock too"
 rm "$R/tmp/cictools-codes.when"
 save
 ok test "$(said)" = ".Saved to USB: FAULT-CODES/codes.txt"
 NAME="says so when the USB can not be written"
 chmod 555 "$R/fs/usb0/FAULT-CODES"
 echo new > "$S/cleared-9.txt"
 save third
 chmod 755 "$R/fs/usb0/FAULT-CODES"
 ok test "$(said)" = ".The USB is full or not working"
 ok test ! -f "$S/cleared-9.txt.copied"
 NAME="the monitor waits while codes are cleared"
 cp ../monitor/read.sh "$R/apps/monitor/"
 printf '#!/bin/sh\necho monitor >> "$R/opened"\n' > "$R/apps/monitor/monitor"
 chmod 755 "$R/apps/monitor/monitor"
 export R
 opens() { CICTOOLS_ROOT=$R $SH "$R/apps/monitor/read.sh" a; }
 clearing() {
  sleep "$1" & pid=$!
  echo $pid > "$R/tmp/cictools-codes.pid"
  printf "$2" > "$R/tmp/cictools-codes.mode"
 }
 clearing 2 c
 printf a1-00 > "$R/tmp/cictools-monitor.want"
 opens & other=$!
 sleep 1
 ok kill -0 $pid
 ok test ! -f "$R/opened"
 wait $other
 ok gone $pid
 ok test -f "$R/opened"
 NAME="  not when its page is left meanwhile"
 rm "$R/opened"
 clearing 5 c
 printf b1-00 > "$R/tmp/cictools-monitor.want"
 opens
 ok kill -0 $pid
 ok test ! -f "$R/opened"
 kill $pid
 NAME="  a check is stopped"
 clearing 20 r
 opens
 sleep 0.2
 ok gone $pid
 ok test -f "$R/opened"
 rm -f "$R/tmp/cictools-codes.pid" "$R/tmp/cictools-codes.mode"
done
[ $FAILS = 0 ]
