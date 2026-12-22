#!/bin/sh
# runs install, boot and uninstall on the Mac against a fake CIC, once with ksh and once with dash
set -u
cd "$(dirname "$0")/.."
SRC=$PWD
W=$(mktemp -d /tmp/cit.XXXX)
FAILS=0
[ -n "${KEEP:-}" ] || trap 'rm -rf "$W"' EXIT

ok() {
 if "$@" > /dev/null 2>&1; then echo "ok   $NAME"; else echo "FAIL $NAME"; FAILS=$((FAILS + 1)); fi
}

no() {
 if "$@" > /dev/null 2>&1; then echo "FAIL $NAME"; FAILS=$((FAILS + 1)); else echo "ok   $NAME"; fi
}

logged() {
 grep -q "$1" "$STICK/CICTOOLS.TXT"
}

booted() {
 grep -q "$1" "$BASE/boot.txt"
}

fake_tools() {
 mkdir -p "$W/bin"
 cat > "$W/bin/pidin" <<'EOF'
#!/bin/sh
echo pidin
[ -f "$CICTOOLS_ROOT/hmi-up" ] && echo usr/Hmi/bin/HmiMain
exit 0
EOF
 cat > "$W/bin/df" <<'EOF'
#!/bin/sh
echo "/dev/hd0t77.5  168632  19526  ${FAKE_FREE_KB:-149106}  12%  /mnt/hbdebug/"
EOF
 chmod 755 "$W/bin/pidin" "$W/bin/df"
}

# a stick laid out like a release, with a fake version check and a fake app
make_stick() {
 A=$STICK/APPS
 mkdir -p "$A/install" "$A/uninstall" "$A/volume"
 cp install.sh "$A/install/run.sh"
 cp common.sh start.sh hook.sh "$A/install/"
 cp uninstall.sh "$A/uninstall/run.sh"
 cp common.sh "$A/uninstall/"
 echo "$1" > "$A/install/version"
 printf '#!/bin/sh\nexit ${FAKE_VERSION:-0}\n' > "$A/install/vercheck"
 cat > "$A/volume/run.sh" <<'EOF'
echo started >> "$APP/ran"
[ -n "${CRASH_HMI:-}" ] && rm -f "$CICTOOLS_ROOT/hmi-up"
[ -n "${CRASH_CORE:-}" ] && : > "$CICTOOLS_ROOT/mnt/hbdebug/core/HmiMain.2.core"
exit 0
EOF
 echo "guard $1" > "$A/volume/guard.sh"
 echo "binary $1" > "$A/volume/volume"
 mkdir -p "$A/sometool"
 echo "exit 0" > "$A/sometool/run.sh"
 : > "$A/sometool/off"
 chmod 755 "$A/install/vercheck" "$A/volume/volume"
 : > "$A/install/off"
 : > "$A/uninstall/off"
}

new_cic() {
 rm -rf "$W/root"
 ROOT=$W/root
 STICK=$ROOT/fs/usb0
 BASE=$ROOT/mnt/hbdebug/cic-tools
 SLOT=$ROOT/mnt/hbdata/ext/usr/bin/ChannelSocketAdapter
 SWITCH=$ROOT/mnt/HBpersistence/START_CSA
 mkdir -p "$ROOT/mnt/hbdebug/core" "$ROOT/mnt/hbdata/ext/fonts" "$ROOT/mnt/HBpersistence" "$ROOT/mnt/EFS_RO/usr/bin" "$ROOT/etc" "$ROOT/proc" "$STICK"
 ln -s /mnt/hbdata/ext/usr/bin/ChannelSocketAdapter "$ROOT/mnt/EFS_RO/usr/bin/ChannelSocketAdapter"
 echo "<Args>-f /mnt/HBpersistence/START_CSA /mnt/EFS_RO/usr/bin/ChannelSocketAdapter 3</Args>" > "$ROOT/etc/starter.cfg"
 : > "$ROOT/hmi-up"
 make_stick 0.1.0
}

run_app() {
 rm -f "$STICK/APPS/$1/off"
 (cd / && env PATH="$W/bin:$PATH" CICTOOLS_ROOT="$ROOT" USB="$STICK" APP="$STICK/APPS/$1" $SH "$STICK/APPS/$1/run.sh") > /dev/null 2>&1
 RC=$?
 : > "$STICK/APPS/$1/off"
 return $RC
}

# what the CIC does at boot: if-test -f START_CSA, then runs the hook
boot() {
 [ -f "$SWITCH" ] || return 0
 (cd / && env PATH="$W/bin:$PATH" CICTOOLS_ROOT="$ROOT" HMI_WAIT=0 SETTLE=0 GOOD_AFTER=0 /bin/ksh "$SLOT" 3) > /dev/null 2>&1
 return 0
}

