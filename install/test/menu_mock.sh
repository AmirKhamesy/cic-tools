#!/bin/sh
# stands in for the menu program: picks MENU_PICK, waits for the result and keeps what it was shown in MENU_SEEN.*
F=$1
cp "$F.facts" "$MENU_SEEN.before"
[ -n "$MENU_PICK" ] || exit 0
echo "$MENU_PICK" > "$F.do"
: > "$F.go"
n=0
while [ ! -f "$F.done" ] && [ $n -lt 600 ]; do
 sleep 0.05
 n=$((n + 1))
done
cp "$F.done" "$MENU_SEEN.done"
[ -f "$F.logs" ] && cp "$F.logs" "$MENU_SEEN.logs"
cp "$F.facts" "$MENU_SEEN.after"
