# what read.sh and clear.sh have in common
PATH=$PATH:/proc/boot:/mnt/EFS_RO/bin:/mnt/EFS_RO/usr/bin:/mnt/EFS_RO/opt/bin
LD_LIBRARY_PATH=/usr/lib:/lib:/lib/dll:/proc/boot
export PATH LD_LIBRARY_PATH
cd /
R=${CICTOOLS_ROOT:-}
T=$R/tmp/cictools-codes
MONITOR=$R/tmp/cictools-screen.pid

say() {
 echo "= $1" >> "$T.txt"
 echo . >> "$T.txt"
}

# waits until a file is gone, 10 seconds at most
gone() {
 n=0
 while [ -f "$1" ] && [ $n -lt 10 ]; do sleep 1; n=$((n + 1)); done
}

runs() {
 [ -f "$1" ] && kill -0 "$(cat "$1")" 2> /dev/null
}

end() {
 rm -f "$T.pid"
 exit 0
}

# one at a time, also with the monitor: it goes on for a while after its page is left
begin() {
 runs "$T.pid" && exit 0
 echo $$ > "$T.pid"
 trap 'say "Stopped. Try again"; end' TERM
 runs "$MONITOR" || return 0
 for f in "$D"/../monitor/logs/*.part; do
  [ -f "$f" ] && say "Stop the recording in the monitor first" && end
 done
 kill "$(cat "$MONITOR")" 2> /dev/null
 gone "$MONITOR"
 sleep 1
}

# runs codes with these words
codes() {
 "$D/codes" "$T.txt" "$D/faults.dat" "$@" &
 pid=$!
 echo $pid > "$T.pid"
 trap 'kill $pid 2> /dev/null' TERM
 wait $pid
 grep '^\.$' "$T.txt" > /dev/null || say "Stopped. Try again"
 end
}