starts() {
 [ -f "$BASE/apps/volume/ran" ] && wc -l < "$BASE/apps/volume/ran" | tr -d ' ' || echo 0
}

nothing_of_ours() {
 [ ! -e "$BASE" ] && [ ! -e "$SLOT" ] && [ ! -e "$SLOT.new" ] && [ ! -e "$SWITCH" ]
}

nothing_installed() {
 nothing_of_ours && [ ! -e "$ROOT/mnt/hbdata/ext/usr" ]
}

suite() {
 echo "== $SH"

 new_cic
 NAME="refuses another software version"
 FAKE_VERSION=1 run_app install
 ok logged "REFUSED: another software version"
 NAME="  and changes nothing"
 ok nothing_installed

 new_cic
 NAME="refuses when the main program is not found"
 FAKE_VERSION=2 run_app install
 ok logged "REFUSED: BMW's main program not found"

 new_cic
 NAME="refuses low space"
 FAKE_FREE_KB=500 run_app install
 ok logged "REFUSED: hard disk needs"
 NAME="  and changes nothing"
 ok nothing_installed

 new_cic
 rm "$ROOT/mnt/EFS_RO/usr/bin/ChannelSocketAdapter"
 ln -s /mnt/somewhere/else "$ROOT/mnt/EFS_RO/usr/bin/ChannelSocketAdapter"
 NAME="refuses when the CIC's hook links elsewhere"
 run_app install
 ok logged "REFUSED: .* does not link to"
 NAME="  and changes nothing"
 ok nothing_installed

 new_cic
 echo "<Args>other</Args>" > "$ROOT/etc/starter.cfg"
 NAME="refuses when the starter does not run the hook"
 run_app install
 ok logged "REFUSED: the starter does not run the boot hook"

 new_cic
 mkdir -p "${SLOT%/*}"
 echo "someone else" > "$SLOT"
 NAME="refuses when the hook slot holds something else"
 run_app install
 ok logged "REFUSED: .* belongs to something else"
 NAME="  and leaves it alone"
 ok grep -q "someone else" "$SLOT"

 new_cic
 : > "$SWITCH"
 NAME="refuses when START_CSA is set by something else"
 run_app install
 ok logged "REFUSED: START_CSA is already set"

 new_cic
 rm "$STICK/APPS/uninstall/off"
 NAME="refuses while uninstall is turned on"
 run_app install
 ok logged "REFUSED: uninstall is turned on too"
 : > "$STICK/APPS/uninstall/off"

 new_cic
 NAME="fresh install"
 ok run_app install
 ok logged "INSTALLED 0.1.0"
 NAME="  hook in place"
 ok cmp "$STICK/APPS/install/hook.sh" "$SLOT"
 NAME="  switch set last"
 ok test -f "$SWITCH"
 NAME="  app and tools on the hard disk"
 ok sh -c "cmp '$STICK/APPS/volume/volume' '$BASE/apps/volume/volume' && cmp '$STICK/APPS/volume/guard.sh' '$BASE/apps/volume/guard.sh' && test -x '$BASE/start.sh' && test -x '$BASE/vercheck'"
 NAME="  apps that are off on the stick are left out"
 no test -e "$BASE/apps/sometool"
 NAME="  version written"
 ok grep -qx "0.1.0" "$BASE/version"
 NAME="  no leftovers"
 no sh -c "ls -R '$ROOT/mnt' | grep -q '\.new$\|updating'"
 NAME="  stick off files back"
 ok test -f "$STICK/APPS/install/off"

 NAME="boot starts the app once the iDrive is up"
 boot
 ok test "$(starts)" = 1
 NAME="  and marks the start finished"
 ok booted "boot 1: running fine"
 NAME="  guard state clean"
 no sh -c "ls '$BASE/state' | grep -q 'starting\|retry\|held'"

 NAME="boot waits for the iDrive and starts nothing without it"
 rm -f "$ROOT/hmi-up"
 boot
 ok booted "boot 2: the iDrive was not up"
 ok test "$(starts)" = 1
 : > "$ROOT/hmi-up"

 NAME="a start that did not finish is tried once more"
 : > "$BASE/state/starting"
 boot
 ok booted "the last start did not finish, trying once more"
 ok test "$(starts)" = 2

 NAME="two starts that did not finish hold the apps off"
 : > "$BASE/state/starting"
 : > "$BASE/state/retry"
 boot
 ok booted "held off: the last two starts did not finish"
 ok test "$(starts)" = 2
 NAME="  and they stay off at the next boot"
 boot
 ok test "$(starts)" = 2
 ok booted "held off after starts that did not finish"

 NAME="install again resets the guard"
 run_app install
 ok test ! -f "$BASE/state/held"
 boot
 ok test "$(starts)" = 3

 NAME="a crash report during the last start holds them off"
 : > "$BASE/state/starting"
 : > "$ROOT/mnt/hbdebug/core/HmiMain.1.core"
 boot
 ok booted "held off: the iDrive wrote a crash report during the last start"
 ok test "$(starts)" = 3
 run_app install

 NAME="the iDrive going down after the start counts as a start that did not finish"
 CRASH_HMI=1 boot
 ok booted "the iDrive went down after the start"
 ok test -f "$BASE/state/starting"
 : > "$ROOT/hmi-up"
 boot
 ok booted "the last start did not finish, trying once more"
 NAME="a crash report after the start holds them off"
 CRASH_CORE=1 boot
 ok booted "held off: the iDrive wrote a crash report after the start"
 run_app install

 NAME="off file on the hard disk stops the start"
 : > "$BASE/off"
 n=$(starts)
 boot
 ok booted "switched off on the hard disk"
 ok test "$(starts)" = "$n"
 rm "$BASE/off"

 NAME="off file on the stick stops the start"
 : > "$STICK/cic-tools-off"
 boot
 ok booted "switched off by the stick"
 ok test "$(starts)" = "$n"
 rm "$STICK/cic-tools-off"

 NAME="unknown software at boot starts nothing"
 FAKE_VERSION=1 boot
 ok booted "software not known"
 ok test "$(starts)" = "$n"

 NAME="an unfinished update starts nothing"
 : > "$BASE/updating"
 boot
 ok booted "an update did not finish"
 ok test "$(starts)" = "$n"
 rm "$BASE/updating"

 NAME="hook without the start script does nothing"
 mv "$BASE/start.sh" "$W/start.sh"
 boot
 ok test "$(starts)" = "$n"
 mv "$W/start.sh" "$BASE/start.sh"

 NAME="update to a newer release"
 : > "$BASE/apps/volume/off"
 echo "kept" > "$BASE/apps/volume/log-start.txt"
 make_stick 0.2.0
 run_app install
 ok logged "UPDATED 0.1.0 to 0.2.0"
 NAME="  new files in place"
 ok sh -c "grep -q 'binary 0.2.0' '$BASE/apps/volume/volume' && grep -qx 0.2.0 '$BASE/version' && cmp '$STICK/APPS/install/hook.sh' '$SLOT'"
 NAME="  settings and logs kept"
 ok sh -c "test -f '$BASE/apps/volume/off' && grep -q kept '$BASE/apps/volume/log-start.txt' && test -f '$BASE/boot.txt'"
 NAME="  boot log copied to the stick"
 ok test -f "$STICK/APPS/install/boot.txt"
 rm "$BASE/apps/volume/off"

 NAME="uninstall"
 ok run_app uninstall
 ok logged "UNINSTALLED"
 NAME="  removes everything it made"
 ok nothing_installed
 NAME="  keeps the CIC's own files"
 ok sh -c "test -L '$ROOT/mnt/EFS_RO/usr/bin/ChannelSocketAdapter' && test -d '$ROOT/mnt/hbdata/ext/fonts' && test -d '$ROOT/mnt/hbdebug/core'"
 NAME="  saves the logs to the stick"
 ok test -f "$STICK/APPS/uninstall/saved/boot.txt"
 NAME="boot after uninstall does nothing"
 boot
 ok nothing_installed

 NAME="uninstall when nothing is installed"
 ok run_app uninstall

 new_cic
 mkdir -p "$BASE/apps/volume" "${SLOT%/*}"
 echo "half" > "$BASE/apps/volume/volume.new"
 echo "half" > "$SLOT.new"
 printf '%s\n%s\n' "$ROOT/mnt/hbdata/ext/usr" "$ROOT/mnt/hbdata/ext/usr/bin" > "$BASE/made-dirs"
 NAME="uninstall of a half install"
 ok run_app uninstall
 ok nothing_installed

 new_cic
 run_app install
 echo "# older hook" >> "$SLOT"
 rm -rf "$BASE"
 NAME="uninstall with the hard disk files gone"
 ok run_app uninstall
 ok nothing_of_ours

 new_cic
 mkdir -p "${SLOT%/*}"
 echo "someone else" > "$SLOT"
 : > "$SWITCH"
 NAME="uninstall leaves another hook and its switch alone"
 ok run_app uninstall
 ok sh -c "grep -q 'someone else' '$SLOT' && test -f '$SWITCH'"
}

fake_tools
for SH in /bin/ksh /bin/dash; do
 suite
done
echo "== vercheck"
sh test/vercheck_test.sh "$W" || FAILS=$((FAILS + 1))
[ $FAILS = 0 ] && echo "all passed" || echo "$FAILS failed"
[ $FAILS = 0 ]
